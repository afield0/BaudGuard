#include "cloud.h"
#include "router.h"
#include "lte.h"
#include "lte_status.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#define MODEM UART_NUM_1
#define RESET GPIO_NUM_45
#define WAIT(ms) vTaskDelay(pdMS_TO_TICKS(ms))

typedef struct {
    RadioEvents events;
    bool steps, signaling;
    char version[128], bands[192], power[64], attach[64], context[64], rrc[64];
    char request[128], request_cause[160];
    char baseline[160], cause[160], cell[160];
} Radio;

typedef struct {
    Radio radio;
    char selected[49];
    const char *phase, *reg;
    char profile[64], sim[96], signal[64], ip[16], carrier[96], apn[101], error[96];
    unsigned boot_baud, baud;
    bool fast_supported;
    char ping[128];
    unsigned ping_id;
    unsigned http_id, http_bytes, http_ms, http_first, http_code, http_baud;
    unsigned http_length;
    bool http_clean;
    const char *http_result;
    char forbidden[384], test[2][824], restore[96];
    char denial[64], scan_error[96];
    const char *scan;
    OperatorList operators;
    CellList cells;
    char cell_result[96];
    int64_t sampled, measured;
    bool cmux;
} Status;

typedef enum { CHECK, START, HOLOGRAM, STOP, SCAN, TEST, TEST_ATT, ATTACH, CELLS, PING, GATEWAY, HTTP_TEST, CONNECT_APN } Request;
static QueueHandle_t snapshots, requests, profiles;
// Only the modem task touches current or the modem UART.
static Status current;
static char answer[256];

static void publish(const char *phase)
{
    current.phase = phase;
    if (strcmp(phase, "scanning") && strcmp(phase, "refreshing"))
        current.sampled = esp_timer_get_time();
    xQueueOverwrite(snapshots, &current);
}

// Keep each USB reply printable and on one line.
static bool at(const char *cmd, const char *prefix, int seconds)
{
    static char line[2048];
    bool scanning = !strcmp(cmd, "AT+COPS=?");
    size_t n = 0;
    answer[0] = 0;
    uart_write_bytes(MODEM, cmd, strlen(cmd));
    uart_write_bytes(MODEM, "\r\n", 2);
    int64_t end = esp_timer_get_time() + seconds * 1000000LL;
    while (esp_timer_get_time() < end) {
        char c;
        if (uart_read_bytes(MODEM, &c, 1, pdMS_TO_TICKS(100)) != 1) continue;
        if (c != '\r' && c != '\n') {
            if (n < sizeof line - 1) line[n++] = c >= 32 && c <= 126 ? c : '?';
            continue;
        }
        if (!n) continue;
        line[n] = 0;
        n = 0;
        radio_event(&current.radio.events, line);
        remember_denial(line, current.denial, sizeof current.denial);
        if (!strcmp(cmd, "AT+SQNINS=0")) add_cell(&current.cells, line);
        if (scanning) append_operators(&current.operators, line);
        if (!strcmp(line, "OK")) {
            if (!prefix || *answer) return true;
            snprintf(current.error, sizeof current.error, "%s missing response", cmd);
            return false;
        }
        if (!strcmp(line, "ERROR") || !strncmp(line, "+CME ERROR", 10)) {
            snprintf(current.error, sizeof current.error, "%s %.60s", cmd, line);
            return false;
        }
        if (prefix && !strncmp(line, prefix, strlen(prefix))) snprintf(answer, sizeof answer, "%.255s", line);
    }
    snprintf(current.error, sizeof current.error, "%s timeout", cmd);
    return false;
}

static bool sim_ready(void)
{
    bool ok = at("AT+CPIN?", "+CPIN: ", 5);
    snprintf(current.sim, sizeof current.sim, "%.95s", ok ? answer+7 : current.error);
    return ok && !strcmp(current.sim, "READY");
}

