# Front panel and rack features

The display should answer three questions at the rack. Is the modem attached? Can the cloud reach the device through its outbound connection? Which consoles are active?

## Example display

```text
BaudGuard    BG-0042
LTE-M     -97 dBm
Cloud ACK     12s
Inlet       28.4 C
Port    1  2  3  4
RX      *  .  *  .
TX      .  .  *  .
Drops   0  0  2  0
```

Illustrative values for a 128 × 64 screen with a 6 × 8 font. Use a page button for details and a short press to wake the screen. Dim or blank idle pixels. Keep credentials, SIM identifiers and serial text off the panel.

| Field | Behavior |
| --- | --- |
| LTE | Distinguish no SIM, searching, registered and data session active. Label the metric as RSRP on the detail page. Display unknown when no fresh measurement exists. |
| Cloud | Show time since the last authenticated application-level heartbeat acknowledgement. Mark stale after three missed intervals. Distinguish a live cloud connection from an active operator session. |
| RX / TX | Latch byte activity per port for one refresh window. Show direction from BaudGuard’s perspective. Quiet serial lines cannot prove a cable is connected. |
| Drops | Count hardware overruns and software queue drops separately. Mark gaps in console history. Include framing errors on the detail page. |
| Temperature | Display the local reading, recent maximum and alarm status. Report sensor failure explicitly. |

Place the TMP75B beside an intake vent away from the modem, power regulator and OLED. Compare it with a reference probe under LTE load. Label it enclosure temperature until inlet accuracy is demonstrated. Use configurable warning thresholds with hysteresis and a dwell time. Avoid automatic power cycling on a temperature reading alone.

Walter drives the RUN heartbeat and FIND locator. The [front panel](BaudGuard-A8-fit.pdf) has two light pipes. Put S1–S4 RX and TX marks on the existing OLED and keep the same numbering as the rear serial jacks. Use a details page for ETH power, module response and link status. A live Ethernet link says nothing about LTE or cloud health. Run panel updates separately from SPI service. Bound I²C transactions so a missing sensor or stuck display cannot block console draining. Read the AVR’s per-port RX/TX counter deltas to show short bursts, including output sent after a TX request. No per-byte messages are needed.

The seven [power indicators](../hardware/README.md#power-indicators) on the carrier operate directly from their rails. They remain useful when both processors are blank.

During a Walter reboot or hang, the display may freeze and LEDs may retain their last state. Use a blinking Walter heartbeat and clear the panel early at startup. Show unknown until fresh samples arrive. Re-establish counter baselines after either processor restarts so buffered history does not look like live traffic. If the AVR is offline, keep network and temperature status visible and flag the four RS-232 consoles as unavailable. Use the [USB status](../firmware/README.md) on a detail page. Show “USB not detected” for an empty socket and flag it only when USB was expected. Distinguish a silent Pico, a shared power cycle, an empty hub and a Pico branch fault. Do not infer USB availability from AVR health.

## Hardware priorities

| Priority | Feature | Reason |
| --- | --- | --- |
| First carrier | Input-voltage monitor and brownout/reset counters | Separate an undersized supply or damaged USB cable from a modem fault. Use a divided ADC input and a suitable reference. A supervisor latch can capture dips missed by sampling. |
| First carrier | Bright locator LED, labeled FIND at the front | Let an operator identify the unit for remote hands. Auto-clear after a short timeout. |
| First carrier | Recessed service button, independent watchdog and accessible SWD/UPDI and USB rail test points | Recover locally without dismantling the rack. Verify [automatic power restoration](watchdog.md) with the ESP32 completely unpowered. |
| Reserve pads | External temperature probe or dry-contact input | Monitor rack exhaust, door opening or a UPS alarm without installing another network device. Protect wiring leaving the enclosure. |
| Later | Dual protected DC inputs with source indication | Keep management alive through loss of one UPS feed. Test reverse-current blocking. |
| Later | Isolated dry-contact outputs for approved low-voltage controls | Require separate authorization, bounded pulses and safe defaults on reset. Keep mains switching outside the enclosure. |
