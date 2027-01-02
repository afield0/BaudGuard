// RP2350 Arm core 0, ADIv6. Direct bench wires only, no A15 bus switches.
#include "swd.h"
#include "driver/gpio.h"
#include "soc/gpio_struct.h"
#include "esp_rom_sys.h"

#define CLK (1u << 17)
#define DIO (1u << 18)
static bool connected;
static int error;

static inline void clock_bit(void)
{
    esp_rom_delay_us(1);
    GPIO.out_w1ts = CLK;
    esp_rom_delay_us(1);
    GPIO.out_w1tc = CLK;
}

static void send(uint32_t value, unsigned n)
{
    while (n--) {
        if (value & 1) GPIO.out_w1ts = DIO;
        else GPIO.out_w1tc = DIO;
        clock_bit();
        value >>= 1;
    }
}

static uint32_t receive(unsigned n)
{
    uint32_t v = 0;
    for (unsigned i = 0; i < n; i++) {
        if (GPIO.in & DIO) v |= 1u << i;
        clock_bit();
    }
    return v;
}

enum { DP = 0, AP = 1, READ = 2, WRITE = 0 };
static bool transfer(unsigned op, uint32_t *data)
{
    const unsigned header = 0x81 | (op << 1) | (__builtin_parity(op) << 5);
    for (int retry = 0; retry < 50; ++retry) {
        send(header, 8);
        GPIO.enable_w1tc = DIO;
        clock_bit(); // turnaround
        unsigned ack = receive(3);
        bool parity_ok = true;
        if (ack == 1 && (op & READ)) {
            *data = receive(32);
            parity_ok = receive(1) == __builtin_parity(*data);
        }
        clock_bit();
        GPIO.enable_w1ts = DIO;
        if (ack == 1 && !(op & READ)) {
            send(*data, 32);
            send(__builtin_parity(*data), 1);
        }
        send(0, 8);
        if (ack == 2) continue; // WAIT
        if (ack == 1 && parity_ok) return true;
        error = parity_ok ? (int)ack : 8;
        return false;
    }
    error = 2;
    return false;
}

static bool put(unsigned op, uint32_t value)
{
    return transfer(op | WRITE, &value);
}

static bool get(unsigned op, uint32_t *value)
{
    return transfer(op | READ, value);
}

static bool line_reset(void)
{
    uint32_t id;
    send(UINT32_MAX, 32);
    send(UINT32_MAX, 32);
    send(0, 8);
    if (!get(DP, &id)) return false;
    if (id == 0x4c013477) return true;
    error = 9;
    return false;
}

bool swd_connect(void)
{
    connected = false;
    gpio_set_level(17, 0);
    gpio_set_level(18, 1);
    const gpio_config_t config = {
        .pin_bit_mask = CLK | DIO, .mode = GPIO_MODE_INPUT_OUTPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&config));
    if (!line_reset()) {
        // JTAG to dormant, selection alert, 4 clocks low, activate SWD.
        send(UINT32_MAX, 32);
        send(UINT32_MAX, 32);
        send(0xe3bc, 16);
        send(0xffff, 16);
        send(0x6209f392, 32);
        send(0x86852d95, 32);
        send(0xe3ddafe9, 32);
        send(0x19bc0ea2, 32);
        send(0, 4);
        send(0x1a, 8);
        if (!line_reset()) return false;
    }
    // Clear sticky errors, select bank zero, request debug and system power.
    if (!put(DP, 0x1e) || !put(DP | 8, 0) || !put(DP | 4, 0x50000000)) return false;
    for (unsigned i = 0; i < 100; ++i) {
        uint32_t status;
        if (!get(DP | 4, &status)) return false;
        if ((status & 0xf0000000) == 0xf0000000) {
            // AP at 0x2000, MEM-AP registers at offset 0xd00.
            if (!put(DP | 8, 0x2d00) || !put(AP, 0x23000012)) return false;
            error = 0;
            connected = true;
            return true;
        }
    }
    error = 10;
    return false;
}

bool swd_mem(uint32_t addr, uint32_t *words, unsigned count, bool write)
{
    if (!connected || !count || (addr & 3) || count > (1024 - (addr & 1023)) / 4) {
        error = 11;
        return false;
    }
    if (!put(AP | 4, addr)) return false;
    // AP reads are posted. Read RDBUFF to collect the final word or fence writes.
    uint32_t unused;
    if (write) {
        for (unsigned i = 0; i < count; ++i)
            if (!put(AP | 12, words[i])) return false;
        return get(DP | 12, &unused);
    }
    if (!get(AP | 12, &unused)) return false;
    for (unsigned i = 0; i + 1 < count; ++i)
        if (!get(AP | 12, &words[i])) return false;
    return get(DP | 12, words + count - 1);
}

void swd_release(void)
{
    connected = false;
    gpio_set_direction(17, GPIO_MODE_INPUT);
    gpio_set_direction(18, GPIO_MODE_INPUT);
    gpio_set_pull_mode(17, GPIO_FLOATING);
    gpio_set_pull_mode(18, GPIO_FLOATING);
}

int swd_error(void) { return error; }