// READ BINARY only, fixed EF 6F7B. Read the mandatory four slots, then
// probe one additional slot at a time until the card reports end of file.
static void read_forbidden(void)
{
    char ids[256] = "", result[108] = "limit";
    unsigned offset = 0;
    while (offset < 96) {
        unsigned count = offset ? 3 : 12;
        char cmd[48], hex[25] = "";
        snprintf(cmd, sizeof cmd, "AT+CRSM=176,28539,0,%u,%u", offset, count);
        if (!at(cmd, "+CRSM:", 8)) {
            snprintf(result, sizeof result, "error=%s", current.error);
            break;
        }
        unsigned sw1, sw2;
        int pos = 0;
        if (sscanf(answer, "+CRSM: %u, %u%n", &sw1, &sw2, &pos) != 2) {
            strcpy(result, "invalid_response");
            break;
        }
        if (offset && ((sw1 == 107 && sw2 == 0) || (sw1 == 98 && sw2 == 130))) {
            snprintf(result, sizeof result, "complete sw=%02X%02X", sw1, sw2);
            break;
        }
        if (!((sw1 == 144 && sw2 == 0) || sw1 == 145)) {
            snprintf(result, sizeof result, "sw=%02X%02X", sw1, sw2);
            break;
        }
        const char *data = answer + pos;
        data += strspn(data, ", \"");
        if (sscanf(data, "%24[0-9a-fA-F]", hex) != 1 || strlen(hex) != 2*count) {
            strcpy(result, "unexpected_length");
            break;
        }
        for (unsigned i = 0; i < count*2; i += 6) {
            char id[7];
            int valid = plmn_slot(hex+i, id);
            if (valid) {
                if (*ids) strcat(ids, ",");
                strcat(ids, valid > 0 ? id : "invalid");
            }
        }
        offset += count;
    }
    snprintf(current.forbidden, sizeof current.forbidden, "slots=%u networks=%s result=%s",
             offset/3, *ids ? ids : (offset ? "none" : "unknown"), result);
    current.error[0] = 0;
}

// Optional diagnostic failures must not replace the primary registration error.
static void observe(const char *cmd, const char *prefix, char *dest, size_t size)
{
    char saved[sizeof current.error];
    strcpy(saved, current.error);
    bool ok = at(cmd, prefix, 5);
    strlcpy(dest, ok ? answer : current.error, size);
    strcpy(current.error, saved);
}

static void radio_setup(void)
{
    Radio *r = &current.radio;
    memset(r, 0, sizeof *r);
    observe("AT+CGMR", "", r->version, sizeof r->version);
    // The read command returns one row per technology and operator profile.
    char prefix[104], profile[64] = "";
    sscanf(current.profile, " %63[^, ]", profile);
    if (*profile) {
        snprintf(prefix, sizeof prefix, "+SQNBANDSEL: 0,%s,", profile);
        observe("AT+SQNBANDSEL?", prefix, r->bands, sizeof r->bands);
    } else strcpy(r->bands, "unknown profile");
    r->steps = at("AT+SQNSEARCHSTEP=1", NULL, 5);
    r->signaling = at("AT+CSCON=1", NULL, 5);
    observe("AT+CEER", "+CEER:", r->baseline, sizeof r->baseline);
    current.error[0] = 0;
}

static void radio_sample(void)
{
    Radio *r = &current.radio;
    observe("AT+CGATT?", "+CGATT:", r->attach, sizeof r->attach);
    observe("AT+CGACT?", "+CGACT: 1,", r->context, sizeof r->context);
    if (r->signaling) observe("AT+CSCON?", "+CSCON:", r->rrc, sizeof r->rrc);
    else strcpy(r->rrc, "unavailable");
    observe("AT+CFUN?", "+CFUN:", r->power, sizeof r->power);
    observe("AT+CEER", "+CEER:", r->cause, sizeof r->cause);
    char cell[256];
    observe("AT+SQNMONI=9", "+SQNMONI:", cell, sizeof cell);
    cell_summary(cell, r->cell, sizeof r->cell);
}

#define AT_BAUD 115200
#define PPP_BAUD 921600

// AT+IPR may acknowledge at either speed. Trust only a fresh readback.
static bool verify_rate(unsigned rate)
{
    if (uart_set_baudrate(MODEM,rate) != ESP_OK) return false;
    WAIT(30);
    uart_flush_input(MODEM);
    // Discard any partial line left by probing a different UART speed.
    uart_write_bytes(MODEM,"\r\n",2);
    WAIT(60);
    uart_flush_input(MODEM);
    if (!at("AT",NULL,1) && !at("AT",NULL,1)) return false;
    unsigned reported = 0;
    if (!at("AT+IPR?", "+IPR:", 1) || sscanf(answer,"+IPR: %u",&reported)!=1 ||
        reported!=rate) return false;
    current.baud = rate;
    current.error[0] = 0;
    return true;
}

static bool change_rate(unsigned rate)
{
    char cmd[40];
    snprintf(cmd,sizeof cmd,"AT+IPR=%u,0",rate);
    at(cmd,NULL,1);
    WAIT(100);
    return verify_rate(rate);
}

