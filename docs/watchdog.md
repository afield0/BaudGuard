# Walter cold restart

**Proposed bench circuit, not a validated schematic.** A missed heartbeat removes power from Walter’s ESP32-S3 and GM02SP LTE modem together. Hardware restores power without firmware assistance. The AVR continues serving the serial ports and buffering data. It has no management or watchdog duties beyond its own internal watchdog.

## Two exposed-lead parts

| Ref | Prototype part | Purpose |
| --- | --- | --- |
| U1 | Analog Devices [MAX6746KA29+T](https://www.analog.com/media/en/technical-documentation/data-sheets/MAX6746-MAX6753.pdf), SOT-23-8 | Always-on supervisor, nominal 2.925 V threshold on 3.3 V, falling-edge watchdog input, push-pull active-low reset and independently adjustable timers. |
| U2 | TI [TPS22918DBVT](https://www.ti.com/lit/ds/symlink/tps22918.pdf), SOT-23-6 | Active-high 2 A load switch for the 5 V branch. Accepts 3.3 V logic. Adjustable rise time and quick output discharge. |

### Sourcing decision

Keep U1 as a provisional exception for the prototype. ADI’s [reliability report](https://www.analog.com/media/en/technical-documentation/reliability-data/max6746.pdf) dates the MAX6746 family to July 2002. Its [product page](https://www.analog.com/en/products/max6746.html) listed MAX6746KA29+T in production at the December 2026 design review. This history does not guarantee future supply. Before layout, check the exact suffix at two authorized distributors, including price breaks and replenishment lead times.

If supply becomes a problem, evaluate a [TI TPS3435](https://www.ti.com/lit/ds/symlink/tps3435.pdf) in the leaded DDF package. This requires a circuit revision. Select the ordering code and validate timeout, output polarity, pulse duration, startup behavior and automatic recovery before substitution. The wiring and timing below apply only to U1 as listed.

U1 and U2 have visible leads and no underside pad to solder. U1 is the finer pitch part. Use the manufacturers’ land patterns with accessible toe pads and room for a probe. Keep the timing nodes short and clean. Add test pads on WDI, RESET_N, switched 5 V, Walter VIN and always-on 3.3 V.

```text
Protected 5 V input
  +-- always-on 3.3 V regulator ----+-- AVR, SRAM and RS-232 drivers
  |                                +-- U1 MAX6746
  |                                    WDI <----- Walter health GPIO
  |                                    RESET_N
  |                                       |
  |                                       v ON
  +---------------------------------- U2 TPS22918
                                          | VOUT
                                          v
                                   reverse blocking
                                          |
                                      Walter VIN
```

Use a common ground. The front panel and sensors belong to Walter’s switched domain. Keep the serial path powered from the independent branch. Never derive U1 power or the AVR supply from Walter.

### Prototype wiring and nominal timing

- U1 VCC to always-on 3.3 V, bypass locally with 100 nF. Check the input ramp against the MAX6746 datasheet’s fast-transient filtering guidance. Hold MR high with a pull-up to that rail. An optional normally open button pulls MR low for a physical cycle. Holding it down keeps Walter off.
- Drive WDI from a dedicated non-strapping ESP32 GPIO. Add a 100 kΩ pull-down so WDI stays defined while Walter is off. Give a falling edge every two seconds when healthy. Avoid autonomous PWM, timer ISR feeding and boot-log pins. Stuck high and stuck low must both time out.
- Tie WDS high for ×128. Fit 47 nF from SWT to ground. The nominal timeout is 4.94 × 10⁶ × 47 nF × 128 = **29.72 s**. A normally open bench jumper from SWT to ground disables watchdog timing during debugging. Ship it open. Brownout and manual reset remain active.
- Fit 1 µF from SRT to ground. The nominal reset pulse is 4.94 × 10⁶ × 1 µF = **4.94 s**. This delay also applies at initial power-up and after the monitored supply recovers. The watchdog starts counting again when reset releases. No GPIO pulse is required to reapply power.
- Use low-leakage ceramics per U1’s datasheet (under 10 nA). Check effective capacitance, bias, temperature, leakage, timing spread and repeatability at these values before freezing the BOM. Do not assume the example times are guaranteed minimums.
- Connect U1 RESET_N directly to U2 ON with a weak pull-down to hold ON low during rail startup. No inverter or pull-up to 5 V. A high output runs Walter and a low output disconnects it. Leave Walter’s own EN independent.
- Start U2 CT at 1 nF to ground and tune for the actual capacitance and supply. Provide local bypassing and follow both vendors’ input capacitor guidance. Verify turn-on current, droop and LTE peaks against the switch, regulator and adapter ratings. Provide upstream fault protection.

### Make sure power actually disappears

Follow [Walter §5.1](https://quickspot.io/datasheet/walter_datasheet.pdf#page=8) for power routing. Walter USB-C VBUS can independently power both chips. Use the recommended reverse blocking between U2 and Walter VIN, for example a low-drop Schottky rated for at least 2 A. A normal powered USB cable defeats a full cold restart even with that diode. Disconnect it in service or explicitly isolate VBUS and verify the USB design. Do not bridge the switched path with a debug supply.

Connect U2 QOD to its own VOUT per TI guidance. The downstream diode blocks that discharge path from Walter VIN. Reserve a separate bleed resistor on the Walter side, sized from measured capacitance, permissible dissipation and the required modem off-time. Scope the module rails before claiming a cold boot. The reset pulse includes discharge time.

Isolate signals crossing power domains. Review SPI, chip select, IRQ, UPDI, reset, USB, LEDs, sensors and pull-ups. Use buffers or bus switches rated for partial power-down where needed, with safe defaults during startup. Account for the bidirectional UPDI line. Ensure the AVR sees chip select inactive when Walter is off and the console TX lines stay idle. Verify no phantom power through GPIO protection diodes.

## Recovery policy

1. Keep the internal ESP32 and AVR watchdogs enabled. Start the ESP32 health task early, before LTE registration, cloud login or AVR discovery. Feed only when local tasks make forward progress within bounded deadlines. A disconnected cloud, no SIM, loss of signal or an absent AVR must not by itself cause power cycling.
2. If the modem stops responding locally, retry AT communication, try modem reset, then reinitialize. Initial test targets are 15, 30 and 60 seconds after failure. After 120 seconds of persistent local failure, request a cold restart. Clear the escalation if local communication recovers.
3. Accept an explicit cold restart only from an authorized operator. Record the reason and request ID, acknowledge before disconnecting and reject duplicate requests after restart. Defer intentional restarts during critical flash operations.
4. Stop emitting WDI edges for an intentional cycle. Keep servicing the ESP32 internal watchdog while waiting. Avoid a warm software restart that resumes the heartbeat before U1 expires. A real software hang can also trigger U1 if internal recovery fails.
5. After power returns, resume SPI collection before network attachment. Report sequence gaps, boot status and the last recorded reason on reconnect. A power-on reset alone cannot distinguish a watchdog trip from site power loss. Add a separate event latch if that distinction matters.
6. Rate-limit software-requested modem cycles across reboots with a persistent attempt budget. Start with three consecutive attempts, then stay in degraded mode with backoff and continue feeding while locally healthy. Clear the budget after sustained modem health. A hard hang before the first pulse can still repeat indefinitely. This circuit has no hardware retry limit.

During updates, continue heartbeat checks against bounded progress milestones. Validate erase, reboot and rollback times against the shortest measured timeout. Do not disable the watchdog indefinitely. A hardware timeout can interrupt an update, so retain the [recovery journal and fallback images](recovery.md#update-sequence).

## Bring-up gates

- First use a dummy load. Measure initial delay, timeout and off-time with WDI pulsing, disconnected, stuck high and stuck low. Verify autonomous restart, debug jumper, manual reset and repeated cycles. Test regulator dips and slow ramps separately.
- With Walter installed, capture input current, ON, VIN and module rail decay and rise. Test with and without USB and with all AVR signals connected. Verify a real modem cold boot, no AVR brownout and no console break or spurious TX.
- Replay representative boot output across a Walter restart with background traffic on the other ports. Count actual bytes arriving between the last SPI drain and the first successful drain, including the watchdog wait during a freeze. Drain until cutoff on planned restarts. Use the [capture tests](validation.md) to evaluate the buffer.
- Exercise loss of cellular coverage, cloud outage, hung modem, dead health task, repeated boot failure, remote request replay and interrupted OTA. Verify the different recovery paths and document actual timing before field use.
