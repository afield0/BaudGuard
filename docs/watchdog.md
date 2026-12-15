# Walter cold restart

**[A14 power sheet](images/sheet-2.png) · awaiting bench validation.** A missed heartbeat removes power from Walter’s ESP32-S3 and GM02SP LTE modem together. Hardware restores power without firmware assistance. The AVR continues serving the serial ports and buffering data. It has no management or watchdog duties beyond its own internal watchdog.

## Two exposed-lead parts

| Ref | Prototype part | Purpose |
| --- | --- | --- |
| U1 | TI [TPS3435AFACADDFRQ1](https://www.ti.com/lit/ds/symlink/tps3435-q1.pdf), thin SOT-23-8 (DDF) | Always-on watchdog, pinout A, falling-edge input and timed active-low open-drain output. |
| U2 | TI [TPS22918DBVT](https://www.ti.com/lit/ds/symlink/tps22918.pdf), SOT-23-6 | Active-high 2 A load switch for the 5 V branch. Accepts 3.3 V logic. Adjustable rise time and quick output discharge. |

### Sourcing decision

Use the exact TI ordering code above. A latched output could leave Walter without power indefinitely. This design replaces the MAX6746 circuit and changes the pinout, strapping, timing capacitors and output bias. U1 does not monitor the rail for brownouts. Validate brownout behavior separately.

The December 2026 [DigiKey listing](https://www.digikey.com/en/products/detail/texas-instruments/TPS3435AFACADDFRQ1/21298453) showed $2.82 for one and about $1.73 each at 100. Recheck price and availability before ordering. The two-chip solution keeps recovery independent of the AVR without firmware for the watchdog.

U1 and U2 have visible leads and no underside pad to solder. U1 is the finer pitch part. Use the manufacturers’ land patterns with accessible toe pads and room for a probe. Keep the timing nodes short and clean. Use the [A14 test pad map](../hardware/README.md#power-and-restart) to probe both sides of D3 and the two regulator outputs.

```text
9 V jack through F1, then Q10 and Q11 driven by U3
  +-- U21 USB buck, 5.11 V nominal (optional)
  |    +-- U16 (P4) ---- Pico 2 VBUS + upstream cable, P5 fault
  |    +-- U15 (P4) ---- J13 to hub DC jack, P7 fault
  +-- U20 system buck, 5 V
       +-- U4 always-on 3.3 V -----+-- AVR, SRAM, RS-232 drivers and U12
       |                           +-- U1 TPS3435-Q1
       |                               WDI <----- Walter health GPIO
       |                               WDO ---- 10 kΩ to always-on 3.3 V
       |                                  |
       |                                  v ON
       +------------------------------- U2 TPS22918
                                          | VOUT
                                          +-- SW_5V to LCD, backlight and U22 VCCP
                                          v
                                   reverse blocking
                                          |
                                          +-- U17 (P1) ---- ETH_3V3
                                          +-- Walter VIN and U5 including U22 VCCI
```

Use a common ground. The front panel and sensors belong to Walter’s switched domain. Keep the serial path powered from the independent branch. Never derive U1 power or the AVR supply from Walter.

### Prototype wiring and nominal timing

Use the [TI automotive datasheet](https://www.ti.com/lit/ds/symlink/tps3435-q1.pdf), device comparison table, pinout A and sections 7.3 and 8.1. Values below are bench targets.

| U1 pin | Connection and purpose |
| --- | --- |
| 1 MR | Pull high to always-on 3.3 V. A normally open service button to ground asserts WDO for a manual cycle. |
| 2 CWD | Fit 680 nF and 68 nF in parallel to ground for 748 nF nominal. |
| 3 CRST | 1 µF to ground sets the duration of the output pulse. |
| 4 GND | Common ground. |
| 5 SET0 | Strap high to always-on 3.3 V for the ×8 timeout multiplier. |
| 6 WDI | Dedicated non-strapping Walter GPIO with a 100 kΩ pull-down. Pulse high then low every two seconds while healthy. Avoid autonomous PWM, timer ISR feeding and boot-log pins. |
| 7 WDO | Pull up with 10 kΩ to always-on 3.3 V and connect to U2 ON. Low cuts power. Release restores power without firmware. Keep Walter’s own EN independent. |
| 8 VDD | Always-on 3.3 V with local 100 nF bypass. |

- **Boot** — After power-up and after a watchdog cycle, provide the first valid falling edge within the nominal 10 s startup window. An early edge starts normal monitoring. Missing that deadline triggers another off pulse. Do not add the normal timeout to the startup window. Test bootloader and rollback paths against the shortest actual window.
- **Running** — With 748 nF on CWD, the nominal timeout is 4.95 × 10⁶ × 748 nF × 8 = **29.62 s**. A static high or low fails the heartbeat test.
- **Off** — The nominal WDO assertion is 4.95 × 10⁶ × 1 µF = **4.95 s**. The switch restores power when WDO releases. Check capacitor tolerance and bias against TI’s recommended ranges and measure timer spread. Keep effective CWD within 1.5–1000 nF. Excessive capacitance can disable monitoring.
- **Debug** — Pinout A has no WD-EN pin. Provide a normally open service jumper from CWD to ground. Change it only with the entire carrier unpowered. U1 samples the capacitor on its own power-up, so cycling Walter alone cannot re-enable supervision. Remove the jumper and power-cycle the carrier before deployment.
- Start U2 CT at 1 nF to ground and tune for the actual capacitance and supply. Provide local bypassing and follow both vendors’ input capacitor guidance. Verify turn-on current, droop and LTE peaks against the switch, regulator and adapter ratings. Provide upstream fault protection.

### Make sure power actually disappears

Follow [Walter §5.1](https://quickspot.io/datasheet/walter_datasheet.pdf#page=8) for power routing. Walter USB-C VBUS can independently power both chips. Use the recommended reverse blocking between U2 and Walter VIN, for example a low-drop Schottky rated for at least 2 A. A normal powered USB cable defeats a full cold restart even with that diode. Disconnect it in service or explicitly isolate VBUS and verify the USB design. Do not bridge the switched path with a debug supply.

Connect U2 QOD to its own VOUT per TI guidance. The downstream diode blocks that discharge path from Walter VIN. Reserve a separate bleed resistor on the Walter side, sized from measured capacitance, permissible dissipation and the required modem off-time. Scope the module rails before claiming a cold boot. The reset pulse includes discharge time.

Isolate signals crossing power domains. Review SPI, chip select, IRQ, UPDI, reset, USB, LEDs, sensors and pull-ups. Use buffers or bus switches rated for partial power-down where needed, with safe defaults during startup. Account for the bidirectional UPDI line. Ensure the AVR sees chip select inactive when Walter is off and the console TX lines stay idle. Verify no phantom power through GPIO protection diodes.

## Recovery policy

1. Keep the internal ESP32 and AVR watchdogs enabled. Start the ESP32 health task early, before LTE registration, cloud login, AVR discovery or USB detection. Feed only when local tasks make forward progress within bounded deadlines. A disconnected cloud, no SIM, loss of signal, an absent AVR or a [missing or unresponsive USB controller](../firmware/README.md) must not by itself cause power cycling.
2. If the modem stops responding locally, retry AT communication, try modem reset, then reinitialize. Initial test targets are 15, 30 and 60 seconds after failure. After 120 seconds of persistent local failure, request a cold restart. Clear the escalation if local communication recovers.
3. Accept an explicit cold restart only from an authorized operator. Record the reason and request ID, acknowledge before disconnecting and reject duplicate requests after restart. Defer intentional restarts during critical flash operations.
4. Stop emitting WDI edges for an intentional cycle. Keep servicing the ESP32 internal watchdog while waiting. Avoid a warm software restart that resumes the heartbeat before U1 expires. A real software hang can also trigger U1 if internal recovery fails.
5. After power returns, resume SPI collection before network attachment. Report sequence gaps, boot status and the last recorded reason on reconnect. A power-on reset alone cannot distinguish a watchdog trip from site power loss. Add a separate event latch if that distinction matters.
6. Rate-limit software-requested modem cycles across reboots with a persistent attempt budget. Start with three consecutive attempts, then stay in degraded mode with backoff and continue feeding while locally healthy. Clear the budget after sustained modem health. A hard hang before the first pulse can still repeat indefinitely. This circuit has no hardware retry limit.

During updates, continue heartbeat checks against bounded progress milestones. Validate erase, reboot and rollback times against the shortest measured timeout. Do not disable the watchdog indefinitely. A hardware timeout can interrupt an update, so retain the [recovery journal and fallback images](recovery.md#update-sequence).

## Bring-up gates

Test the [Ethernet option](../hardware/README.md#management-ethernet) with P1 both low and high at watchdog timeout. Check that TP13 collapses with TP4. The always-on expander can retain P1 through a restart. Check power-up with P1 still high, reapply module reset and enforce the commissioned policy before any Ethernet access.

On USB-equipped assemblies verify that [U12 and the USB controller](../hardware/README.md#control-expander) retain power across SW1. Check that U12 retains P4, UART_N defaults high and no signal or hub VBUS feeds the Walter rails. Then cycle P4 alone and verify TP10 and TP12 discharge together while TP9, TP4, TP5, WDI and the four serial ports stay live.

Use the [A14 power indicators](../hardware/README.md#power-indicators) for a quick visual check and measure the actual timing on the test pads. D21 samples the switch side of D3. D22 and D23 follow the downstream rails.

- First use a dummy load. Measure startup with and without the first heartbeat, running timeout and off-time with WDI pulsing, disconnected, stuck high and stuck low. Verify autonomous restart, debug jumper, manual reset and repeated cycles. Test regulator dips and slow ramps separately.
- With Walter installed, capture input current, ON, VIN and module rail decay and rise. Test with and without USB and with all AVR signals connected. Verify a real modem cold boot, no AVR brownout and no console break or spurious TX.
- Replay representative boot output across a Walter restart with background traffic on the other ports. Count actual bytes arriving between the last SPI drain and the first successful drain, including the watchdog wait during a freeze. Drain until cutoff on planned restarts. Use the [capture tests](validation.md) to evaluate the buffer.
- Exercise loss of cellular coverage, cloud outage, hung modem, dead health task, repeated boot failure, remote request replay and interrupted OTA. Verify the different recovery paths and document actual timing before field use.