static bool prepare_ppp(void)
{
    if (current.baud == PPP_BAUD || !current.fast_supported) return true;
    if (change_rate(PPP_BAUD)) return true;
    // A rejected rate can leave the modem at the original speed.
    return verify_rate(AT_BAUD);
}

// Fixed, public, non-sensitive test body. Keep binary bytes out of the AT parser.
#define HTTP_BYTES 307200u
static void http_send(const char *cmd)
{
    uart_write_bytes(MODEM,cmd,strlen(cmd));
    uart_write_bytes(MODEM,"\r\n",2);
}

static bool http_line(char *line, size_t cap, int64_t deadline)
{
    size_t n = 0;
    while (esp_timer_get_time() < deadline) {
        char c;
        if (uart_read_bytes(MODEM,&c,1,pdMS_TO_TICKS(100))!=1) continue;
        if (c=='\r' || c=='\n') {
            if (!n) continue;
            line[n]=0;
            return true;
        }
        if (n+1>=cap || c<32 || c>126) return false;
        line[n++]=c;
        if (n==3 && !memcmp(line,"<<<",3)) {
            line[n]=0;
            return true;
        }
    }
    return false;
}

static bool http_profile_free(void)
{
    char line[512];
    int64_t end = esp_timer_get_time()+3000000;
    http_send("AT+SQNHTTPCFG?");
    while (http_line(line,sizeof line,end)) {
        if (!strcmp(line,"OK")) return true;
        if (strstr(line,"ERROR")) return false;
        if (!strncmp(line,"+SQNHTTPCFG:",12)) {
            char *id=line+12;
            while (*id==' ') id++;
            if (!strncmp(id,"2,",2) && strncmp(id+2,"\"\",",3) && id[2]!=',') return false;
        }
    }
    return false;
}

static const char *http_download(void)
{
    char line[512];
    uint8_t buf[512];
    unsigned code = 0, length = 0;
    int64_t start = esp_timer_get_time(), end = start+120000000;
    http_send("AT+SQNHTTPQRY=2,0,\"/__down?bytes=307200\"");
    bool ok = false, ring = false;
    while (!ok || !ring) {
        if (!http_line(line,sizeof line,end)) return "query_timeout";
        if (strstr(line,"ERROR")) return "query_error";
        if (!strcmp(line,"OK")) ok = true;
        if (sscanf(line,"+SQNHTTPRING: 2,%u,",&code)==1) {
            // Some firmware appends a flag after the length.
            const char *type_end = strrchr(line,'"');
            current.http_code = code;
            if (type_end) sscanf(type_end+1,",%u",&length);
            current.http_length = length;
            if (code!=200 || length!=HTTP_BYTES) return "unexpected_response";
            ring = true;
        }
    }
    http_send("AT+SQNHTTPRCV=2");
    do {
        if (!http_line(line,sizeof line,end)) return "marker_timeout";
        if (strstr(line,"ERROR")) return "receive_error";
    } while (strcmp(line,"<<<"));
    current.http_first = (esp_timer_get_time()-start)/1000;
    while (current.http_bytes<length && esp_timer_get_time()<end) {
        unsigned remaining = length-current.http_bytes;
        int n = uart_read_bytes(MODEM,buf,remaining<sizeof buf ? remaining : sizeof buf,
                                pdMS_TO_TICKS(50));
        if (n>0) current.http_bytes+=n;
    }
    current.http_ms = (esp_timer_get_time()-start)/1000;
    if (current.http_bytes!=length) return "short_body";
    while (http_line(line,sizeof line,end)) {
        if (!strcmp(line,"OK")) return "complete";
        if (strstr(line,"ERROR")) return "final_error";
    }
    return "missing_ok";
}

static void http_benchmark(void)
{
    current.http_bytes = current.http_first = current.http_code = current.http_ms = 0;
    current.http_result = "running";
    current.http_length = current.http_baud = 0;
    current.http_clean = true;
    current.http_id++;
    publish("http");
    if (!prepare_ppp()) { current.http_result = "baud_failed"; return; }
    current.http_baud = current.baud;
    if (!http_profile_free()) { current.http_result = "profile_unavailable"; return; }
    if (!at("AT+SQNHTTPCFG=2,\"speed.cloudflare.com\",80,0,\"\",\"\",0,120,1",NULL,5)) {
        current.http_result = "profile_error";
        return;
    }
    current.http_result = http_download();
    current.http_clean = at("AT+SQNHTTPCFG=2",NULL,5);
}

