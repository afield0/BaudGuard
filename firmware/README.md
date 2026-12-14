# Optional USB controller

Both A4 assemblies use the same Walter image. The [USB monitor](components/usb_monitor/include/bg_usb_monitor.h) is an ESP-IDF component with a portable C state machine, a DevKit response helper and a JSON status encoder. The Walter and DevKit applications, UART framing driver, persistent inventory and LTE/cloud transport still need implementation. These are the interfaces for that work.

## Startup and field failures

Start watchdog supervision, AVR/SPI draining and LTE independently of USB. Start each RS-232 console as soon as the AVR is ready. Keep those sessions, buffering and LTE alive through every USB transition. Never wait for USB discovery as a condition of Walter boot, OTA acceptance or watchdog progress.

| Reported `usb_status` | Meaning and action |
| --- | --- |
| `checking` | Discover in the background. Keep upstream VBUS off. A returning rail alone cannot clear a prior outage. |
| `not_detected` | No DevKit rail at [U12 P0](../hardware/README.md#usb-control-expander). This is normal on a serial-only assembly. Alert when USB is expected. An empty socket and a dead supply look identical. |
| `no_reply` | Rail present but three application probes timed out. Alert, close USB sessions and retry after 30 s. |
| `incompatible` | The peer answered with an unsupported application protocol. Leave USB offline and report the mismatch. |
| `online` | A compatible controller answered. Enable upstream VBUS and let the host enumerate. Report the hub and each attached console separately. Zero attached consoles is valid. |
| `control_error` | Cannot trust the expander. Disable UART, attempt VBUS off when possible and report power state as unknown. |
| `vbus_fault` | P5 went low. Latch the fault, request VBUS off and require service clearance before retry. |
| `updating` | An authorized updater owns UART and U12. Suppress normal probes until it releases them. |

On loss of controller health, close only USB writers and discard pending USB input. Resume enumeration and require a new session after recovery. Do not reset Walter, cycle the AVR or automatically flash a silent controller.

## Integration contract

1. Restore `usb_expected` from commissioning or a previous successful exchange. Call `bg_usb_init` with that flag, a new random sequence seed and the monotonic time in milliseconds. Set the flag at commissioning for USB-equipped units so a first-boot failure is visible. Persist the first transition to true once. Clear only through deliberate reprovisioning. The cloud should retain its own inventory across Walter replacement or local storage loss.
2. Serialize access to U12 and [reconcile any interrupted update](../docs/recovery.md#usb-controller-recovery). Verify direction register 3 is 0xE3 and polarity register 2 is zero. Keep P4 low until the controller answers. Use bounded I²C operations. A failed read, stale sample or failed output verification goes to `BG_CONTROL_UNAVAILABLE`. Never substitute a zero input byte for a failed read.
3. From a separate task, call `bg_usb_poll` at least every 50 ms with the current time, control ownership, fresh register 0 and a complete reply if available. Use `BG_CONTROL_UPDATER` during service and leave all hardware to the updater. The poll performs no I/O, sleeps or dynamic allocation.
4. Apply `uart_enable` to active-low Walter IO4 with UART0 debug logging disabled and TX idle high. Keep IO4 high when disabled. Change only P4 for `vbus_enable` and verify the latch. On `send_probe` queue the probe once after enabling UART. Service a P5 fault immediately. If the controller returns after a fault, require a fresh exchange before enabling VBUS. Restore any outstanding service lockout across resets before allowing P4 high.
5. Queue `bg_usb_json` on `changed`, include the latest report on each authenticated heartbeat and resend on reconnect. Use the existing device identity and boot identifier in the outer envelope. Coalesce duplicate statuses, preserve the latest during an outage and send no console bytes. Keep local probes off LTE. Track actual AVR, hub and downstream port availability separately.

An equipped unit that loses the DevKit rail reports the following object.

```json
{"usb_status":"not_detected","usb_expected":true,"usb_alert":true,"usb_faults":1}
```

The same status on a fresh serial-only unit has both flags false and zero faults. The dashboard should keep its four RS-232 controls when the AVR is online, hide unusable USB ports, show **USB not detected** and alert only on a fault or a mismatch with expected inventory. Count one alert per outage. The per-boot rising-edge counter also exposes an outage that cleared while LTE was offline. A stale device heartbeat means the appliance is unreachable, so the dashboard cannot infer a new USB failure.

## Local control frames

Pass these ten-byte payloads only through the UART control channel. Never scan terminal data for a matching pattern. A suggested initial UART speed is 115200 8N1. Queue control traffic ahead of bulk console data.

| Bytes | Contents |
| --- | --- |
| 0–2 | ASCII `BGU` |
| 3 | `?` for request, `!` for reply |
| 4 | Application protocol version, currently 1 |
| 5–8 | Big-endian 32-bit sequence, echoed in the reply |
| 9 | CRC-8 over bytes 0–8, polynomial 0x07, initial value 0, no reflection or final XOR |

Call `bg_usb_respond` on the DevKit only when its application and USB service are making progress, even if the hub is unplugged. The sequence and CRC reject stale responses, accidental echoes and corrupt bytes. They provide no authentication. Keep update authorization and signed image verification separate.

Initial targets are a 1 s grace period for an empty socket, 100 ms rail settling, three 1 s response windows, 5 s health probes and 30 s retry backoff after failure. A low P0 immediately disables the UART and requests VBUS off. With power still present a hung peer can take about 8 s to flag. Confirm timing with the [bench tests](../docs/validation.md).

## Run the host tests

From the repository root, run the same C code used by the ESP-IDF component.

```sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Werror -pedantic \
  -Ifirmware/components/usb_monitor/include \
  firmware/components/usb_monitor/bg_usb_monitor.c \
  firmware/tests/test_usb_monitor.c -o build/test_usb_monitor
./build/test_usb_monitor
```
