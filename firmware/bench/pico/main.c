#include "services.h"
#include "hardware/irq.h"
#include "hardware/watchdog.h"
#include <stdlib.h>

// SDK/ROM use scratch 4..7. Leave 0..3 as breadcrumbs across watchdog resets.
// Never store command contents or terminal data.
enum { START=1, ETHERNET_INIT, USB_INIT, USB_TASK, UART_TASK, COMMAND, REPLY, ETHERNET_TASK };
static unsigned resets, previous_stage, previous_ms, previous_op;
static const char *const stages[]={"none","start","eth_init","usb_init","usb","uart","command","reply","eth"};
static const char *const operations[]={"other","read","write","baud","lines","usb","status","gateway"};

static void watch_start(void)
{
    if (watchdog_enable_caused_reboot() && (watchdog_hw->scratch[0]>>16)==0x4247) {
        resets=(watchdog_hw->scratch[0]&0xffff)+1;
        previous_stage=watchdog_hw->scratch[1];
        previous_ms=watchdog_hw->scratch[2];
        previous_op=watchdog_hw->scratch[3];
    }
    watchdog_hw->scratch[0]=0x42470000|(resets&0xffff);
    watchdog_hw->scratch[1]=START;
    watchdog_hw->scratch[2]=watchdog_hw->scratch[3]=0;
    watchdog_enable(6000,true);
}

static void note_command(const char *cmd)
{
    unsigned op=0, handle=0, bytes=0;
    if (!strncmp(cmd,"read ",5)) op=1;
    if (!strncmp(cmd,"write ",6)) op=2;
    if (!strncmp(cmd,"baud ",5)) op=3;
    if (!strncmp(cmd,"lines ",6)) op=4;
    if (op) {
        const char *arg=strchr(cmd,' ')+1;
        handle=strtoul(arg,NULL,16);
        const char *payload=strchr(arg,' ');
        if (payload && op==2) bytes=strlen(payload+1)/2;
    } else if (!strncmp(cmd,"usb",3)) op=5;
    else if (!strcmp(cmd,"status")) op=6;
    else if (!strncmp(cmd,"gw ",3)) op=7;
    watchdog_hw->scratch[3]=(op<<28)|((bytes&0xfff)<<16)|(handle&0xffff);
}
#include "hardware/uart.h"
#include "pico/stdlib.h"

// TinyUSB calls this weak delay hook for root and downstream port debounce.
// Keep DHCP, ICMP and pending Ethernet traffic moving during those waits.
void tusb_time_delay_ms_api(uint32_t ms)
{
    absolute_time_t deadline = make_timeout_time_ms(ms);
    while (!time_reached(deadline)) eth_poll();
}

// TinyUSB can spend hundreds of milliseconds enumerating a device. Receive the
// entire outstanding transaction even during that interval.
#define RING_SIZE 4096
static volatile uint8_t rx[RING_SIZE];
static volatile unsigned head, tail, overruns;
static unsigned valid, invalid;

static void rx_irq(void)
{
    while (uart_is_readable(uart0)) {
        uint8_t c = uart_getc(uart0);
        unsigned next = (head + 1) % RING_SIZE;
        if (next == tail) {
            overruns++;
        } else {
            rx[head] = c;
            head = next;
        }
    }
}

static void dispatch(const char *cmd, char *out)
{
    if (!strcmp(cmd,"neighbors") || !strncmp(cmd,"discovery ",10)) { discovery_command(cmd,out); return; }
    if (!strncmp(cmd,"net ",4)) { address_command(cmd+4,out); return; }
    if (!strncmp(cmd,"echo ",5)) { strcpy(out,cmd); return; }
    if (!strncmp(cmd,"gw ",3)) { gateway_command(cmd+3,out); return; }
    if (!strcmp(cmd,"diagnostics")) {
        snprintf(out,BODY_MAX,"OK resets=%u stage=%s prior_ms=%u op=%s handle_low=%04x bytes=%u",
                 resets,previous_stage<=ETHERNET_TASK?stages[previous_stage]:"invalid",previous_ms,
                 operations[(previous_op>>28)&7],previous_op&0xffff,(previous_op>>16)&0xfff);
        usb_diagnostics(out);
        return;
    }
    if (!strcmp(cmd, "status")) {
        snprintf(out, BODY_MAX, "OK pico=1 ms=%lu uart=%u bad=%u overflow=%u link_baud=%u ",
                 (unsigned long)to_ms_since_boot(get_absolute_time()), valid, invalid, overruns, (unsigned)LINK_BAUD);
        eth_status(out + strlen(out), BODY_MAX - strlen(out));
        usb_status(out + strlen(out), BODY_MAX - strlen(out));
        snprintf(out+strlen(out),BODY_MAX-strlen(out)," watchdog=%u",resets);
    } else if (!strncmp(cmd, "udp ", 4) || !strcmp(cmd, "recv") || !strncmp(cmd, "send ", 5)) {
        eth_command(cmd, out);
    } else {
        usb_command(cmd, out);
    }
}

static void poll_uart(void)
{
    static char line[BG_FRAME_MAX], body[BODY_MAX], reply[BG_FRAME_MAX];
    static size_t used;
    static bool active;
    for (unsigned budget = BG_FRAME_MAX; budget && tail != head; --budget) {
        uint8_t c = rx[tail];
        tail = (tail + 1) % RING_SIZE;
        if (c == '?') {
            used = 0;
            active = true;
        }
        if (!active) continue;
        if (c == '\n') {
            active = false;
            line[used] = 0;
            uint32_t seq;
            char *cmd = unpack(line, '?', &seq);
            if (!cmd) {
                invalid++;
                continue;
            }
            valid++;
            note_command(cmd);
            watchdog_hw->scratch[1]=COMMAND;
            dispatch(cmd, body);
            watchdog_hw->scratch[1]=REPLY;
            size_t len = pack(reply, '!', seq, body);
            if (len) uart_write_blocking(uart0, (uint8_t *)reply, len);
            break;
        }
        if (used == sizeof(line) - 1 || c < 32 || c > 126) {
            active = false;
            invalid++;
        } else line[used++] = c;
    }
}

int main(void)
{
    watch_start();
    uart_init(uart0, LINK_BAUD);
    gpio_set_function(0, GPIO_FUNC_UART);
    gpio_set_function(1, GPIO_FUNC_UART);
    gpio_pull_up(1);
    irq_set_exclusive_handler(UART0_IRQ, rx_irq);
    irq_set_enabled(UART0_IRQ, true);
    uart_set_irq_enables(uart0, true, false);
    watchdog_hw->scratch[1]=ETHERNET_INIT;
    eth_start();
    watchdog_hw->scratch[1]=USB_INIT;
    usb_start();
    for (;;) {
        watchdog_hw->scratch[1]=USB_TASK;
        usb_poll();
        watchdog_hw->scratch[1]=UART_TASK;
        poll_uart();
        watchdog_hw->scratch[1]=ETHERNET_TASK;
        eth_poll();
        watchdog_hw->scratch[2]=to_ms_since_boot(get_absolute_time());
        watchdog_update();
    }
}
