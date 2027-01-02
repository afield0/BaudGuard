# Walter firmware components

## Standalone WIZnet prototype

The [Walter and W5500-EVB-Pico2 bench bridge](bench/README.md) provides SWD programming, local USB serial host commands, DHCP Ethernet tests and automatic Simbase LTE-M startup and on-demand signal checks. It uses the direct six-wire setup. The A15 integration below remains separate.

## Optional USB controller

The same Walter firmware design covers Rev A15 assemblies with or without USB and Ethernet. The [USB monitor](components/usb_monitor/include/bg_usb_monitor.h) is an ESP-IDF component with a portable C state machine, a Pico response helper and a JSON status encoder. The Walter and Pico applications, U12 polling driver, UART framing driver, persistent inventory and LTE/cloud transport still need implementation. These are the interfaces for that work.

A15 expects both fault inputs high when healthy, even on a serial-only board. Fit R48 and R50 on every assembly. Omit U21, U15 and U16 together on serial-only A15 builds. A10 boards pulled the spare P7 low and would trigger a false hub fault with this monitor.

### Startup and field failures

Start watchdog supervision, AVR/SPI draining and LTE independently of USB. Start each RS-232 console as soon as the AVR is ready. Keep those sessions, buffering and LTE alive through every USB transition. Never wait for USB discovery as a condition of Walter boot, OTA acceptance or watchdog progress.

