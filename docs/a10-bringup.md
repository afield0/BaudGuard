# BaudGuard A10 assembly and bench checklist

**Prototype status.** All physical tests below are pending. Record the board lot, converter suffix, supply, cable length, load, enclosure temperature and scope captures for each build. Qualify the [Murata and TI options](../hardware/README.md#shared-usb-power) separately.

## Before ordering a batch

- [ ] Print the [case study](BaudGuard-A10-fit.pdf) and both [placement views](../hardware/BaudGuard-placement.pdf) at actual size. Check the scale bars on the [copper plots](../hardware/BaudGuard-routing.pdf). Verify S4 and Ethernet screw access, rear plug boots, H2 cable clearance, SIM travel, the OLED window and the underside clearance at J16.
- [ ] Ask the fabricator for the finished plated diameter, tolerance and remaining annular ring for U15. A10 uses five nominal 1.10 mm holes at 1.70 mm pitch in 1.42 mm pads. This exceeds Murata’s recommended hole range. TI requires at least 1.016 mm finished. Have the shop reproduce the [footprint](../hardware/BaudGuard.pretty/DC_DC_SIP5_P1.70.kicad_mod) on a sample or coupon with the intended stackup. Try both lead styles. Inspect insertion, barrel fill, bridging, rocking and lid clearance. If either fails, restrict the build to a qualified module and revise its hole size before production.
- [ ] Confirm copper weight, plane order, solder mask registration and via tenting with the shop. Review both D1 pours and return paths around the SIM and RF opening. Check the heat and current ratings of the input connector, leads, protection and converters together.

## Assembly with power disconnected

- [ ] Use the [BOM](../hardware/BOM.csv) for the selected options. Fit underside C49 and C50 first for Ethernet. Inspect their joints before soldering the WIZ850io. Check C53, C54 and C55 polarity, pad 1 positive. Verify the 0.22 Ω pulse-rated R85 is in series with C55 to ground. C53 connects directly to USB_VIN.
- [ ] Leave U15, Walter, Pico and the hub disconnected for the initial input check. Verify F3 continuity, D1 polarity, absence of supply shorts and approximately 268 Ω between U15 pads 5 and 3. Both 536 Ω parts must be fitted. Verify square pad 1 goes to Q7, pad 2 to TP14, pad 3 to TP15 and pad 4 to TP9.
- [ ] For a serial-only build omit both USB groups. Skip the USB tests and confirm the [expected absence behavior](validation.md) with the four serial channels active.

## Input and startup

1. Start with a current-limited regulated 12 V source. Check TP11 and TP14 against TP15. TP14 remains live with P4 low. Verify the always-on rails using the [probe table](../hardware/README.md#electrical-review).
2. With U15 still absent, capture TP14 with a short ground spring on TP15. Test power-up, live insertion, removal and rapid reconnection with the intended adapter and shortest and longest supported leads. Save peak, ringing frequency and settling time. **Stop if the peak approaches or exceeds 14 V including measurement uncertainty.** D2 and the trial R85/C55 network do not guarantee that ceiling. Tune damping or add overvoltage protection, then repeat. Check R85 pulse energy and F3 inrush margin.
3. Disconnect power and verify discharge. Install one qualified U15 with pin 1 at the square end. Repeat the input captures with the converter present. Check pin 1 and TP9 during cold start, brownout and slow ramps. With P4 low or unconfigured on cold start, Q7 must hold pin 1 low and TP9, TP10 and TP12 must stay off. Check for a brief turn-on pulse. Repeat hot and cold.
4. Enable P4 with a controlled test setup. Verify Q8 pulls the Q7 gate low and U15 pin 1 floats up. Check 5 V at TP9 before attaching any USB device. Measure startup overshoot, ripple, load-step recovery and turn-off. Never drive pin 1 from a supply.

## Load and recovery

- [ ] Use dummy loads first. Step the hub branch up to 2.0 A and the Pico plus upstream VBUS branch up to 0.4 A. Keep combined steady load within 2.4 A. Compare TP9, TP10, TP12 and the hub plug. Verify F2, F3 and F1 behavior with the intended supply and controlled overloads. Confirm U16 reports the Pico branch fault at P5.
- [ ] Check C53 ripple current and effective ESR. Evaluate C54, the ceramics, switched C46, the cable and hub against each module’s capacitance and ESR limits. Capture turn-on and load steps with U16 switching and with the actual hub attached. Check for oscillation and repeated restarts.
- [ ] Verify J13 polarity before connecting the hub. Leave its wall adapter disconnected. Check for reverse current with powered consoles and with the hub DC lead removed. Confirm P3 resets only the Pico. Before switching P4 off, isolate the UART and disable SWD. Measure discharge of TP9, TP10 and TP12 and verify a full Pico and hub restart. Record the minimum reliable off time with margin.
- [ ] Repeat at maximum expected enclosure temperature with the lid closed, LTE transmitting, Ethernet active and all serial ports capturing. Record temperature rise at D1, F1–F3, U3, U15 and U16. Verify no unwanted resets, capture gaps or rail dropouts. Scope I²C edges at the OLED and both SPI clocks at the receivers. Confirm Ethernet reset, LTE signal and SIM service access. Finish the [system validation](validation.md) before field use.
