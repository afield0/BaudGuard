#include "bg_usb_monitor.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { EMPTY = 0xa0, POWERED = 0xb1, OVERCURRENT = 0x81, HUB_FAULT = 0x31 };
static bg_usb_monitor_t monitor;

static bg_usb_action_t tick(uint64_t ms, uint8_t inputs)
{
    return bg_usb_poll(&monitor, ms, BG_CONTROL_READY, inputs, NULL, 0);
}

static bg_usb_action_t answer(uint64_t ms, const bg_usb_action_t *request, uint8_t version)
{
    uint8_t reply[BG_USB_FRAME_SIZE];
    assert(request->send_probe && request->uart_enable);
    assert(bg_usb_respond(request->probe, sizeof request->probe, version, reply));
    return bg_usb_poll(&monitor, ms, BG_CONTROL_READY, POWERED, reply, sizeof reply);
}

static void isolated(bg_usb_action_t a, bg_usb_status_t state)
{
    assert(a.report.status == state);
    assert(!a.uart_enable && !a.power_enable && !a.send_probe);
}

static void waiting(bg_usb_action_t a, bg_usb_status_t state)
{
    assert(a.report.status == state);
    assert(!a.uart_enable && a.power_enable && !a.send_probe);
}

static void empty_socket(void)
{
    char json[128];
    bg_usb_init(&monitor, false, 0, 0);
    bg_usb_action_t a = tick(0, EMPTY);
    waiting(a, BG_USB_CHECKING);
    assert(a.changed);
    for (unsigned ms = 1; ms <= 60000; ++ms) {
        a = tick(ms, EMPTY);
        if (ms < 1000)
            waiting(a, BG_USB_CHECKING);
        else
            isolated(a, BG_USB_NOT_DETECTED);
        assert(a.changed == (ms == 1000));
        assert(!a.report.alert && !a.report.expected && !a.report.faults);
    }
    assert(bg_usb_json(&a.report, json, sizeof json));
    assert(!strcmp(json, "{\"usb_status\":\"not_detected\",\"usb_expected\":false,"
                         "\"usb_alert\":false,\"usb_faults\":0}"));
    assert(!bg_usb_json(&a.report, json, 8));
}

static void discovery_and_restart(void)
{
    char json[128];
    bg_usb_init(&monitor, false, 42, 0);
    tick(0, EMPTY);
    isolated(tick(1000, EMPTY), BG_USB_NOT_DETECTED);
    isolated(tick(1100, POWERED), BG_USB_NOT_DETECTED);
    assert(bg_usb_request_cycle(&monitor));
    isolated(tick(1200, EMPTY), BG_USB_CYCLING);
    isolated(tick(3200, EMPTY), BG_USB_CYCLING);
    waiting(tick(3300, EMPTY), BG_USB_CHECKING);
    waiting(tick(3400, POWERED), BG_USB_CHECKING);
    bg_usb_action_t a = tick(3500, POWERED);
    assert(a.power_enable);
    a = answer(3550, &a, BG_USB_PROTOCOL);
    assert(a.changed && a.report.expected && a.report.status == BG_USB_ONLINE);
    assert(a.power_enable && a.uart_enable && !a.report.alert);
    bool saved = a.report.expected;
    a = tick(3600, EMPTY);
    isolated(a, BG_USB_NOT_DETECTED);
    assert(a.changed && a.report.alert && a.report.faults == 1);
    assert(bg_usb_json(&a.report, json, sizeof json));
    assert(!strcmp(json, "{\"usb_status\":\"not_detected\",\"usb_expected\":true,"
                         "\"usb_alert\":true,\"usb_faults\":1}"));
    // The caller restores the inventory flag even if the module is gone at boot.
    bg_usb_init(&monitor, saved, 43, 0);
    waiting(tick(0, EMPTY), BG_USB_CHECKING);
    a = tick(1000, EMPTY);
    isolated(a, BG_USB_NOT_DETECTED);
    assert(a.report.alert && a.report.expected);
    isolated(tick(1200, POWERED), BG_USB_NOT_DETECTED);
    assert(bg_usb_request_cycle(&monitor));
    assert(tick(1300, EMPTY).report.alert);
    assert(tick(3300, EMPTY).report.alert);
    assert(tick(3350, EMPTY).report.alert);
    assert(tick(3400, POWERED).report.alert);
    a = tick(3500, POWERED);
    a = answer(3501, &a, BG_USB_PROTOCOL);
    assert(a.power_enable && !a.report.alert && a.report.faults == 1);
}

