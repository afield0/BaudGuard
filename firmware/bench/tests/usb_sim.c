// Native fixture for Pico USB commands. Replace the PHY and hardware functions
// only. TinyUSB performs all enumeration, control requests and FIFO handling.
#include <assert.h>
#include "services.h"
#include "tusb.h"
#include "host/hcd.h"

#define adc_init() ((void)0)
#define adc_gpio_init(x) ((void)0)
#define adc_select_input(x) ((void)0)
#define adc_read() 2048
#define gpio_init(x) ((void)0)
#define gpio_set_dir(x,y) ((void)0)
#define gpio_get(x) 1
#define get_rand_32() 0xa0000000u
#define USB_MAIN_CTRL_HOST_NDEVICE_BITS 2
#define USB_MAIN_CTRL_CONTROLLER_EN_BITS 1
static struct { unsigned main_ctrl; } regs = {3};
#define usb_hw (&regs)
static unsigned polls;
void eth_poll(void) { ++polls; }
uint32_t time_us_32(void) { return polls * 1000; }
#include "../pico/usb.c"

static const uint8_t hub_config[] = {
    9,2,25,0,1,1,0,0xe0,1, 9,4,0,0,1,9,0,0,0, 7,5,0x81,3,1,0,12
};
static const uint8_t hub_desc[] = {9,0x29,4,9,0,10,0,0,255};
#define PAIR 7,5,0x81,2,64,0,0, 7,5,2,2,64,0,0
static const uint8_t acm[] = {
    9,2,67,0,2,1,0,0x80,50, 9,4,0,0,1,2,2,1,0,
    5,0x24,0,0x10,1, 5,0x24,1,0,1, 4,0x24,2,2, 5,0x24,6,0,1,
    7,5,0x83,3,8,0,16, 9,4,1,0,2,10,0,0,0, PAIR
};
static const uint8_t cp210x[] = {9,2,32,0,1,1,0,128,50, 9,4,0,0,2,255,0,0,0, PAIR};
static const uint8_t ftdi[] = {9,2,32,0,1,1,0,128,50, 9,4,0,0,2,255,255,255,0, PAIR};
static const uint8_t ch340[] = {
    9,2,39,0,1,1,0,128,50, 9,4,0,0,3,255,1,2,0, PAIR, 7,5,0x83,3,8,0,1
};
static const struct { uint16_t vid, pid; const uint8_t *config; } devices[] = {
    {0x1234,0x5678,hub_config}, {0x1234,0x0001,acm}, {0x10c4,0xea60,cp210x},
    {0x0403,0x6001,ftdi}, {0x1a86,0x7523,ch340}
};
static uint8_t *in[6], port, change;
static bool plugged, stall;
static tusb_control_request_t request;

uint32_t tusb_time_millis_api(void) { static uint32_t t; return ++t; }
bool hcd_init(uint8_t r, const tusb_rhport_init_t *cfg) { return cfg->role == TUSB_ROLE_HOST; }
void hcd_int_handler(uint8_t r, bool in_isr) {}
void hcd_int_enable(uint8_t r) {}
void hcd_int_disable(uint8_t r) {}
bool hcd_port_connect_status(uint8_t r) { return plugged; }
void hcd_port_reset(uint8_t r) {}
void hcd_port_reset_end(uint8_t r) {}
tusb_speed_t hcd_port_speed_get(uint8_t r) { return TUSB_SPEED_FULL; }
void hcd_device_close(uint8_t r, uint8_t a) { in[a] = NULL; }
bool hcd_edpt_open(uint8_t r, uint8_t a, const tusb_desc_endpoint_t *ep) { return true; }
bool hcd_edpt_abort_xfer(uint8_t r, uint8_t a, uint8_t ep) { return true; }
bool hcd_edpt_clear_stall(uint8_t r, uint8_t a, uint8_t ep) { return false; }

bool hcd_setup_send(uint8_t r, uint8_t a, const uint8_t bytes[8])
{
    if (stall) return true;
    memcpy(&request, bytes, 8);
    if (a == HUB_ADDR && request.bRequest == 3 && request.wValue == 4) change = 16;
    hcd_event_xfer_complete(a, 0, 8, XFER_RESULT_SUCCESS, false);
    return true;
}

