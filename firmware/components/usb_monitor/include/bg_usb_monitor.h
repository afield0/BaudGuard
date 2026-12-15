#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BG_USB_FRAME_SIZE 10
#define BG_USB_PROTOCOL 1

typedef enum {
    BG_USB_CHECKING,
    BG_USB_NOT_DETECTED,
    BG_USB_NO_REPLY,
    BG_USB_INCOMPATIBLE,
    BG_USB_ONLINE,
    BG_USB_CONTROL_ERROR,
    BG_USB_VBUS_FAULT,
    BG_USB_UPDATING,
    BG_USB_CYCLING,
    BG_USB_DISCHARGE_FAULT,
    BG_USB_HUB_FAULT,
    BG_USB_BOTH_FAULTS,
} bg_usb_status_t;

typedef enum {
    BG_CONTROL_UNAVAILABLE,  // Failed, stale or unverified expander read
    BG_CONTROL_READY,        // U12 configured, fresh register 0 sample
    BG_CONTROL_UPDATER,      // Exclusive SWD, UART and expander ownership
} bg_usb_control_t;

typedef struct {
    bg_usb_status_t status;
    bool expected;
    bool alert;
    uint32_t faults;         // Rising edges since Walter boot, including LTE outages
} bg_usb_report_t;

typedef struct {
    bg_usb_report_t report;
    bool changed;            // Queue report on change and resend on reconnect/heartbeat
    bool uart_enable;        // IO4 low when enabled
    bool power_enable;       // P4 supplies BOTH the Pico and the hub
    bool send_probe;         // Send once after applying the UART enable
    uint8_t probe[BG_USB_FRAME_SIZE];
} bg_usb_action_t;

typedef enum {
    BG_POWER_START,
    BG_POWER_REQUESTED,
    BG_POWER_PARKED,
    BG_POWER_CUT,
    BG_POWER_DWELL,
    BG_POWER_LOCKOUT,
} bg_usb_power_t;

typedef struct {
    bg_usb_report_t report;
    bg_usb_power_t power;
    uint64_t phase_ms;
    uint64_t cut_ms;
    uint64_t deadline_ms;
    uint32_t sequence;
    unsigned attempts;
    bool powered;
    uint8_t fault_latched;   // U12 fault bits observed low since service clear
    bool first_poll;
} bg_usb_monitor_t;

// Restore the commissioned or previously discovered expectation across reboots.
// Use a fresh random seed each boot. All times are monotonic milliseconds.
void bg_usb_init(bg_usb_monitor_t *m, bool expected, uint32_t seed, uint64_t now_ms);

// Single owner. Pass one complete control frame or NULL, 0. Never pass console data.
// While the updater owns the hardware, ignore all returned hardware actions.
bg_usb_action_t bg_usb_poll(bg_usb_monitor_t *m, uint64_t now_ms,
                            bg_usb_control_t control, uint8_t u12_inputs,
                            const uint8_t *reply, size_t length);

// Call only after service approval. A continuing fault will latch again.
void bg_usb_clear_fault(bg_usb_monitor_t *m);

// Explicit service request, including retry after an empty socket. Single owner.
// Reject during update, failed control, a fault lockout or an existing cycle.
bool bg_usb_request_cycle(bg_usb_monitor_t *m);

// Pico side. Only answer from a running USB application, including with no hub.
bool bg_usb_respond(const uint8_t *probe, size_t length, uint8_t version,
                    uint8_t reply[BG_USB_FRAME_SIZE]);

// Render a heartbeat object. Returns false if the destination is too small.
bool bg_usb_json(const bg_usb_report_t *report, char *out, size_t capacity);