static bool setup(bool connect)
{
    publish("initializing");
    gpio_set_level(RESET, 0);
    WAIT(20);
    uart_set_baudrate(MODEM,AT_BAUD);
    gpio_set_level(RESET, 1);
    WAIT(3000);
    uart_flush_input(MODEM);
    current.baud = current.boot_baud = 0;
    current.fast_supported = false;
    for (int i=0; i<3 && !current.baud; ++i) {
        if (verify_rate(AT_BAUD) || verify_rate(PPP_BAUD)) break;
    }
    current.boot_baud = current.baud;
    if (!current.baud) return false;
    if (current.baud != AT_BAUD && !change_rate(AT_BAUD) && !verify_rate(PPP_BAUD))
        return false;
    if (!at("ATE0", NULL, 3) || !at("AT+CMEE=2", NULL, 3) ||
        !at("AT+CFUN=4", NULL, 20)) return false;
    if (at("AT+IPR=?", "+IPR:", 3))
        current.fast_supported = strstr(answer,",921600,") || strstr(answer,",921600)");
    for (int i=0; !sim_ready(); ++i) {
        if (i == 9 || !strcmp(current.sim, "SIM PIN") ||
            strstr(current.sim, "PUK")) return false;
        publish("checking");
        WAIT(2000);
    }
    current.error[0] = 0;
    read_forbidden();
    if (!connect) return true;
    publish("configuring");
    if (!at("AT+SQNMODEACTIVE?", "+SQNMODEACTIVE:", 5)) return false;
    if (strcmp(answer, "+SQNMODEACTIVE: 1")) {
        strcpy(current.error, "expected LTE-M mode 1");
        return false;
    }
    // Read the operator profile without overwriting carrier provisioning.
    if (at("AT+SQNCTM?", "+SQNCTM:", 5))
        snprintf(current.profile, sizeof current.profile, "%.63s", answer + strlen("+SQNCTM:"));
    current.error[0] = 0; // Unsupported diagnostics must not block registration.
    radio_setup();
    char context[96];
    snprintf(context,sizeof context,"AT+CGDCONT=1,\"IP\",\"%s\"",current.selected);
    if (!at("AT+CEREG=5", NULL, 5) ||
        !at(context, NULL, 5) ||
        !at("AT+CFUN=1", NULL, 30)) return false;
    publish("selecting");
    const char *plmn=cloud_operator();
    if (*plmn) {
        char command[40];
        snprintf(command,sizeof command,"AT+COPS=1,2,\"%s\",7",plmn);
        return at(command,NULL,360);
    }
    return at("AT+COPS=0", NULL, 180);
}

void lte_measurement(const char *line)
{
    char signal[64];
    signal_text(line,signal,sizeof signal);
    if (strstr(signal,"rsrp_dbm=unknown")) return;
    strcpy(current.signal,signal);
    current.measured=esp_timer_get_time();
    xQueueOverwrite(snapshots,&current);
}

static void sample(void)
{
    current.reg = "unknown";
    current.signal[0] = current.ip[0] = current.carrier[0] = 0;
    current.apn[0] = current.error[0] = 0;
    if (!sim_ready()) {
        publish("failed");
        return;
    }
    if (at("AT+CEREG?", "+CEREG: 5,", 5)) current.reg = registration(answer);
    if (at("AT+CESQ", "+CESQ:", 5)) {
        signal_text(answer, current.signal, sizeof current.signal);
        current.measured = esp_timer_get_time();
    }
    if (at("AT+COPS?", "+COPS:", 5))
        sscanf(answer, "+COPS: %*d,%*d,\"%95[^\"]", current.carrier);
    if (at("AT+CGPADDR=1", "+CGPADDR:", 5)) address_text(answer, current.ip, sizeof current.ip);
    if (at("AT+CGDCONT?", "+CGDCONT: 1,", 5))
        sscanf(answer, "+CGDCONT: 1,%*[^,], \"%100[^\"]", current.apn);
    radio_sample();
    publish("monitoring");
}