bool hcd_edpt_xfer(uint8_t r, uint8_t a, uint8_t ep, uint8_t *buf, uint16_t n)
{
    if (a==2 && ep==2) assert(n>0 && n<64);
    if (ep == 0x81) {
        in[a] = buf;
        return true;
    }
    if (ep == 0x80 && n) {
        int k = a == HUB_ADDR ? 0 : a ? a : port;
        uint16_t vid = devices[k].vid, pid = devices[k].pid;
        const uint8_t device[] = {18,1,0,2,k ? 0 : 9,0,0,64,vid,vid>>8,pid,pid>>8,0,1,0,0,k == 3,1};
        const uint8_t serial[] = {8,3,'A',0,'B',0,'C',0};
        const uint8_t status[] = {3,1,change,0};
        const uint8_t version[] = {0x30,0};
        const uint8_t *src;
        if (request.bRequest == 6) {
            switch (request.wValue >> 8) {
            case 1: src = device; assert(n <= sizeof(device)); break;
            case 2: src = devices[k].config; assert(n <= src[2]); break;
            case 3: src = serial; n = sizeof(serial); break;
            default: src = hub_desc; assert(n == sizeof(hub_desc)); break;
            }
        } else if (a == HUB_ADDR) {
            assert(n == 4);
            src = status;
        } else {
            assert(k == 4 && n == 2);
            src = version;
        }
        memcpy(buf, src, n);
    } else if (ep == 2 && n) {
        // Serial loopback. FTDI prepends two status bytes to each IN packet.
        unsigned off = a == 3 ? 2 : 0;
        assert(in[a] && n + off <= 64);
        memcpy(in[a] + off, buf, n);
        in[a] = NULL;
        hcd_event_xfer_complete(a, 0x81, n + off, XFER_RESULT_SUCCESS, false);
    }
    hcd_event_xfer_complete(a, ep, n, XFER_RESULT_SUCCESS, false);
    return true;
}

// Newer hosts defer enumeration while the simulated millisecond clock advances.
static void settle(void) { for (unsigned n=0;n<1000;n++) usb_poll(); }

static void expect(const char *cmd, const char *expected)
{
    char reply[BODY_MAX];
    usb_command(cmd, reply);
    usb_poll();
    if (strcmp(reply, expected)) fprintf(stderr, "%s returned %s expected %s\n", cmd, reply, expected);
    assert(!strcmp(reply, expected));
}

int main(void)
{
    char out[BODY_MAX];
    usb_start();
    expect("usb", "OK empty");
    plugged = true;
    hcd_event_device_attach(0, false);
    settle();
    expect("usb", "OK hub:0:1234:5678");
    for (port = 1; port <= 4; ++port) {
        assert(in[HUB_ADDR]);
        *in[HUB_ADDR] = 1 << port;
        change = 1;
        hcd_event_xfer_complete(HUB_ADDR, 0x81, 1, XFER_RESULT_SUCCESS, false);
        settle();
        usb_command("usb", out);
        puts(out);
        assert(handles[port - 1] == 0xa0000000u + port);
    }
    assert(strstr(out, " id:a0000003:") && !strstr(out, " id:a0000001:"));
    usb_status(out, sizeof(out));
    puts(out);
    assert(strstr(out, "hub=1 devices=4 serial=4"));
    for (unsigned i = 1; i <= 4; ++i) {
        snprintf(out, sizeof(out), "baud a000000%u 9600", i);
        expect(out, "OK");
        snprintf(out, sizeof(out), "lines a000000%u 1", i);
        expect(out, "OK");
        snprintf(out, sizeof(out), "write a000000%u 00ff%02x", i, i);
        expect(out, "OK 3");
    }
    for (unsigned i = 1; i <= 4; ++i) {
        char expected[20];
        snprintf(out, sizeof(out), "read a000000%u", i);
        snprintf(expected, sizeof(expected), "OK 00ff%02x", i);
        expect(out, expected);
        expect(out, "OK ");
    }
    // Exercise RX FIFO wrap with small reads. An undersized RX backing
    // array corrupts the next interface long before the advertised wrap.
    for (unsigned j=0; j<180; j++) {
        for (unsigned i=1; i<=4; i++) {
            char payload[99], cmd[140], expected[104];
            for (unsigned k=0;k<49;k++) sprintf(payload+2*k,"%02x",(j+i+k)&255);
            snprintf(cmd,sizeof(cmd),"write a000000%u %s",i,payload);
            expect(cmd,"OK 49");
            snprintf(cmd,sizeof(cmd),"read a000000%u",i);
            snprintf(expected,sizeof(expected),"OK %s",payload);
            expect(cmd,expected);
        }
    }
    puts("four-port RX wrap test passed");
    for (unsigned n=63;n<=256;n=n==65?256:n+1) {
        char payload[513], cmd[540], expected[530];
        for (unsigned k=0;k<n;k++) sprintf(payload+2*k,"%02x",k);
        snprintf(cmd,sizeof(cmd),"write a0000002 %s",payload);
        snprintf(expected,sizeof(expected),"OK %u",n);
        expect(cmd,expected);
        snprintf(expected,sizeof(expected),"OK %s",payload);
        expect("read a0000002",expected);
    }
    assert(stats[1].cp210x && !stats[1].pending && !stats[1].timeouts);
    puts("CP210x short USB transfers passed at 63/64/65/256 bytes");
    stall = true;
    unsigned before = polls;
    expect("baud a0000001 19200", "ERR baud");
    assert(polls - before == 150);
    plugged = false;
    hcd_event_device_remove(0, false);
    settle();
    expect("usb", "OK empty");
    expect("write a0000001 00", "ERR detached");
    usb_status(out, sizeof(out));
    puts(out);
    assert(strstr(out, "serial=0 mounts=4 removals=4"));
    puts("simulated USB tests passed");
}