static void silent_and_stale(void)
{
    bg_usb_init(&monitor, true, 0x12345677, 0);
    tick(0, POWERED);
    bg_usb_action_t a = tick(100, POWERED);
    const uint8_t probe[] = {'B','G','U','?',1,0x12,0x34,0x56,0x78,0x3a};
    const uint8_t ack[] = {'B','G','U','!',1,0x12,0x34,0x56,0x78,0x1d};
    uint8_t reply[BG_USB_FRAME_SIZE];
    assert(!memcmp(a.probe, probe, sizeof probe));
    assert(bg_usb_respond(a.probe, sizeof a.probe, 1, reply));
    assert(!memcmp(ack, reply, sizeof ack));
    assert(!bg_usb_respond(ack, sizeof ack, 1, reply));
    reply[9] ^= 1;
    const uint8_t noise[] = "unrelated console traffic";
    assert(bg_usb_poll(&monitor, 101, BG_CONTROL_READY, POWERED, noise, sizeof noise).report.status == BG_USB_CHECKING);
    assert(bg_usb_poll(&monitor, 102, BG_CONTROL_READY, POWERED, probe, sizeof probe).report.status == BG_USB_CHECKING);
    assert(bg_usb_poll(&monitor, 103, BG_CONTROL_READY, POWERED, ack, 9).report.status == BG_USB_CHECKING);
    assert(bg_usb_poll(&monitor, 104, BG_CONTROL_READY, POWERED, reply, sizeof reply).report.status == BG_USB_CHECKING);
    a = bg_usb_poll(&monitor, 1100, BG_CONTROL_READY, POWERED, ack, sizeof ack);
    assert(a.send_probe && a.power_enable);
    assert(bg_usb_poll(&monitor, 1200, BG_CONTROL_READY, POWERED, ack, sizeof ack).report.status == BG_USB_CHECKING);
    assert(tick(2100, POWERED).send_probe);
    a = tick(3100, POWERED);
    waiting(a, BG_USB_NO_REPLY);
    assert(a.report.alert && a.changed);
    waiting(tick(33099, POWERED), BG_USB_NO_REPLY);
    a = tick(33100, POWERED);
    a = answer(33101, &a, 2);
    waiting(a, BG_USB_INCOMPATIBLE);
    assert(a.report.alert && a.report.faults == 1);
    a = tick(63101, POWERED);
    a = answer(63102, &a, 1);
    assert(a.power_enable && !a.report.alert && a.changed);
}

static void lost_heartbeat(void)
{
    const uint64_t start = UINT32_MAX - 1000;
    bg_usb_init(&monitor, true, UINT32_MAX, start);
    tick(start, POWERED);
    bg_usb_action_t a = tick(start + 100, POWERED);
    a = answer(start + 200, &a, 1);
    assert(a.power_enable);
    assert(!tick(start + 5199, POWERED).send_probe);
    for (int i = 0; i < 3; ++i) {
        a = tick(start + 5200 + i * 1000, POWERED);
        assert(a.send_probe && a.power_enable && !a.changed);
    }
    a = tick(start + 8200, POWERED);
    waiting(a, BG_USB_NO_REPLY);
    assert(a.report.alert && a.report.faults == 1);
}

