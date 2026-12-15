# BaudGuard A11 assembly and bench checklist

**All physical tests are pending. Use a regulated 5 V, 4 A source.** The former 12 V plug fits J1. Label the jack and adapter before bringing either to the bench. Record the board lot, supply, cable lengths, loads, ambient temperature and scope captures.

## Before ordering

- [ ] Print the [fit study](BaudGuard-A11-fit.pdf) and [placement views](../hardware/BaudGuard-placement.pdf) at actual size. Verify the scale bars on the [copper plots](../hardware/BaudGuard-routing.pdf). Check screw access, H2 cable routing, J13 polarity, Pico plug, SIM travel, OLED window and both sides of J16.
- [ ] Review the [input and switch paths](../hardware/README.md#electrical-review) against the actual part drawings and first-pin marks. Confirm copper weight, layer order, mask registration and via tenting. Check current capacity at the jack, fuse, MOSFET pins, switch necks and ground returns.
- [ ] Confirm the 5 A fuse, 0.1% OV divider, standard LM74502 and two active-high TPS2553 switches. On a serial-only build omit both USB groups from the [parts list](../hardware/BOM.csv). Retain C53, R48 and R50.

## Qualify the 5 V input first

1. Leave Walter, Pico, hub and Ethernet off the board. Test the input section with a current-limited bench source and a dummy load before connecting downstream ICs. Verify center-positive polarity, continuity from F1 to TP11 and the common-source orientation of Q10/Q11. Use a short probe return.
2. Scope TP11 and TP8 at startup, removal, live insertion and rapid reconnect with the intended adapter and both cable length extremes. Check gate voltage relative to the joined sources and ramp time. Measure the OV rising and falling thresholds on the isolated input section. Check for restart chatter. Keep the 12 V supply away from the board.
3. **Stop if a 5 V load could see 5.5 V or more including measurement uncertainty.** D2 and the OV divider cannot guarantee this ceiling. Revise protection or supply selection if there is insufficient margin. Validate the source’s short-circuit protection and F1 pulse tolerance independently.
4. Fit the remaining carrier parts with power removed. Confirm the [probe voltages](../hardware/README.md#power-and-restart). At a cold start P4 must stay low until requested. TP8 and TP9 are live, TP10 and TP12 should be off. Verify the two pulled-up fault inputs read high even with U15 omitted.

## Prove both current limits and Walter reporting

- [ ] Use separate electronic loads on J13 and the Pico VBUS socket with modules absent. Raise P4 and record both output ramps, inrush and TP9 droop. Step to 0.85 A at J13 and 0.40 A at the Pico feed. Check cable-end voltages. Watch for startup faults with C54 and C46 charging together.
- [ ] Increase the J13 demand under controlled conditions. Record actual limiting current against the 0.908–1.081 A range. Capture TP14 low, U12 P7 low and P5 high. Verify Walter reports `hub_fault`, isolates UART and SWD, clears P4 and keeps both branches off after the fault pin releases. Limit overload duration and monitor temperature.
- [ ] Repeat on the Pico side for P5 and `vbus_fault`. Assert both during one read and check `hub_vbus_fault`. Test failed reads, LTE outage and Walter restart. Verify that the application preserves the fault until explicit clearance and that the AVR continues capture. Repeat while the updater owns U12. Record the shortest detectable fault pulse.
- [ ] Remove the load fault before service clearance. Verify the off interval and a fresh handshake. Compare TP10 and TP12 with P0 and P4 during discharge. Increase the dwell if either rail remains energized. Never infer hub discharge from P0 alone.

## Test the complete unit

- [ ] Verify J13 pin 1 is positive at the hub plug. Leave the Waveshare wall supply unplugged. Measure current on the DC lead and on upstream VBUS with the final four consoles. Test with the DC lead missing. Check reverse current with independently powered equipment connected. P3 should reset only the Pico. P4 must allow a cold restart of both loads.
- [ ] Repeat with the lid closed, LTE transmitting, Ethernet active and all serial ports capturing. Measure TP4, TP5, TP8, TP10 and hub plug minima. Record rise above ambient at J1, F1, Q10/Q11, U2, D3, U15 and U16. Check SPI and I²C timing, watchdog recovery, hub enumeration and capture gaps. Complete [system validation](validation.md) before field use.
