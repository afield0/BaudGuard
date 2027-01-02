#include "cloud.h"
#include "router.h"
#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_system.h"
#include "wire.h"
#include "swd.h"
#include "lte.h"

#define UART UART_NUM_0
static char command[2100], response[2100];
static uint32_t sequence, boot_id;
// Suspend Pico requests while its application is halted for SWD. Release
// the console automatically if the programming host goes away.
static int64_t swd_until;

// Pico status covers the request direction only. Count receive errors on
// Walter independently, including frames the UART driver had to discard.
static QueueHandle_t link_events;
static unsigned fifo_overflows, buffer_full, framing, invalid, stale, timeouts, last_bytes;
static void link_errors(void)
{
    uart_event_t event;
    while (xQueueReceive(link_events,&event,0)) {
        switch(event.type) {
        case UART_FIFO_OVF: fifo_overflows++; break;
        case UART_BUFFER_FULL: buffer_full++; break;
        case UART_FRAME_ERR: case UART_PARITY_ERR: framing++; break;
        default: break;
        }
    }
}

static const char *exchange(const char *body)
{
    static char frame[BG_FRAME_MAX];
    size_t length = pack(frame, '?', ++sequence, body);
    if (!length) return "ERR command";
    uart_flush_input(UART);
    uart_write_bytes(UART, frame, length);
    int64_t deadline = esp_timer_get_time() + 750000;
    size_t used = 0;
    unsigned received = 0;
    while (esp_timer_get_time() < deadline) {
        uint8_t chunk[128];
        int n = uart_read_bytes(UART, chunk, sizeof(chunk), pdMS_TO_TICKS(1));
        link_errors();
        if (n>0) received+=n;
        for (int i = 0; i < n; ++i) {
            if (chunk[i] == '!') used = 0;
            if (chunk[i] == '\n') {
                frame[used] = 0;
                uint32_t seq;
                char *reply = unpack(frame, '!', &seq);
                if (reply && seq == sequence) return reply;
                if (reply) stale++;
                else invalid++;
                used = 0;
            } else if (used < BG_FRAME_MAX - 1) {
                frame[used++] = chunk[i];
            }
        }
    }
    timeouts++;
    last_bytes=received;
    return "ERR pico timeout";
}

// Test the same encoded size as a full IP packet in both directions.
// Never touch the LTE or Ethernet interfaces.
static const char *link_test(void)
{
    if (router_busy()) return "ERR stop gateway first";
    static char body[3006];
    strcpy(body,"echo ");
    int64_t start = esp_timer_get_time();
    for (unsigned pass=0; pass<12; pass++) {
        for (unsigned i=0; i<3000; i++)
            body[5+i] = "0123456789abcdef"[(pass+i)%16];
        if (strcmp(exchange(body),body)) return "ERR link test";
    }
    uint32_t us = esp_timer_get_time()-start;
    snprintf(response,sizeof response,
             "OK baud=%d frames=24 payload_bytes=36000 us=%u kbps=%u",
             LINK_BAUD,(unsigned)us,(unsigned)(36000u*8000u/us));
    return response;
}