// Fixed local diagnostic. Keep restoration on the modem task even if USB disappears.
static bool try_operator(int index, const char *plmn)
{
    char cmd[48], selection[96], before[128], detail[160], cops[96];
    snprintf(before, sizeof before, "%.127s", at("AT+CEER", "+CEER:", 5) ? answer : current.error);
    current.denial[0] = current.error[0] = 0;
    current.reg = "unknown";
    current.ip[0] = current.carrier[0] = current.signal[0] = 0;
    publish(plmn);
    snprintf(cmd, sizeof cmd, "AT+COPS=1,2,\"%s\",7", plmn);
    int64_t start = esp_timer_get_time();
    bool accepted = at(cmd, NULL, 360);
    strcpy(selection, accepted ? "OK" : current.error);
    if (!accepted && strstr(selection, "timeout")) {
        snprintf(current.test[index], sizeof current.test[index], "%s", selection);
        return false;
    }
    // An OK may precede attachment. Wait for a terminal state or a bounded search.
    for (;;) {
        if (at("AT+CEREG?", "+CEREG: 5,", 5)) current.reg = registration(answer);
        if (!accepted || *current.denial || !strcmp(current.reg, "home") ||
            !strcmp(current.reg, "roaming") || esp_timer_get_time()-start >= 270000000LL) break;
        publish(plmn);
        WAIT(5000);
    }
    snprintf(detail, sizeof detail, "%.159s", at("AT+CEER", "+CEER:", 5) ? answer : current.error);
    snprintf(cops, sizeof cops, "%.95s", at("AT+COPS?", "+COPS:", 5) ? answer : current.error);
    if (at("AT+CGPADDR=1", "+CGPADDR:", 5)) address_text(answer, current.ip, sizeof current.ip);
    char cell[160] = "unavailable";
    if (at("AT+SQNMONI=9", "+SQNMONI:", 5)) cell_summary(answer, cell, sizeof cell);
    snprintf(current.test[index], sizeof current.test[index],
             "%s result=%s reg=%s reject=%s ip=%s [%s] before=[%s] after=[%s] cell=[%s]",
             plmn, selection, current.reg, *current.denial ? current.denial : "none_seen",
             *current.ip ? current.ip : "unknown", cops, before, detail, cell);
    return true;
}

static bool test_operators(bool att_only)
{
    memset(current.test, 0, sizeof current.test);
    current.restore[0] = 0;
    bool synced = try_operator(0, att_only ? "310410" : "311480");
    if (!att_only) {
        if (!synced) synced = setup(true);
        if (synced) synced = try_operator(1, "310260");
    }
    publish("restoring");
    // Reset and reinitialize on a timeout to discard any late command result.
    for (int i = 0; i < 2; ++i) {
        bool ok = !i && synced ? at("AT+COPS=0", NULL, 180) : setup(true);
        if (ok && at("AT+COPS?", "+COPS:", 5)) {
            snprintf(current.restore, sizeof current.restore, "%.95s", answer);
            int mode;
            if (sscanf(answer, "+COPS: %d", &mode) == 1 && mode == 0) return true;
        }
    }
    strcpy(current.error, "automatic selection unverified");
    return false;
}

