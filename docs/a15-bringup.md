# BaudGuard A15 assembly and bench checklist

**All physical tests are pending. Use 9 V, 3.33 A regulated, center positive.** Label J1 and the plug. Never apply this adapter to the 5 V A11. Keep the old 12 V adapter away. Record board lot, adapter, cable lengths, loads, ambient temperature and scope captures.

## Before ordering

- [ ] Print the [fit study](BaudGuard-A15-fit.pdf) and [placement views](../hardware/BaudGuard-placement.pdf) at actual size. Verify the scale bars on the [copper plots](../hardware/BaudGuard-routing.pdf). Check screw access, H2 cable routing, J13 polarity, Pico plug, SIM travel, LCD window and both sides of J16.
- [ ] For carrier A15, dry-fit Walter with both sockets. Test the [extended SIM window](sim-access.md) through a mock case floor. Slide the card both ways without touching solder joints or lifting Walter. Check the opening against the actual holder before modifying the case.
- [ ] Print the [rear test section and shim](../hardware/panel/README.md). Check the nut recess, 4 mm jacket retention and USB-A molding. Fit both plugs, test socket retention and verify the adapter reaches the Pico with the lid closed. Confirm that the 5 V lead reaches the hub before shortening it.
- [ ] Review the [input and switch paths](../hardware/README.md#electrical-review) against the actual part drawings and first-pin marks. Confirm copper weight, layer order, mask registration and via tenting. Check current capacity at the jack, fuse, MOSFET pins, switch necks and ground returns.
- [ ] Confirm F1 is a 1206 0466005.NR, U3 is the standard LM74502 and R71/R72 are 86.6 kΩ and 10 kΩ at 0.1%. Check U20 is the N version. Verify the pin 1 marks on both modules against the manufacturer drawings.
- [ ] For USB, check U21 C72 lead fit on a coupon. Verify 1.70 mm pitch and 0.94 mm finished holes within Murata’s tolerance, pad annular rings, body clearance to C53 and the OTG lead, and height with the lid closed. Check the standard module with pin 1 open and both 523 Ω resistors fitted. Confirm the parallel 261.5 Ω value before installing U21.
- [ ] On serial-only builds omit both USB groups from the [parts list](../hardware/BOM.csv), including U21, U15, U16 and C53. Keep R48 and R50. Skip USB load tests and verify the [serial-only behavior](validation.md).
- [ ] Leave [Y1 and C22/C23](../hardware/README.md#crystal-routing) off during initial tests. If using the crystal, verify its load and startup margin with the chosen parts.
- [ ] Dry fit the [display](hardware.md#removable-front) and socket on a 1.6 mm mockup. Check the tail thickness, bend, contact side and latch access. With power removed, check that LCD contacts 1–16 reach the same J9 pad numbers. Verify GND on J9.1, SW_5V on J9.2 and backlight polarity on J9.15/16. Confirm both J9 hold-downs are grounded.

## Qualify the protected input and each buck

1. Leave Walter, Pico, hub and Ethernet off the board. Test the input section with a current-limited bench source and a dummy load before connecting downstream ICs. Verify center-positive polarity, continuity from F1 to TP11 and the common-source orientation of Q10/Q11. Use a short probe return.
2. With converters absent, scope TP11 and VIN_PROT at C2 or C59 through startup, hot plug, removal and rapid reconnect. Verify source current limiting and F1 pulse tolerance, gate drive relative to the tied sources, ramp, thermal behavior and MOSFET safe operating area. Check the [OV trip and recovery thresholds](../hardware/README.md#power-and-restart) on the isolated protection section. Stop if VIN_PROT reaches 14 V including uncertainty or the input chatters.
3. Power down before each assembly step. Fit U20 first, then U21 on USB builds. Use dummy loads at 8, 9 and 10 V measured at J1. Check at least 7.6 V at each converter input under steady load at the low end. Capture startup, ripple, load release and cross-load steps. Verify TP8 (underside) near 5 V and TP9 near 5.11 V with P4 low. Check U20 at 1.50 A and U21 at 1.40 A and repeat with both loaded.
4. **Stop if any load could exceed its specified range.** In particular check the 5.5 V absolute ceiling for Walter including transients and measurement uncertainty. Test the intended adapter and leads, including open load. Verify U21 stability with C53 and the switched capacitance over temperature.
5. Fit the remaining parts with power removed. Verify the [probe voltages](../hardware/README.md#power-and-restart). With USB fitted, TP9 stays live and TP10 and TP12 stay off until P4 is asserted. Confirm P5 and P7 read high on a serial-only board. Check TP3 and TP8 from the underside before closing the enclosure.

## Check the front panel

- [ ] Before connecting the LCD, scope J9.2 against J9.1. Verify 4.8–5.2 V in operation, including LTE bursts. Confirm U22 at 0x21, U12 at 0x20 and U11 at 0x48. Check the 3.3 V bus, 5 V ports and both ramps. Verify E stays low on reset and Q12 defaults off.
- [ ] Remove power to fit the flex. Follow the [initialization sequence](../hardware/README.md#panel-and-mechanical-fit). Check both rows with a known pattern. Adjust RV1 for readability at the intended viewing angle. Measure the voltage across R92 with continuous backlight and divide by 68 Ω. Expect roughly 15 mA. Keep it below 30 mA at all corners. Exercise dimming and a watchdog restart.
- [ ] Verify that unplugging the LCD with power removed does not prevent boot. Inject a missing U22 separately and confirm bounded I²C recovery.

## Prove both current limits and Walter reporting

- [ ] Use separate electronic loads on J13 and the Pico VBUS socket with modules absent. Raise P4 and record both output ramps, inrush and TP9 droop. Step to 0.85 A at J13 and 0.40 A at the Pico feed. Check the upstream VBUS and all powered downstream USB ports under load against the [voltage budget](../hardware/README.md#shared-usb-power). Verify at least 4.75 V at the source ports. Check unloaded peaks against the hub, Pico and target limits before connecting them. Watch for startup faults with C54 and C46 charging together.
- [ ] Increase the J13 demand under controlled conditions. Record actual limiting current against the 0.908–1.081 A range. Capture TP14 low, U12 P7 low and P5 high. Verify Walter reports `hub_fault`, isolates UART and SWD, clears P4 and keeps both branches off after the fault pin releases. Limit overload duration and monitor temperature.
- [ ] Repeat on the Pico side for P5 and `vbus_fault`. Assert both during one read and check `hub_vbus_fault`. Test failed reads, LTE outage and Walter restart. Verify that the application preserves the fault until explicit clearance and that the AVR continues capture. Repeat while the updater owns U12. Record the shortest detectable fault pulse.
- [ ] Remove the load fault before service clearance. Verify the off interval and a fresh handshake. Compare TP10 and TP12 with P0 and P4 during discharge. Increase the dwell if either rail remains energized. Never infer hub discharge from P0 alone.

## Test the complete unit

- [ ] Verify J13 pin 1 is positive at the hub plug. Leave the Waveshare wall supply unplugged. Measure current on the DC lead and on upstream VBUS with the final four consoles. Test with the DC lead missing. Check reverse current with independently powered equipment connected. P3 should reset only the Pico. P4 must allow a cold restart of both loads.
- [ ] Repeat with the lid closed, LTE transmitting, Ethernet active and all serial ports capturing. Measure TP4, TP5, TP8, TP10 and hub plug minima. Record rise above ambient at J1, F1, Q10/Q11, U20, U21, U2, D3, U15 and U16. Check SPI and I²C timing, watchdog recovery, hub enumeration and capture gaps. Complete [system validation](validation.md) before field use.