static void isolation_and_update(void)
{
    bg_usb_init(&monitor, true, 7, 0);
    tick(0, POWERED);
    bg_usb_action_t probe = tick(100, POWERED);
    assert(answer(101, &probe, 1).power_enable);
    bg_usb_action_t a = tick(200, OVERCURRENT);
    isolated(a, BG_USB_VBUS_FAULT);
    assert(a.report.alert);
    isolated(tick(201, POWERED), BG_USB_VBUS_FAULT);
    bg_usb_clear_fault(&monitor);
    isolated(tick(202, OVERCURRENT), BG_USB_VBUS_FAULT);
    bg_usb_clear_fault(&monitor);
    isolated(tick(203, POWERED), BG_USB_CYCLING);
    isolated(tick(204, EMPTY), BG_USB_CYCLING);
    isolated(tick(2204, EMPTY), BG_USB_CYCLING);
    waiting(tick(2205, POWERED), BG_USB_CHECKING);
    probe = tick(2305, POWERED);
    a = bg_usb_poll(&monitor, 2312, BG_CONTROL_UPDATER, 0, NULL, 0);
    isolated(a, BG_USB_UPDATING);
    assert(!a.report.alert);
    waiting(tick(2322, POWERED), BG_USB_CHECKING);
    a = tick(2422, POWERED);
    assert(answer(2423, &probe, 1).report.status == BG_USB_CHECKING);
    assert(answer(2424, &a, 1).power_enable);
    a = bg_usb_poll(&monitor, 2432, BG_CONTROL_UNAVAILABLE, POWERED, NULL, 0);
    isolated(a, BG_USB_CONTROL_ERROR);
    assert(a.report.alert);
}

static void shared_cycle(void)
{
    bg_usb_init(&monitor, true, 1, 0);
    assert(!bg_usb_request_cycle(&monitor));
    // A late first usable I2C sample must still get a full startup window.
    waiting(tick(5000, EMPTY), BG_USB_CHECKING);
    waiting(tick(5100, 0xa1), BG_USB_CHECKING); // P0 high with P4 off
    waiting(tick(5200, 0xb0), BG_USB_CHECKING); // P4 high before P0
    waiting(tick(5300, POWERED), BG_USB_CHECKING);
    bg_usb_action_t old = tick(5400, POWERED);
    assert(bg_usb_request_cycle(&monitor));
    assert(!bg_usb_request_cycle(&monitor));
    isolated(tick(5450, POWERED), BG_USB_CYCLING);
    isolated(tick(5500, EMPTY), BG_USB_CYCLING);
    isolated(tick(7499, 0xa1), BG_USB_CYCLING);
    isolated(tick(7500, EMPTY), BG_USB_CYCLING);
    isolated(tick(9499, EMPTY), BG_USB_CYCLING);
    isolated(tick(9500, EMPTY), BG_USB_CYCLING);
    waiting(tick(9550, EMPTY), BG_USB_CHECKING);
    waiting(tick(9600, POWERED), BG_USB_CHECKING);
    bg_usb_action_t next = tick(9700, POWERED);
    assert(answer(9710, &old, 1).report.status == BG_USB_CHECKING);
    assert(answer(9720, &next, 1).report.status == BG_USB_ONLINE);
    assert(bg_usb_request_cycle(&monitor));
    isolated(tick(9750, OVERCURRENT), BG_USB_VBUS_FAULT);
    assert(!bg_usb_request_cycle(&monitor));
    isolated(tick(12000, EMPTY), BG_USB_VBUS_FAULT);
}

static void interrupted_discharge(void)
{
    bg_usb_init(&monitor, true, 7, 0);
    tick(0, POWERED);
    assert(bg_usb_request_cycle(&monitor));
    isolated(tick(1, EMPTY), BG_USB_CYCLING);
    isolated(bg_usb_poll(&monitor, 1900, BG_CONTROL_UNAVAILABLE, 0, NULL, 0),
             BG_USB_CONTROL_ERROR);
    assert(!bg_usb_request_cycle(&monitor));
    isolated(tick(2200, EMPTY), BG_USB_CYCLING);
    isolated(tick(2250, EMPTY), BG_USB_CYCLING);
    isolated(tick(2300, 0xa1), BG_USB_CYCLING);
    bg_usb_action_t a = tick(12200, 0xa1);
    isolated(a, BG_USB_DISCHARGE_FAULT);
    assert(a.report.alert && !bg_usb_request_cycle(&monitor));
    isolated(tick(20000, EMPTY), BG_USB_DISCHARGE_FAULT);
    bg_usb_clear_fault(&monitor);
    isolated(tick(20001, EMPTY), BG_USB_CYCLING);
    isolated(tick(22001, EMPTY), BG_USB_CYCLING);
    waiting(tick(22051, EMPTY), BG_USB_CHECKING);
}