static void worker(void *unused)
{
    const uart_config_t cfg = {
        .baud_rate = AT_BAUD, .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE, .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_CTS_RTS, .rx_flow_ctrl_thresh = 96,
        .source_clk = UART_SCLK_DEFAULT
    };
    if (gpio_reset_pin(RESET) || gpio_set_level(RESET, 1) ||
        gpio_set_direction(RESET, GPIO_MODE_OUTPUT) ||
        uart_driver_install(MODEM, 16384, 2048, 0, NULL, 0) ||
        uart_param_config(MODEM, &cfg) || uart_set_pin(MODEM, 48, 14, 21, 47)) {
        publish("hardware_error");
        vTaskDelete(NULL);
        return;
    }
    bool active = false;
    for (;;) {
        Request req;
        if (xQueueReceive(requests, &req, active ? pdMS_TO_TICKS(15000) : portMAX_DELAY)) {
            if (req == HTTP_TEST) {
                if (!active || strcmp(current.phase,"monitoring")) continue;
                http_benchmark();
                current.reg = "unknown";
                current.ip[0] = 0;
                active = setup(true);
                if (active) { sample(); active = !strcmp(current.phase,"monitoring"); }
                else publish("failed");
                continue;
            }
            if (req == GATEWAY) {
                if (!active || strcmp(current.phase,"monitoring")) { router_cancel(); continue; }
                // A failed multiplexed session gets a modem reset and a plain
                // PPP retry. Never send raw commands after a framing change.
                static bool plain_retry;
                current.cmux = !plain_retry && at("AT+CMUX=?", "+CMUX:", 2);
                current.error[0] = 0;
                publish("switching");
                if (prepare_ppp()) {
                    if (current.cmux) current.cmux=at("AT+CMUX=0,0,,127",NULL,3);
                    int64_t before_dial=current.measured;
                    publish(router_direct() ? "direct" : "gateway");
                    router_session(current.cmux);
                    // Keep multiplexing after normal link loss or an operator
                    // reconnect. Fall back only if the radio channel never worked.
                    plain_retry=current.cmux && current.measured==before_dial;
                } else router_cancel();
                current.reg = "unknown";
                current.ip[0] = 0;
                active = setup(true);
                if (active) { sample(); active = !strcmp(current.phase,"monitoring"); }
                else publish("failed");
                continue;
            }
            if (req == PING) {
                if (!active) continue;
                bool ok = at("AT+PING=\"1.1.1.1\",1,32,1,5,64,1", "+PING:", 15);
                strlcpy(current.ping, ok ? answer : current.error, sizeof current.ping);
                ++current.ping_id;
                sample();
                active = !strcmp(current.phase, "monitoring");
                continue;
            }
            if (req == CELLS) {
                if (!active) continue;
                memset(&current.cells, 0, sizeof current.cells);
                strcpy(current.cell_result, "running");
                publish("scanning");
                bool ok = at("AT+CFUN=4", NULL, 30) && at("AT+SQNINS=0", NULL, 600);
                strcpy(current.cell_result, ok ? "complete" : current.error);
                // Restore automatic selection and the session APN even after a scan error.
                current.reg = "unknown";
                current.ip[0] = current.signal[0] = current.carrier[0] = 0;
                active = setup(true);
                if (active) {
                    sample();
                    active = !strcmp(current.phase, "monitoring");
                } else publish("failed");
                continue;
            }
            if (req == ATTACH) {
                if (!active) continue;
                Radio *r = &current.radio;
                r->request[0] = r->request_cause[0] = 0;
                publish("attaching");
                bool ok = at("AT+CGATT=1", NULL, 360);
                strlcpy(r->request, ok ? "OK" : current.error, sizeof r->request);
                if (!ok && strstr(current.error, "timeout")) {
                    active = false;
                    publish("failed");
                    continue;
                }
                observe("AT+CEER", "+CEER:", r->request_cause, sizeof r->request_cause);
                sample();
                active = !strcmp(current.phase, "monitoring");
                continue;
            }
            if (req == TEST || req == TEST_ATT) {
                if (!active) continue;
                active = test_operators(req == TEST_ATT);
                if (active) {
                    sample();
                    active = !strcmp(current.phase, "monitoring");
                } else publish("failed");
                continue;
            }
            if (req == SCAN) {
                if (!active) continue;
                memset(&current.operators, 0, sizeof current.operators);
                current.scan_error[0] = 0;
                current.scan = "running";
                publish("scanning");
                if (!at("AT+COPS=?", NULL, 360)) {
                    current.scan = "failed";
                    strcpy(current.scan_error, current.error);
                    // A late final result could be mistaken for the next command's OK.
                    if (strstr(current.error, "timeout")) {
                        active = false;
                        publish("failed");
                        continue;
                    }
                } else {
                    current.scan = *current.operators.data ? "complete" : "empty";
                }
                publish("refreshing");
                sample();
                active = !strcmp(current.phase, "monitoring");
                continue;
            }
            memset(&current, 0, sizeof current);
            active = false;
            if (req == CONNECT_APN) {
                xQueueReceive(profiles,current.selected,portMAX_DELAY);
                req = START;
            } else strcpy(current.selected,req==HOLOGRAM ? "hologram" : "simbase");
            if (req == STOP) {
                publish(at("AT+CFUN=4", NULL, 20) ? "offline" : "failed");
            } else if (!setup(req == START || req == HOLOGRAM)) publish("failed");
            else if (req == CHECK) publish("offline");
            else active = true;
        }
        if (active) {
            sample();
            if (!strcmp(current.phase, "failed")) active = false;
        }
    }
}

void lte_init(const char *apn)
{
    profiles = xQueueCreate(1,49);
    snapshots = xQueueCreate(1, sizeof(Status));
    requests = xQueueCreate(1, sizeof(Request));
    if (!snapshots || !requests || !profiles) return;
    publish("idle");
    if (xTaskCreate(worker, "lte", 6144, NULL, 2, NULL) != pdPASS) {
        publish("hardware_error");
        return;
    }
    Request req = START;
    if (apn) {
        req = CONNECT_APN;
        xQueueSend(profiles,apn,0);
    }
    xQueueSend(requests, &req, 0);
}

