#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define MODEM UART_NUM_1
#define RESET GPIO_NUM_45
#define WAIT(ms) vTaskDelay(pdMS_TO_TICKS(ms))

// Only print solicited status fields. Never request SIM or equipment IDs.
static void report(const char *line)
{
    static const char *states[] = {
        "not searching", "home", "searching", "denied", "unknown", "roaming"
    };
    int state, quality, power;
    if (sscanf(line, "+CEREG: %*d,%d", &state) == 1 && state >= 0 && state < 6)
        printf("Registration %s | %s\n", states[state], line);
    else if (sscanf(line, "+CESQ: %*d,%*d,%*d,%*d,%d,%d", &quality, &power) == 2) {
        if (power >= 0 && power <= 97 && quality >= 0 && quality <= 34)
            printf("LTE RSRP ~%d dBm, RSRQ ~%.1f dB\n", power-141, quality*0.5-20);
        else
            printf("LTE signal unavailable | %s\n", line);
    } else if (!strncmp(line, "+COPS:", 6)) {
        printf("Operator | %s\n", line);
    } else if (!strncmp(line, "+CGPADDR:", 9)) {
        printf("IPv4 | %s\n", line);
    } else {
        puts(line);
    }
}

// Each query has at most one matching line. Skip echoes and unsolicited events.
static bool command(const char *cmd, const char *prefix, const char *expected, int seconds)
{
    char line[256];
    size_t n = 0;
    bool matched = !prefix;
    uart_write_bytes(MODEM, cmd, strlen(cmd));
    uart_write_bytes(MODEM, "\r\n", 2);
    int64_t end = esp_timer_get_time() + seconds * 1000000LL;
    while (esp_timer_get_time() < end) {
        char c;
        if (uart_read_bytes(MODEM, &c, 1, pdMS_TO_TICKS(100)) != 1) continue;
        if (c != '\r' && c != '\n') {
            if (n < sizeof(line)-1) line[n++] = c;
            continue;
        }
        if (!n) continue;
        line[n] = 0;
        n = 0;
        if (!strcmp(line, "OK")) return matched;
        if (strstr(line, "ERROR")) {
            printf("%s failed | %s\n", cmd, line);
            return false;
        }
        if (prefix && !strncmp(line, prefix, strlen(prefix))) {
            report(line);
            matched = !expected || !strcmp(line, expected);
        }
    }
    printf("%s timed out\n", cmd);
    return false;
}

static bool start_lte(void)
{
    gpio_set_level(RESET, 0);
    WAIT(20);
    gpio_set_level(RESET, 1);
    WAIT(3000);
    uart_flush_input(MODEM);
    for (int i=0; !command("AT", NULL, NULL, 2); ++i)
        if (i == 4) return false;
    if (!command("ATE0", NULL, NULL, 3) ||
        !command("AT+CMEE=2", NULL, NULL, 3) ||
        !command("AT+CFUN=4", NULL, NULL, 20) ||
        !command("AT+SQNMODEACTIVE?", "+SQNMODEACTIVE:", "+SQNMODEACTIVE: 1", 5)) {
        puts("Check modem and LTE-M mode (expected 1)");
        return false;
    }
    for (int i=0; !command("AT+CPIN?", "+CPIN:", "+CPIN: READY", 5); ++i) {
        if (i == 9) return false;
        WAIT(2000);
    }
    puts("SIM readable. Carrier activation is separate.");
    return command("AT+CEREG=5", NULL, NULL, 5) &&
           command("AT+CGDCONT=1,\"IP\",\"simbase\"", NULL, NULL, 5) &&
           command("AT+CFUN=1", NULL, NULL, 30) &&
           command("AT+COPS=0", NULL, NULL, 180);
}

void app_main(void)
{
    const uart_config_t cfg = {
        .baud_rate = 115200, .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE, .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_CTS_RTS, .rx_flow_ctrl_thresh = 122,
        .source_clk = UART_SCLK_DEFAULT
    };
    ESP_ERROR_CHECK(gpio_reset_pin(RESET));
    ESP_ERROR_CHECK(gpio_set_direction(RESET, GPIO_MODE_OUTPUT));
    ESP_ERROR_CHECK(uart_driver_install(MODEM, 4096, 512, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(MODEM, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(MODEM, 48, 14, 21, 47));
    puts("BaudGuard | Walter LTE-M | simbase | GNSS disabled");
    if (!start_lte()) {
        for (;;) {
            puts("Setup failed. Reset with console open to see the failing command.");
            WAIT(15000);
        }
    }
    for (;;) {
        printf("\n[%lld s] LTE-M | APN simbase | CID 1\n", esp_timer_get_time()/1000000LL);
        command("AT+CPIN?", "+CPIN:", NULL, 5);
        command("AT+CEREG?", "+CEREG:", NULL, 5);
        command("AT+CESQ", "+CESQ:", NULL, 5);
        command("AT+COPS?", "+COPS:", NULL, 5);
        command("AT+CGPADDR=1", "+CGPADDR:", NULL, 5);
        WAIT(15000);
    }
}