static void independent_ethernet_control(void)
{
    // P1 powers Ethernet and P6 requests reset. Neither bit describes the Pico.
    const uint8_t enable = 1u << 1, reset = 1u << 6;
    bg_usb_init(&monitor, false, 42, 0);
    waiting(tick(0, EMPTY | reset), BG_USB_CHECKING);
    waiting(tick(100, EMPTY | enable | reset), BG_USB_CHECKING);
    isolated(tick(1000, EMPTY | enable), BG_USB_NOT_DETECTED);

    bg_usb_init(&monitor, true, 42, 0);
    waiting(tick(0, POWERED | enable), BG_USB_CHECKING);
    bg_usb_action_t probe = tick(100, POWERED | enable | reset);
    bg_usb_action_t online = answer(150, &probe, BG_USB_PROTOCOL);
    assert(online.report.status == BG_USB_ONLINE && online.uart_enable);
    isolated(tick(200, OVERCURRENT | enable), BG_USB_VBUS_FAULT);
}

static void hub_faults(void)
{
    char json[128];
    bg_usb_init(&monitor, true, 42, 0);
    waiting(tick(0, POWERED), BG_USB_CHECKING);
    bg_usb_action_t probe = tick(100, POWERED);
    assert(answer(150, &probe, BG_USB_PROTOCOL).report.status == BG_USB_ONLINE);

    // P7 alone, even with Ethernet outputs high. P5 stays healthy.
    bg_usb_action_t a = tick(200, HUB_FAULT | 0x42);
    isolated(a, BG_USB_HUB_FAULT);
    assert(a.changed && a.report.alert && a.report.faults == 1);
    assert(bg_usb_json(&a.report, json, sizeof json));
    assert(strstr(json, "\"usb_status\":\"hub_fault\""));
    a = tick(250, EMPTY);
    isolated(a, BG_USB_HUB_FAULT);
    assert(!a.changed && !bg_usb_request_cycle(&monitor));

    // Never treat the placeholder byte from a failed or skipped read as a fault.
    isolated(bg_usb_poll(&monitor, 300, BG_CONTROL_UNAVAILABLE, 0, NULL, 0),
             BG_USB_CONTROL_ERROR);
    a = bg_usb_poll(&monitor, 350, BG_CONTROL_UPDATER, 0, NULL, 0);
    isolated(a, BG_USB_UPDATING);
    assert(a.report.alert);
    isolated(tick(400, EMPTY), BG_USB_HUB_FAULT);
    a = tick(450, OVERCURRENT);
    isolated(a, BG_USB_BOTH_FAULTS);
    assert(a.changed && a.report.faults == 1);
    assert(bg_usb_json(&a.report, json, sizeof json));
    assert(strstr(json, "\"usb_status\":\"hub_vbus_fault\""));
    isolated(tick(500, EMPTY), BG_USB_BOTH_FAULTS);

    bg_usb_clear_fault(&monitor);
    isolated(tick(550, HUB_FAULT), BG_USB_HUB_FAULT);
    bg_usb_clear_fault(&monitor);
    isolated(tick(600, EMPTY), BG_USB_CYCLING);
    isolated(tick(2600, EMPTY), BG_USB_CYCLING);
    waiting(tick(2650, EMPTY), BG_USB_CHECKING);

    bg_usb_init(&monitor, false, 42, 0);
    a = tick(0, 0x11); // Both faults on the same read.
    isolated(a, BG_USB_BOTH_FAULTS);
    assert(a.report.alert && !a.report.expected);
}

int main(void)
{
    hub_faults();
    independent_ethernet_control();
    interrupted_discharge();
    shared_cycle();
    empty_socket();
    discovery_and_restart();
    silent_and_stale();
    lost_heartbeat();
    isolation_and_update();
    puts("USB monitor tests passed");
    return 0;
}