bool lte_command(const char *line, char *out, size_t size)
{
    bool sim = !strcmp(line, "sim"), signal = !strcmp(line, "signal");
    bool background = !strcmp(line,"lte direct");
    bool gateway = background || !strcmp(line,"gateway start");
    if (!gateway && !sim && !signal && strcmp(line, "lte") && strncmp(line, "lte ", 4)) return false;
    static Status s; // Single USB console owner.
    if (!snapshots || !requests || !xQueuePeek(snapshots, &s, 0) || !strcmp(s.phase,"hardware_error")) {
        snprintf(out, size, "ERR modem unavailable");
        return true;
    }
    if (!strcmp(line,"lte baud")) {
        snprintf(out,size,"OK boot=%u baud=%u fast_supported=%d",s.boot_baud,s.baud,s.fast_supported);
        return true;
    }
    if (!strcmp(line,"lte http result")) {
        snprintf(out,size,"OK id=%u result=%s status=%u bytes=%u ms=%u first_ms=%u baud=%u clean=%d length=%u",
                 s.http_id,s.http_result?s.http_result:"none",s.http_code,s.http_bytes,s.http_ms,
                 s.http_first,s.http_baud,s.http_clean,s.http_length);
        return true;
    }
    if (!strcmp(line,"lte http")) {
        Request req = HTTP_TEST;
        if (router_busy() || strcmp(s.phase,"monitoring") || !s.reg ||
            (strcmp(s.reg,"home") && strcmp(s.reg,"roaming")) || !strchr(s.ip,'.'))
            snprintf(out,size,"ERR wait for LTE");
        else if (!xQueueSend(requests,&req,0)) snprintf(out,size,"ERR modem busy");
        else snprintf(out,size,"OK queued");
        return true;
    }
    if (gateway) {
        if (!background && router_direct()) {
            snprintf(out,size,router_forward(false)?"OK":"ERR unavailable");
            return true;
        }
        Request req = GATEWAY;
        if (strcmp(s.phase,"monitoring") || !s.reg ||
            (strcmp(s.reg,"home") && strcmp(s.reg,"roaming")) ||
            !strchr(s.ip,'.') || esp_timer_get_time()-s.sampled > 30000000 ||
            !router_request(background)) {
            snprintf(out,size,"ERR wait for LTE");
        } else if (!xQueueSend(requests,&req,0)) {
            router_cancel();
            snprintf(out,size,"ERR busy");
        } else snprintf(out,size,"OK queued");
        return true;
    }
    if (!strcmp(line, "lte ping result")) {
        snprintf(out, size, "OK id=%u result=%s", s.ping_id, *s.ping ? s.ping : "none");
        return true;
    }
    if (!strcmp(line, "lte radio")) {
        const Radio *r = &s.radio;
        const RadioEvents *e = &r->events;
        snprintf(out, size, "OK state=%s firmware=[%s] bands=[%s] power=[%s] attach=[%s] "
                 "context=[%s] signaling=[%s] search_reports=%d passes=%u signaling_reports=%d "
                 "connections=%u searching=%u unknown=%u denied=%u registered=%u "
                 "cell=[%s] baseline=[%s] latest=[%s] request=[%s] request_cause=[%s]",
                 s.phase, r->version, r->bands, r->power, r->attach, r->context, r->rrc,
                 r->steps, e->passes, r->signaling, e->connections, e->searching,
                 e->no_cell, e->denied, e->registered, r->cell, r->baseline, r->cause, r->request, r->request_cause);
        return true;
    }
    if (!strcmp(line, "lte cells")) {
        snprintf(out, size, "OK state=%s result=[%s] rows=%u invalid=%u truncated=%u networks=%s",
                 s.phase, *s.cell_result ? s.cell_result : "not_run", s.cells.rows,
                 s.cells.invalid, s.cells.truncated, s.cells.list);
        return true;
    }
    if (!strcmp(line, "lte results")) {
        snprintf(out, size, "OK state=%s first=[%s] second=[%s] restore=[%s]",
                 s.phase, s.test[0], s.test[1], s.restore);
        return true;
    }
    if (router_busy() && !strncmp(line,"lte ",4)) { snprintf(out,size,"ERR gateway active"); return true; }
    if (!strncmp(line,"lte connect ",12)) {
        const char *value=line+12;
        size_t n=strlen(value);
        char apn[49]={0};
        Request req=CONNECT_APN;
        if (!n || n>=sizeof apn || strspn(value,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")!=n ||
            strspn(value,".-") || strpbrk(value+n-1,".-") || strstr(value,"..") ||
            strstr(value,".-") || strstr(value,"-.")) {
            snprintf(out,size,"ERR APN");
        } else if (strcmp(s.phase,"monitoring") && strcmp(s.phase,"offline") && strcmp(s.phase,"failed")) {
            snprintf(out,size,"ERR busy");
        } else {
            strcpy(apn,value);
            if (!xQueueSend(profiles,apn,0)) snprintf(out,size,"ERR busy");
            else if (!xQueueSend(requests,&req,0)) {
                xQueueReceive(profiles,apn,0);
                snprintf(out,size,"ERR busy");
            } else snprintf(out,size,"OK queued");
        }
        return true;
    }
    bool att_only = !strcmp(line, "lte test att");
    if (!strcmp(line, "lte ping") || att_only || !strcmp(line, "lte cellscan") || !strcmp(line, "lte scan") || !strcmp(line, "lte test") || !strcmp(line, "lte attach")) {
        Request req = !strcmp(line, "lte ping") ? PING : att_only ? TEST_ATT : !strcmp(line, "lte test") ? TEST :
                      !strcmp(line, "lte attach") ? ATTACH :
                      !strcmp(line, "lte cellscan") ? CELLS : SCAN;
        if (strcmp(s.phase, "monitoring")) snprintf(out, size, "ERR wait for LTE monitoring");
        else if (!xQueueSend(requests, &req, 0)) snprintf(out, size, "ERR modem busy");
        else snprintf(out, size, "OK queued");
        return true;
    }
    if (!strcmp(line, "lte fplmn")) {
        snprintf(out, size, "OK %s", *s.forbidden ? s.forbidden : "not_read");
        return true;
    }
    if (!strcmp(line, "lte operators")) {
        snprintf(out, size, "OK scan=%s truncated=%d%s%s%s%s",
                 s.scan ? s.scan : "not_run", s.operators.truncated,
                 *s.scan_error ? " error=" : "", s.scan_error,
                 *s.operators.data ? " operators=" : "", s.operators.data);
        return true;
    }
    bool idle = !strcmp(s.phase,"idle") || !strcmp(s.phase,"offline") || !strcmp(s.phase,"failed");
    bool start = !strcmp(line, "lte start") || !strcmp(line, "lte start simbase");
    bool hologram = !strcmp(line, "lte start hologram");
    if (start || hologram || !strcmp(line,"lte stop") || (sim && idle && !*s.sim)) {
        Request req = sim ? CHECK : hologram ? HOLOGRAM : start ? START : STOP;
        if (req != STOP && !idle) snprintf(out, size, "ERR LTE already running");
        else if (!xQueueSend(requests, &req, 0)) snprintf(out, size, "ERR modem busy");
        else snprintf(out, size, "OK queued");
        return true;
    }
    long long age = (esp_timer_get_time() - s.sampled)/1000000;
    if (sim) snprintf(out, size, "OK sim=%s state=%s age_s=%lld", *s.sim?s.sim:"unknown", s.phase, age);
    else if (signal) snprintf(out, size, "OK %s state=%s age_s=%lld measured=%u cmux=%d",
        *s.signal?s.signal:"unavailable", s.phase, (esp_timer_get_time()-s.measured)/1000000LL,
        (unsigned)(s.measured/1000000), s.cmux);
    else if (!strcmp(line, "lte"))
        snprintf(out, size, "OK state=%s sim=%s registration=%s operator=%s ipv4=%s apn=%s ctm=%s age_s=%lld last_reject=%s%s%s",
                 s.phase, *s.sim?s.sim:"unknown", s.reg?s.reg:"unknown", *s.carrier?s.carrier:"unknown",
                 *s.ip?s.ip:"unknown", *s.apn?s.apn:"unknown",
                 *s.profile ? s.profile + strspn(s.profile, " ") : "unknown",
                 age, *s.denial?s.denial:"none_seen", *s.error?" error=":"", s.error);
    else snprintf(out, size, "ERR use lte [start [simbase|hologram]|stop|scan|operators|fplmn|test [att]|results|radio|attach|cellscan|cells|ping [result]]");
    return true;
}