| Reported `usb_status` | Meaning and action |
| --- | --- |
| `checking` | Discover in the background. Request P4 high first. Wait for P4 readback and P0 before UART. A returning rail alone cannot clear a prior outage. |
| `not_detected` | No stable Pico supply after the startup check at [U12 P0](../hardware/README.md#control-expander). This is normal on a serial-only assembly. Park P4 low. Alert when USB is expected. An empty socket and a dead supply look identical. |
| `no_reply` | Rail present but three application probes timed out. Alert, close USB sessions and retry after 30 s. |
| `incompatible` | The peer answered with an unsupported application protocol. Leave USB offline and report the mismatch. |
| `online` | A compatible controller answered. Keep both branches powered. Report the hub and each attached console separately. Zero attached consoles is valid. |
| `control_error` | Cannot trust the expander. Disable UART, attempt shared power off when possible and report power state as unknown. |
| `vbus_fault` | P5 reported a Pico branch fault. Latch the fault, request both branches off and require service clearance before retry. |
| `hub_fault` | P7 reported a fault on the J13 DC feed. Latch off both branches until service clearance. |
| `hub_vbus_fault` | Both P7 and P5 have asserted since clearance, together or on different samples. Keep both branches off. |
| `cycling` | Isolate UART and keep P4 low for a requested restart. Both USB loads lose power. |
| `discharge_fault` | P4 or P0 failed to stay low for the required dwell within 10 s. Latch off and inspect for stuck control or backfeed before clearing. |
| `updating` | An authorized updater owns SWD, UART and U12. Suppress normal probes until it releases them. |

On loss of controller health, close only USB writers and discard pending USB input. Resume enumeration and require a new session after recovery. Do not reset Walter, cycle the AVR or automatically flash a silent controller.

### Integration contract

1. Restore `usb_expected` from commissioning or a previous successful exchange. Call `bg_usb_init` with that flag, a new random sequence seed and the monotonic time in milliseconds. Set the flag at commissioning for USB-equipped units so a first-boot failure is visible. Persist the first transition to true once. Clear only through deliberate reprovisioning. The cloud should retain its own inventory across Walter replacement or local storage loss.
2. Serialize access to U12 and [reconcile any interrupted update](../docs/recovery.md#usb-controller-recovery). Verify direction register 3 is 0xA1 and polarity register 2 is zero. On cold start write zero to output register 1 before enabling outputs. Ethernet uses P1 for power and P6 for reset. Preserve both through masked USB writes to the output latch (P2–P4 only, mask 0x1C). Preserve the retained P4 setting on Walter-only resets. Verify P2 and P3 are low for normal monitoring. Use bounded I²C operations. A failed read, stale sample or failed output verification goes to `BG_CONTROL_UNAVAILABLE`. Never substitute a zero input byte for a failed read.
3. From a separate task, call `bg_usb_poll` at least every 50 ms with the current time, control ownership, fresh register 0 and a complete reply if available. Use `BG_CONTROL_UPDATER` during service and leave all hardware to the updater. The poll performs no I/O, sleeps or dynamic allocation.
4. The action `power_enable` drives **P4 for both loads**. Apply it before looking for a Pico. Verify the output latch and return a fresh input register sample including P4, P5, P7 and P0. On `uart_enable`, disable UART0 logging, park TX high and pull Walter IO4 low. On `send_probe`, queue one request. Isolate IO4 high before powering down. On either sampled fault, isolate UART, clear P2 and P4, verify the latch and persist the affected branches. Restore lockout before any restart. The updater assumes the same responsibility during service. Call `bg_usb_clear_fault` only after service clearance.
5. Queue `bg_usb_json` on `changed`, include the latest report on each authenticated heartbeat and resend on reconnect. Use the existing device identity and boot identifier in the outer envelope. Coalesce duplicate statuses, preserve the latest during an outage and send no console bytes. Keep local probes off LTE. Track actual AVR, hub and downstream port availability separately.

Read the unmodified U12 input byte. P5 (0x20) and P7 (0x80) are active low. A fault can release when P4 falls. The monitor retains the union of sampled faults until service clearance and counts one alert per continuous outage. A hub fault while the Pico stays healthy produces the following report.

```json
{"usb_status":"hub_fault","usb_expected":true,"usb_alert":true,"usb_faults":1}
```

U12 INT is unconnected. The switch limits current locally. Polling can miss short fault pulses and any fault that ends while Walter is down. Neither fault pin confirms the hub is plugged in. Check USB enumeration separately.

An equipped unit that loses the Pico rail reports the following object.

```json
{"usb_status":"not_detected","usb_expected":true,"usb_alert":true,"usb_faults":1}
```

The same status on a fresh serial-only unit has both flags false and zero faults. The dashboard should keep its four RS-232 controls when the AVR is online, hide unusable USB ports, show **USB not detected** and alert only on a fault or a mismatch with expected inventory. Count one alert per outage. The per-boot rising-edge counter also exposes an outage that cleared while LTE was offline. A stale device heartbeat means the appliance is unreachable, so the dashboard cannot infer a new USB failure.

### Local control frames

Pass these ten-byte payloads only through the UART control channel. Never scan terminal data for a matching pattern. Start link tests at 115200 8N1. Four 115200 streams need 460800 baud in one direction before framing. Test a 1 Mbaud link, bounded queues and per-port loss reporting before promising concurrent capture. Queue control traffic ahead of bulk console data.

| Bytes | Contents |
| --- | --- |
| 0–2 | ASCII `BGU` |
| 3 | `?` for request, `!` for reply |
| 4 | Application protocol version, currently 1 |
| 5–8 | Big-endian 32-bit sequence, echoed in the reply |
| 9 | CRC-8 over bytes 0–8, polynomial 0x07, initial value 0, no reflection or final XOR |

Call `bg_usb_respond` on the Pico only when its application and USB service are making progress, even if the hub is unplugged. The sequence and CRC reject stale responses, accidental echoes and corrupt bytes. They provide no authentication. Keep update authorization and signed image verification separate.

The startup grace is 1 s from the first trusted opportunity to switch on. After 100 ms of stable power, allow three 1 s response windows and check health every 5 s. A silent or incompatible powered Pico stays powered for 30 s retry intervals. A lost rail drops the link and parks P4 off until a deliberate retry or a new boot. A missed response alone never initiates a reset.

For an authorized cold restart or a retry after absence, call `bg_usb_request_cycle` from the monitor owner. Stop USB writers first. The next poll isolates the link and requests power off. Both P4 and P0 must read low for 2 s continuously before restart. A high sample or loss of readback restarts the dwell. Fault clearance also requires this discharge sequence. P0 cannot prove that hub DC is off. Validate this interval against [TP10 and TP12](../hardware/README.md#shared-usb-power). Require a fresh challenge and report actual hub recovery separately.

## Character LCD

The [panel component](components/panel/include/bg_panel.h) selects [status pages](../docs/rack.md) and tracks health and identification timing. The existing SSD1306 bitmap overlay is for earlier boards only. A15 still needs a two-line renderer, [U22 and ST7066U driver](../hardware/README.md#panel-and-mechanical-fit), health task and authenticated command transport.

1. Zero-initialize `bg_panel_t` at each boot. From one display task, call `bg_panel_view` several times a second with monotonic uptime and the timestamp of the last successful [Walter health check](../docs/watchdog.md#recovery-policy). Use zero until the first check. The display never feeds the watchdog. A stale timestamp stops the icon even if screen refresh continues.
2. On an authorized, deduplicated **Identify** or **Cancel** request, call `bg_panel_identify` once with the requested state and current uptime. Leave identification state in RAM. A lost connection must not extend the timeout.
3. Compose two rows of 16 characters. Use custom glyphs for the two run states. On `BG_PANEL_IDENTIFY` show the local ID and use `view.border` to alternate bright and dim PWM on IO5. Restore idle brightness on exit. Keep contrast fixed at RV1. Skip `bg_panel_overlay` on A15.
4. Bound I²C writes and report U22 failures. An ACK confirms only the expander. The write-only LCD provides no readback or flex presence signal. Keep USB control, serial collection and watchdog supervision independent.

## Gateway scheduling

The [emergency Internet gateway](../docs/recovery.md#emergency-internet-gateway) is a design for the Walter application. The [bench prototype](bench/README.md#isolated-lte-gateway-test) implements PPP and IPv4 NAPT for on-subnet clients with persistent enablement independent of DHCP or static addressing. A15 drivers, operator authorization and priority scheduling remain open.

- Keep LTE PPP as the uplink. Use the [W5500 in polling mode](../hardware/README.md#management-ethernet) on its own SPI bus. Bound frames and time per poll so a busy jack cannot starve AVR draining, Pico UART service, management processing or watchdog checks.
- Start with transit blocked in both directions. Apply the same gate to new and established flows. Limit NAT entries, packet buffers, queue depth and bytes per second in each direction. Drop excess traffic before it can consume console reserves. Deny activation if limits or reserves are missing.
- Use separate queues. At each transmit opportunity, serve pending console work first. Admit at most one transit packet before checking again. Enforce this at the last shared queue before the modem. Keep driver buffering bounded so a FIFO below the scheduler cannot build a backlog of transit packets. Classify console traffic by local session ownership, never by markings from ETH.
- Suspend transit in both directions and flush its queues on console backlog, low free memory or a missed service deadline. Continue servicing the console. Resume only if forwarding remains enabled after queues drain and measured headroom recovers. If pressure persists, health measurements go stale or forwarding is disabled, follow the [shutdown sequence](../docs/recovery.md#emergency-internet-gateway). Never reset Walter to recover gateway capacity.

## Run the host tests

From the repository root, run the same C code used by both ESP-IDF components.

```sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Werror -pedantic \
  -Ifirmware/components/usb_monitor/include \
  firmware/components/usb_monitor/bg_usb_monitor.c \
  firmware/tests/test_usb_monitor.c -o build/test_usb_monitor
./build/test_usb_monitor
cc -std=c11 -Wall -Wextra -Werror -pedantic \
  -Ifirmware/components/panel/include \
  firmware/components/panel/bg_panel.c \
  firmware/tests/test_panel.c -o build/test_panel
./build/test_panel
```