// Only local USB can access SWD. UART replies never enter the command parser.
static const char *dispatch(char *line)
{
    if (!strncmp(line,"cloud",5)) return cloud_command(line,response,sizeof response);
    if (!strcmp(line, "walter")) return "OK walter_bridge 1";
    if (!strcmp(line, "uptime")) {
        snprintf(response, sizeof response, "OK boot=%08x ms=%lld reset=%d link_baud=%d",
                 (unsigned)boot_id, esp_timer_get_time()/1000LL, (int)esp_reset_reason(),LINK_BAUD);
        return response;
    }
    if (!strcmp(line, "walter restart")) return "OK restarting";
    if (!strcmp(line,"link stats")) {
        link_errors();
        snprintf(response,sizeof response,
                 "OK fifo_overflows=%u buffer_full=%u framing=%u invalid=%u stale=%u timeouts=%u last_timeout_bytes=%u",
                 fifo_overflows,buffer_full,framing,invalid,stale,timeouts,last_bytes);
        return response;
    }
    if (!strcmp(line,"link test")) return link_test();
    if (!strncmp(line,"echo ",5)) return "ERR reserved";
    if (!strcmp(line,"gateway")) { router_status(response,sizeof response); return response; }
    if (!strcmp(line,"gateway stop")) { router_stop(); return "OK"; }
    if (!strncmp(line,"gw ",3) || (router_forwarding() && !strncmp(line,"swd ",4))) return "ERR reserved";
    if (lte_command(line, response, sizeof(response))) return response;
    if (strncmp(line, "swd ", 4)) return exchange(line);
    swd_until = esp_timer_get_time()+15000000;
    if (!strcmp(line, "swd off")) {
        swd_until=0;
        swd_release();
        return "OK";
    }
    if (!strcmp(line, "swd on")) {
        if (swd_connect()) return "OK 4c013477";
        swd_release();
    } else {
        static uint32_t words[256];
        unsigned addr, count;
        char op;
        int pos = 0;
        if (sscanf(line, "swd %c %8x %u%n", &op, &addr, &count, &pos) != 3 ||
            !pos || count == 0 || count > 256) return "ERR format";
        if (op == 'r' && !line[pos]) {
            if (swd_mem(addr, words, count, false)) {
                strcpy(response, "OK ");
                hex_encode(response + 3, (const uint8_t *)words, count * 4);
                return response;
            }
        } else if (op == 'w' && line[pos] == ' ' && strlen(line + pos + 1) == count * 8 &&
                   hex_decode((uint8_t *)words, line + pos + 1, count * 4)) {
            if (swd_mem(addr, words, count, true)) return "OK";
        } else return "ERR format";
    }
    snprintf(response, sizeof(response), "ERR swd %d", swd_error());
    return response;
}

void app_main(void)
{
    const uart_config_t config = {
        .baud_rate = LINK_BAUD, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(UART, 4096, 0, 32, &link_events, 0));
    ESP_ERROR_CHECK(uart_param_config(UART, &config));
    // At 2.5 Mbaud the default 120/128 trigger leaves only 32 us.
    // Drain earlier to tolerate up to ~384 us of interrupt latency.
    ESP_ERROR_CHECK(uart_set_rx_full_threshold(UART, 32));
    ESP_ERROR_CHECK(uart_set_pin(UART, 43, 44, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    usb_serial_jtag_driver_config_t usb = { .tx_buffer_size = 4096, .rx_buffer_size = 4096 };
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb));
    boot_id = sequence = esp_random();
    lte_init(cloud_init(boot_id));
    size_t used = 0;
    bool bad = false, cr=false;
    for (;;) {
        router_poll(exchange);
        if (swd_until && esp_timer_get_time()>=swd_until) {
            swd_release();
            swd_until=0;
        }
        if (!swd_until) cloud_poll(exchange);
        uint8_t buf[128];
        int n = usb_serial_jtag_read_bytes(buf, sizeof(buf), pdMS_TO_TICKS(router_busy() ? 1 : 10));
        for (int i = 0; i < n; ++i) {
            if (cr && buf[i]=='\n') { cr=false; continue; }
            cr=buf[i]=='\r';
            if (buf[i] == 8 || buf[i] == 127) {
                if (used) --used;
                continue;
            }
            if (buf[i] == '\r' || buf[i] == '\n') {
                if (!used && !bad && !setup_active()) continue;
                command[used] = 0;
                bool setup=setup_active() || !strcmp(command,"setup");
                const char *reply = bad ? "ERR line" :
                    setup ? setup_line(command,response,sizeof response) :
                    !strcmp(command,"help") ? "OK setup | cloud | cloud show | cloud clear | lte | status | gateway | walter restart" :
                    dispatch(command);
                usb_serial_jtag_write_bytes(reply, strlen(reply), pdMS_TO_TICKS(500));
                usb_serial_jtag_write_bytes("\r\n", 2, pdMS_TO_TICKS(500));
                if (!bad && !strcmp(reply,"OK restarting") &&
                    (setup || !strcmp(command,"walter restart") || !strcmp(command,"cloud clear"))) {
                    vTaskDelay(pdMS_TO_TICKS(250));
                    esp_restart();
                }
                memset(command,0,sizeof command);
                used = 0;
                bad = false;
            } else if (used >= sizeof(command) - 1 || buf[i] < 32 || buf[i] > 126) {
                bad = true;
            } else {
                command[used++] = buf[i];
            }
        }
    }
}
