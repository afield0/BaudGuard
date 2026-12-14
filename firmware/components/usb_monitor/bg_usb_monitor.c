#include "bg_usb_monitor.h"

#include <inttypes.h>
#include <stdio.h>

enum {
    KIT_PWR = 1u << 0,
    FAULT_N = 1u << 5,
    STARTUP_MS = 1000,
    SETTLE_MS = 100,
    REPLY_MS = 1000,
    MAX_ATTEMPTS = 3,
    HEALTH_MS = 5000,
    RETRY_MS = 30000,
};

// Separate control frames from terminal traffic. CRC-8/ATM, polynomial 0x07.
static uint8_t checksum(const uint8_t *frame)
{
    uint8_t crc = 0;
    for (size_t i = 0; i < BG_USB_FRAME_SIZE - 1; ++i) {
        crc ^= frame[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (uint8_t)((crc << 1) ^ ((crc & 0x80) ? 0x07 : 0));
    }
    return crc;
}

static bool valid(const uint8_t *f, size_t len, uint8_t type)
{
    return f && len == BG_USB_FRAME_SIZE && f[0] == 'B' && f[1] == 'G' &&
           f[2] == 'U' && f[3] == type && f[9] == checksum(f);
}

static uint32_t sequence(const uint8_t *f)
{
    return (uint32_t)f[5] << 24 | (uint32_t)f[6] << 16 |
           (uint32_t)f[7] << 8 | f[8];
}

static void frame(uint8_t *f, uint8_t type, uint8_t version, uint32_t id)
{
    f[0] = 'B';
    f[1] = 'G';
    f[2] = 'U';
    f[3] = type;
    f[4] = version;
    for (int i = 8; i >= 5; --i) {
        f[i] = (uint8_t)id;
        id >>= 8;
    }
    f[9] = checksum(f);
}

bool bg_usb_respond(const uint8_t *probe, size_t length, uint8_t version,
                    uint8_t reply[BG_USB_FRAME_SIZE])
{
    if (!valid(probe, length, '?'))
        return false;
    frame(reply, '!', version, sequence(probe));
    return true;
}

void bg_usb_init(bg_usb_monitor_t *m, bool expected, uint32_t seed, uint64_t now_ms)
{
    *m = (bg_usb_monitor_t){
        .report = {.status = BG_USB_CHECKING, .expected = expected},
        .startup_ms = now_ms,
        .sequence = seed,
        .first_poll = true,
    };
}

void bg_usb_clear_fault(bg_usb_monitor_t *m)
{
    m->fault_latched = false;
}

static void probe_host(bg_usb_monitor_t *m, uint64_t now_ms, const uint8_t *reply,
                       size_t length, bg_usb_action_t *action)
{
    if (!m->powered) {
        m->powered = true;
        m->deadline_ms = now_ms + SETTLE_MS;
        m->report.status = BG_USB_CHECKING;
    }
    if (now_ms < m->deadline_ms) {
        if (m->attempts && valid(reply, length, '!') && sequence(reply) == m->sequence) {
            m->attempts = 0;
            m->report.expected = true;
            bool compatible = reply[4] == BG_USB_PROTOCOL;
            m->report.status = compatible ? BG_USB_ONLINE : BG_USB_INCOMPATIBLE;
            m->deadline_ms = now_ms + (compatible ? HEALTH_MS : RETRY_MS);
        }
    } else if (m->attempts == MAX_ATTEMPTS) {
        m->report.status = BG_USB_NO_REPLY;
        m->attempts = 0;
        m->deadline_ms = now_ms + RETRY_MS;
    } else {
        frame(action->probe, '?', BG_USB_PROTOCOL, ++m->sequence);
        action->send_probe = true;
        ++m->attempts;
        m->deadline_ms = now_ms + REPLY_MS;
    }
    action->vbus_enable = m->report.status == BG_USB_ONLINE;
    action->uart_enable = action->vbus_enable || m->attempts > 0;
}

bg_usb_action_t bg_usb_poll(bg_usb_monitor_t *m, uint64_t now_ms,
                            bg_usb_control_t control, uint8_t u12_inputs,
                            const uint8_t *reply, size_t length)
{
    bg_usb_action_t action = {0};
    bg_usb_report_t prev = m->report;
    if (control == BG_CONTROL_READY && !(u12_inputs & FAULT_N))
        m->fault_latched = true;

    if (control == BG_CONTROL_READY && !m->fault_latched && (u12_inputs & KIT_PWR)) {
        probe_host(m, now_ms, reply, length, &action);
    } else {
        // Never keep an outstanding challenge across a power loss or ROM update.
        m->powered = false;
        m->attempts = 0;
        if (control == BG_CONTROL_UPDATER)
            m->report.status = BG_USB_UPDATING;
        else if (control != BG_CONTROL_READY)
            m->report.status = BG_USB_CONTROL_ERROR;
        else if (m->fault_latched)
            m->report.status = BG_USB_VBUS_FAULT;
        else if (now_ms - m->startup_ms < STARTUP_MS && prev.status == BG_USB_CHECKING)
            m->report.status = BG_USB_CHECKING;
        else
            m->report.status = BG_USB_NOT_DETECTED;
    }

    switch (m->report.status) {
    case BG_USB_CHECKING:
        // A returning rail alone cannot clear a prior outage. Wait for the reply.
        m->report.alert = prev.alert;
        break;
    case BG_USB_UPDATING:
    case BG_USB_ONLINE:
        m->report.alert = false;
        break;
    case BG_USB_NOT_DETECTED:
        m->report.alert = m->report.expected;
        break;
    default:
        m->report.alert = true;
    }
    if (m->report.alert && !prev.alert)
        ++m->report.faults;
    action.changed = m->first_poll || prev.status != m->report.status ||
                     prev.expected != m->report.expected;
    action.report = m->report;
    m->first_poll = false;
    return action;
}

bool bg_usb_json(const bg_usb_report_t *report, char *out, size_t capacity)
{
    static const char *const names[] = {
        [BG_USB_CHECKING] = "checking",
        [BG_USB_NOT_DETECTED] = "not_detected",
        [BG_USB_NO_REPLY] = "no_reply",
        [BG_USB_INCOMPATIBLE] = "incompatible",
        [BG_USB_ONLINE] = "online",
        [BG_USB_CONTROL_ERROR] = "control_error",
        [BG_USB_VBUS_FAULT] = "vbus_fault",
        [BG_USB_UPDATING] = "updating",
    };
    if ((unsigned)report->status >= sizeof names / sizeof names[0])
        return false;
    int n = snprintf(out, capacity,
                     "{\"usb_status\":\"%s\",\"usb_expected\":%s,"
                     "\"usb_alert\":%s,\"usb_faults\":%" PRIu32 "}",
                     names[report->status], report->expected ? "true" : "false",
                     report->alert ? "true" : "false", report->faults);
    return n >= 0 && (size_t)n < capacity;
}
