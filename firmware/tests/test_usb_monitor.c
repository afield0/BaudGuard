#include "bg_usb_monitor.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { EMPTY = 0x20, POWERED = 0x21, OVERCURRENT = 0x01 };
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
    assert(!a.uart_enable && !a.vbus_enable && !a.send_probe);
}

static void empty_socket(void)
{
    char json[128];
    bg_usb_init(&monitor, false, 0, 0);
    bg_usb_action_t a = tick(0, EMPTY);
    isolated(a, BG_USB_CHECKING);
    assert(a.changed);
    for (unsigned ms = 1; ms <= 60000; ++ms) {
        a = tick(ms, EMPTY);
        isolated(a, ms < 1000 ? BG_USB_CHECKING : BG_USB_NOT_DETECTED);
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
    tick(1000, EMPTY);
    isolated(tick(2000, POWERED), BG_USB_CHECKING);
    bg_usb_action_t a = tick(2100, POWERED);
    assert(!a.vbus_enable);
    a = answer(2150, &a, BG_USB_PROTOCOL);
    assert(a.changed && a.report.expected && a.report.status == BG_USB_ONLINE);
    assert(a.vbus_enable && a.uart_enable && !a.report.alert);
    bool saved = a.report.expected;
    a = tick(2200, EMPTY);
    isolated(a, BG_USB_NOT_DETECTED);
    assert(a.changed && a.report.alert && a.report.faults == 1);
    assert(bg_usb_json(&a.report, json, sizeof json));
    assert(!strcmp(json, "{\"usb_status\":\"not_detected\",\"usb_expected\":true,"
                         "\"usb_alert\":true,\"usb_faults\":1}"));
    // The caller restores the inventory flag even if the module is gone at boot.
    bg_usb_init(&monitor, saved, 43, 0);
    isolated(tick(0, EMPTY), BG_USB_CHECKING);
    a = tick(1000, EMPTY);
    isolated(a, BG_USB_NOT_DETECTED);
    assert(a.report.alert && a.report.expected);
    assert(tick(1200, POWERED).report.alert);
    a = tick(1300, POWERED);
    a = answer(1301, &a, BG_USB_PROTOCOL);
    assert(a.vbus_enable && !a.report.alert && a.report.faults == 1);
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
    const uint8_t noise[] = "ESP-ROM: boot";
    assert(!bg_usb_poll(&monitor, 101, BG_CONTROL_READY, POWERED, noise, sizeof noise).vbus_enable);
    assert(!bg_usb_poll(&monitor, 102, BG_CONTROL_READY, POWERED, probe, sizeof probe).vbus_enable);
    assert(!bg_usb_poll(&monitor, 103, BG_CONTROL_READY, POWERED, ack, 9).vbus_enable);
    assert(!bg_usb_poll(&monitor, 104, BG_CONTROL_READY, POWERED, reply, sizeof reply).vbus_enable);
    a = bg_usb_poll(&monitor, 1100, BG_CONTROL_READY, POWERED, ack, sizeof ack);
    assert(a.send_probe && !a.vbus_enable);
    assert(!bg_usb_poll(&monitor, 1200, BG_CONTROL_READY, POWERED, ack, sizeof ack).vbus_enable);
    assert(tick(2100, POWERED).send_probe);
    a = tick(3100, POWERED);
    isolated(a, BG_USB_NO_REPLY);
    assert(a.report.alert && a.changed);
    isolated(tick(33099, POWERED), BG_USB_NO_REPLY);
    a = tick(33100, POWERED);
    a = answer(33101, &a, 2);
    isolated(a, BG_USB_INCOMPATIBLE);
    assert(a.report.alert && a.report.faults == 1);
    a = tick(63101, POWERED);
    a = answer(63102, &a, 1);
    assert(a.vbus_enable && !a.report.alert && a.changed);
}

static void lost_heartbeat(void)
{
    const uint64_t start = UINT32_MAX - 1000;
    bg_usb_init(&monitor, true, UINT32_MAX, start);
    tick(start, POWERED);
    bg_usb_action_t a = tick(start + 100, POWERED);
    a = answer(start + 200, &a, 1);
    assert(a.vbus_enable);
    assert(!tick(start + 5199, POWERED).send_probe);
    for (int i = 0; i < 3; ++i) {
        a = tick(start + 5200 + i * 1000, POWERED);
        assert(a.send_probe && a.vbus_enable && !a.changed);
    }
    a = tick(start + 8200, POWERED);
    isolated(a, BG_USB_NO_REPLY);
    assert(a.report.alert && a.report.faults == 1);
}

static void isolation_and_update(void)
{
    bg_usb_init(&monitor, true, 7, 0);
    tick(0, POWERED);
    bg_usb_action_t probe = tick(100, POWERED);
    assert(answer(101, &probe, 1).vbus_enable);
    bg_usb_action_t a = tick(200, OVERCURRENT);
    isolated(a, BG_USB_VBUS_FAULT);
    assert(a.report.alert);
    isolated(tick(201, POWERED), BG_USB_VBUS_FAULT);
    bg_usb_clear_fault(&monitor);
    isolated(tick(202, OVERCURRENT), BG_USB_VBUS_FAULT);
    bg_usb_clear_fault(&monitor);
    isolated(tick(203, POWERED), BG_USB_CHECKING);
    probe = tick(303, POWERED);
    a = bg_usb_poll(&monitor, 310, BG_CONTROL_UPDATER, 0, NULL, 0);
    isolated(a, BG_USB_UPDATING);
    assert(!a.report.alert);
    isolated(tick(320, POWERED), BG_USB_CHECKING);
    a = tick(420, POWERED);
    assert(!answer(421, &probe, 1).vbus_enable);
    assert(answer(422, &a, 1).vbus_enable);
    a = bg_usb_poll(&monitor, 430, BG_CONTROL_UNAVAILABLE, POWERED, NULL, 0);
    isolated(a, BG_USB_CONTROL_ERROR);
    assert(a.report.alert);
}

int main(void)
{
    empty_socket();
    discovery_and_restart();
    silent_and_stale();
    lost_heartbeat();
    isolation_and_update();
    puts("USB monitor tests passed");
    return 0;
}
