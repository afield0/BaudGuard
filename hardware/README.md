# BaudGuard carrier · Rev A15

[US Letter PDF · 8½ × 11](BaudGuard-Letter.pdf) · [Full-size PDF · 11 × 17](BaudGuard.pdf) · [KiCad project](BaudGuard.kicad_pro) · [Priced parts list](BOM.csv)

The A15 electrical design uses four identically wired RS-232 jacks and independently optional Ethernet and USB hardware. The [USB monitor and display state machine](../firmware/README.md) have host tests. The [board](BaudGuard.kicad_pcb) uses four layers with a top-side LCD connector. The applications and bench validation are still in progress. All eleven editable sheets use US ANSI B (11 × 17 inches). The US Letter print copy scales each drawing uniformly to about 65% on 8½ × 11 inch paper. Both PDFs use landscape orientation. Print at actual size. Follow wires within each sheet and use the sheet pins on page 1 to trace signals between sheets. Supply and ground symbols connect across the hierarchy. Keep the project, symbol library, library table and child sheets together. The symbols use the project-local BG library and the footprints use the KiCad 9 libraries plus [BaudGuard.pretty](BaudGuard.pretty) and [fp-lib-table](fp-lib-table). The local RJ45 and barrel-jack variants trim KiCad silkscreen at the rear edge while preserving the original lands. The other local footprints define Hammond mounting holes, the WIZ850io rows and the Murata C72 converter.

## PCB review

**A15** retains the extended [SIM window](../docs/sim-access.md) between J2 and J3. The extension is 10 mm wide and 6 mm deep with R2 transitions. It stays inside the existing Walter copper keepout. The profile is unchanged from A14.1. The crystal, LCD and surrounding routing have changed.

[Editable board](BaudGuard.kicad_pcb) · [Placement print](BaudGuard-placement.pdf) · [Copper layers at 1:1](BaudGuard-routing.pdf) · [Carrier render](../docs/images/pcb-a15-carrier.png)

| Component side | Underside |
| --- | --- |
| [![Component outlines, module seats and pin markings](../docs/images/pcb-a15-top.png)](../docs/images/pcb-a15-top.png) | [![Back traces and test point legend](../docs/images/pcb-a15-bottom.png)](../docs/images/pcb-a15-bottom.png) |

The 1.6 mm carrier keeps the A12 rear panel and screw coordinates. The copper PDF shows all four layers looking down from the component side. Print at actual size and verify the 25.4 mm bar before checking fit.

| Layer | Use |
| --- | --- |
| F.Cu | Components, signal traces and the main DC and hub feeds |
| In1.Cu | GND plane |
| In2.Cu | V33_AO plane, always on |
| B.Cu | Signal crossovers, Pico supply feed and W_VIN to Walter |

The layout retains earlier [FreeRouting](https://github.com/freerouting/freerouting/releases/tag/v2.6.0) work outside the reworked power, control and display paths. C49 and C50 sit underneath J16. Keep component placement out of the module and cable lanes. The screw and antenna keepouts also exclude copper. The board has 428 through vias and 0.50 mm copper-to-edge clearance.

All signals except the two Y1 nets use **0.35 mm** traces. That covers 99.8% of signal length with no width changes along a signal. The two crystal nets stay at 0.20 mm. Between adjacent U18 pads, a 0.35 mm trace centered in the 0.67 mm gap leaves 0.16 mm on each side. Moving R13 by 0.10 mm toward the rear opened a 1.70 mm gap to R14 for V33_SW, LINK_N and AV_CS_N.

Keep the [custom rules](BaudGuard.kicad_dru) with the [project](BaudGuard.kicad_pro) and board. The net classes use 0.20 mm clearance. The rule permits **0.15 mm** between a 0.35 mm trace and another 0.35 mm trace, a pad or a via. Pad pairs, via pairs, wider tracks, the crystal traces and the two planes retain at least 0.20 mm. For four layers with 1 oz outer copper, [JLCPCB lists](https://jlcpcb.com/capabilities/pcb-capabilities) 0.09 mm minimum track spacing and 0.10 mm pad-to-track clearance. Hole clearances have separate limits.

[check.py](check.py) checks the width of every trace on both sides, reports the signal length distribution and counts same-layer signal width changes. It requires at least 0.50 mm on V5_AO, W_VIN, USB_5V, HUB_DC, PICO_5V and ETH_3V3. The [main power paths](#electrical-review) also have end-to-end width checks.

| AVR and crystal, front copper | LCD socket and flex approach, front copper |
| --- | --- |
| [![Y1 at PF0 and PF1](../docs/images/pcb-a15-crystal.png)](../docs/images/pcb-a15-crystal.png) | [![J9 above the front recess](../docs/images/pcb-a15-lcd.png)](../docs/images/pcb-a15-lcd.png) |

### Crystal routing

Y1 is an optional 32.768 kHz watch crystal. The AVR starts on its internal clock. Leave Y1, C22 and C23 unpopulated for initial bring-up. [Microchip AN2648, section 2](https://onlinedocs.microchip.com/oxy/GUID-E1A9010A-4FFF-4CCD-912A-926ED28D22D6-en-US-8/GUID-A20F2F16-2F48-46BA-94AA-3E17750DFE72.html) recommends minimizing trace length and shielding the oscillator from digital activity. A15 places Y1 next to PF0 and PF1. Ground copper and stitching vias surround the pair, In1.Cu provides the ground reference and B.Cu has trace keepouts under the crystal and load capacitors.

| Pad centers | A14.1 length | A15 length | Signal vias before → after |
| --- | ---: | ---: | ---: |
| U7.34 PF0 to Y1.1 | 22.43 mm | 4.78 mm | 1 → 0 |
| U7.35 PF1 to Y1.2 | 22.65 mm | 4.78 mm | 1 → 0 |

Lengths follow the routed centerlines, excluding via barrels and capacitor branches. Each 0.85 mm branch brings the total to 5.63 mm. The board check sets a local 6 mm budget per net including its branch. If fitting Y1, select the load using crystal specifications and measured stray capacitance. Check startup and frequency across supply and temperature with all interfaces active.

### Routing changes

J1, F1 and Q10/Q11 carry the full input current on F.Cu. VIN_PROT splits to U20 and U21. C2 and C59 bypass their inputs on the back. U20 feeds U2 and U4. U21 feeds C53 and U15 on the front, with the U16 branch on the back. The trim pair sits beneath U21. TP3 and TP8 are accessible from the underside. The P7 fault trace returns to U12 with TP14 for probing.

[check.py](check.py) verifies continuous wide paths on the input and hub branch, including the short 0.55 mm connections at U15. Confirm the temperature rise, supply drop at the plugs and return paths on the selected stackup. Check the long I²C lines and scope the Ethernet clock at U18 before increasing the SPI rate.

### Assembly views

The front carries component outlines, pin 1 and polarity marks. Use the placement PDF to identify parts where silk space is tight, especially R71 and R72. The back carries the TP1–TP15 key. Page two of the placement PDF shows the underside. The carrier render omits Walter, Pico 2 and WIZ850io. It uses the RJHSE538X family model for J5–J8 and approximate bodies for J1, J9, J13, RV1, F1, U1, U3, U6, U20, U21, C53 and C54. Use part drawings for panel cuts and height checks.

**Before ordering** follow the [assembly checklist](../docs/a15-bringup.md) and check the board against the actual case and modules, especially S4 screw access, the Pico plug, J13 cable bend, Walter underside clearance, SIM travel and the J9 flex fold. Review the input MOSFETs, high-current widths, return paths around the opening and decoupling loops. Confirm the stackup, via tenting and clearances with the fabricator. The long control and I²C routes and the SPI paths need timing checks. Bench-test the loaded rails, temperature rise, RF performance and recovery paths before field use.

## One-unit cost model

USD planning snapshot, 15 December 2026. The [CSV](BOM.csv) includes order codes or generic specifications, quantities, reference designators, footprints, price basis and links. Supplier amounts use single-unit pricing multiplied by fitted count, with no assumed reel discount. Catalogue listings can be cached, unavailable or from a marketplace seller. Recheck stock, minimums, delivery costs and packaging before ordering, especially U2, U6 and the port suppressors.

| Add in order | Increment | Running total |
| --- | ---: | ---: |
| Carrier with sockets, input protection and system buck | $75.20 | $75.20 |
| [Walter SoM](https://www.crowdsupply.com/dptechnics/walter/) | $77.00 | $152.20 |
| [LTE antenna](https://www.digikey.com/en/products/detail/taoglas-limited/fxub63-07-0150c/4965532) | $7.67 | $159.87 |
| Newhaven LCD with integral flex, completing serial-only electronics | $6.76 | **$166.63** |
| [USB buck and both switched branches](#shared-usb-power), including trim, passives and D24 | $14.22 | $180.85 |
| [Pico 2](https://www.raspberrypi.com/products/raspberry-pi-pico-2/) and three header strips | $5.90 | $186.75 |
| [USB-HUB-4U](https://www.waveshare.com/usb-hub-4u.htm) with supplied A-to-B cable | $16.99 | $203.74 |
| [Rear USB-A adapter, 5 V lead and gland](panel/README.md) | $7.44 | **$211.18** |
| Ethernet supply, buffers, reset and passives | $2.72 | $213.90 |
| [WIZ850io](https://www.digikey.com/en/products/detail/wiznet/WIZ850IO/8789619) | $24.52 | **$238.42** |
| Bare PCB allowance in a small batch | $10.00 | $248.42 |
| [1598BBBK](https://www.newark.com/hammond/1598bbbk/case-black-36x154x179mm/dp/24B7989), fasteners and panel materials | $22.89 | $271.31 |
| [MEAN WELL NGE30U09-P1J US wall adapter](https://www.meanwell.com/Upload/PDF/NGE30/NGE30-spec.pdf#page=2) | $15.20 | **$286.51** |
| Optional no-lip 1U shelf, restraints and bezel materials | $55.19 | **$341.70** |

These estimates exclude shipping, tax, assembly, test, SIM service and certification. Fit the carrier group including both fault pull-ups and the sockets on every build. For serial-only units omit both USB groups. For USB consoles fit the USB hardware group in full along with the Pico, hub and cables. Q10/Q11 use a planning allowance pending a small-quantity quote.

### Board size and prototype pricing

The front edge moved from Y = 167 to 160.5 mm. At Y = 155.82 the front screws have 4.68 mm to the board edge. Their 4.30 mm keepouts leave 0.38 mm. Further shortening would require a new support or different screw arrangement. Narrow tabs at the same screw locations would keep the same billing rectangle.

Using [OSH Park’s four-layer price](https://oshpark.com/) of $10 per square inch for three copies and the [bounding rectangle](https://docs.oshpark.com/submitting-orders/board-outline/), the 140.5 mm wide board goes from 36.37 to 34.95 in². That is **$363.68 to $349.53 per set**, about $4.72 less per board. The LCD recess and SIM window improve fit without further reducing that rectangle. Request a fresh price for the actual stackup and quantity. The $10 small-batch allowance in the table is independent of this three-board comparison.

## Electrical review

### Power and restart

Use the [MEAN WELL NGE30U09-P1J](https://www.meanwell.com/Upload/PDF/NGE30/NGE30-spec.pdf#page=2) or a qualified equivalent at J1. Specify **9 V DC, 3.33 A, center positive, 5.5 × 2.1 mm**. The ±5% adapter range is 8.55–9.45 V. The design calls for **8.0–10.0 V at J1 under load**, including supply tolerance and cable losses. A nominal 8 V or 10 V brick can fall outside that window. Mark the panel **9V ONLY** and keep it separate from the 5 V A11 and earlier 12 V equipment.

The [5 A jack](https://www.sameskydevices.com/product/resource/pj-102ah.pdf) feeds F1, a [1206 Littelfuse 0466005.NR](https://www.digikey.com/en/products/detail/littelfuse-inc/0466005-NR/521341). This 5 A fast fuse may never clear on a 3.33 A current-limited source. Use an adapter with short-circuit protection. D2 is a bidirectional 12 V standoff TVS on raw DC. Its clamp voltage can exceed U21’s 14 V operating limit. Verify hot-plug peaks on VIN_PROT before fitting the converters.

[U3 LM74502](https://www.ti.com/lit/ds/symlink/lm74502.pdf#page=6) drives [Q10 and Q11](https://www.aosmd.com/sites/default/files/res/datasheets/AOSP36326C.pdf) with their sources tied. R71 and R72 set the nominal rising threshold to 1.25 × (1 + 86.6 / 10) = **12.075 V**. The comparator limits, 0.1% resistors and a conservative ±110 nA leakage allowance give about 11.22–12.91 V rising and 10.24–11.84 V falling before resistor drift. This leaves recovery margin at 10 V. **12 V is outside the design range and may pass through the disconnect.**

C56 connects VCAP to VS, C57 bypasses VS and R85/C58 control gate slew. At 2.6 A, 10 V gate drive and 25 °C, the two 11 mΩ maximum MOSFETs together drop about 57 mV and dissipate 0.15 W. Check gate drive, temperature and safe operating area during startup and reconnect.

| Converter | Input and output | Loads |
| --- | --- | --- |
| U20 [Traco TSR 2-2450N](https://www.tracopower.com/int/model/tsr-2-2450n) | VIN_PROT ≥6.5 V → V5_AO, 5 V at up to 2 A | U4 supplies capture and the watchdog. U2 switches Walter, U5 and optional Ethernet through D3. |
| U21 [Murata OKR-T/3-W12-C](https://www.murata.com/products/productdata/8807038550046/okr-t3-w12.pdf) | VIN_PROT → USB_5V, nominal 5.11 V. Respect both 3 A and 15 W limits plus thermal derating. | U15 and U16 switch the hub and Pico together. The standard part runs with pin 1 open. |

U21 uses **two 523 Ω, 0.1% resistors in parallel**, R87 and R88, from TRIM to ground. Their 0.2615 kΩ equivalent sets 0.591 + 1.182 / 0.2615 = 5.111 V nominal. Murata’s minimum input at this setting is about 6.52 V using Vout / 0.85 + 0.5 V. Check the fitted pair before applying power. The on-board 3.3 V linear stages remain. A linear 9 V to 5 V system regulator would dissipate 6 W at the 1.5 A design load.

| Probe | Net | Expected behavior |
| --- | --- | --- |
| TP1 | WDI | Walter IO38 drives falling edges |
| TP2 | SW_ON | Open-drain watchdog output pulled up on the always-on side |
| TP3 | SW_5V | Underside. U2 output before D3. Feeds LCD, backlight and U22 ports |
| TP4 | W_VIN | Walter pin 28 after D3, with R4 bleed and C14/C15 close to the socket |
| TP5 | V33_AO | U4 supplies the AVR, SRAM, transceivers and watchdog throughout a Walter restart |
| TP6 | V33_SW | U5 powers the U22 bus side, sensor, U6 and U13 from W_VIN |
| TP7 | GND | Common return for both domains and every console |
| TP8 | V5_AO | Underside. System buck output at U20 pin 3 |
| TP9 | USB_5V | USB buck output near U21. Live with P4 low on USB builds |
| TP10 | PICO_5V | U16 output to Pico pin 40 and its onboard USB VBUS |
| TP11 | DC_FUSED | Raw adapter voltage after F1, before Q10 |
| TP12 | HUB_DC | J13 pin 1 after U15. Also measure at the hub plug under load |
| TP13 | ETH_3V3 | U17 output with the Ethernet option. Expect 3.3 V only when W_VIN is present and P1 is enabled |
| TP14 | HUB_FAULT_N | U15 open-drain fault, low when asserted. R50 pulls to V33_AO |
| TP15 | GND | Local ground for a short probe spring at TP14 |

**Allow 1.50 A on U20 and 1.40 A on U21.** The system budget includes 1.30 A for control, LTE and capture and 0.20 A for Ethernet. Reserve 0.40 A for the Pico and upstream VBUS plus 1.00 A for the hub lead. Keep normal demand below the switch limits. The combined output budget is 14.66 W.

At 8 V at J1, allocate up to 0.40 V for the common input path and branches. A 7.60 V converter input leaves roughly 1.08 V above the larger nominal minimum. Assuming 85% conversion efficiency gives 14.66 / (7.6 × 0.85) ≈ **2.27 A**. A stress estimate using 5.35 V on both outputs and coincident 1.081 A and 0.565 A limits plus 1.50 A on U20 gives **2.61 A**. These are sizing assumptions. Measure minimum voltage at both converter inputs and peak input current with both USB loads starting during LTE transmission. The common source can still sag.

**Unplug Walter service USB during normal use and restart testing.** [Walter §5.1](https://quickspot.io/datasheet/walter_datasheet.pdf#page=8) ties VIN directly to USB VBUS. D3 isolates the carrier upstream of Walter. USB power can still sustain Walter, U5 and the Ethernet regulator input. Start with a current-limited supply and dummy load. Verify the 5.5 V absolute maximum at TP4 during hot plug and release, measure the actual voltage minimum during LTE bursts and confirm the module fully discharges before restart. Check each [MCP1700](https://www.microchip.com/en-us/product/mcp1700) against measured load, temperature and dropout. See the [timing calculations and fault tests](../docs/watchdog.md).

### Power indicators

Five indicators on sheet 2 use individual resistors to ground. They work without firmware. D24 on a USB build adds a sixth indication at the hub connector.

| LED | Marking | Supply | Resistor | Approximate LED current |
| --- | --- | --- | --- | ---: |
| D19 green | 5V | V5_AO at TP8 | R40 4.7 kΩ | 0.64 mA |
| D20 green | 3V3 | V33_AO at TP5 | R41 1 kΩ | 1.30 mA |
| D21 amber | SW | SW_5V at TP3, before D3 | R42 4.7 kΩ | 0.64 mA |
| D22 amber | VIN | W_VIN at TP4, after D3 | R43 4.7 kΩ | 0.55 mA |
| D23 amber | AUX | V33_SW at TP6 | R44 1 kΩ | 1.30 mA |
| D24 amber | HUB | HUB_DC at TP12 | R66 4.7 kΩ | 0.64 mA |

Estimates assume a 2 V LED drop and 4.6 V past D3. Use high-efficiency, low-forward-voltage LEDs and verify brightness on the bench. These are presence indicators. They cannot certify voltage tolerance or prove a rail reached zero. Keep R4 as a dedicated bleed.

With DC present and service USB unplugged, D19–D23 should light during normal operation. D24 follows the hub supply. A watchdog cycle should leave both greens on, drop D21 first and extinguish D22 and D23 as the downstream supply decays. If D21 goes out but D22 or D23 stays lit, check for USB power or signal backfeed. Scope TP3, TP4 and TP6 with the LEDs fitted before signing off on the cold restart.

### Walter and the power boundary

Looking down at the [Walter module](https://quickspot.io/datasheet/walter_datasheet.pdf#page=10) with USB at the top, J2 runs from Walter 1 to 14 on the left. J3 runs from Walter 28 to 15 on the right. Both socket pad 1 marks face USB. The pitch is 2.54 mm, with 17.78 mm between rows. Reserve access from the antenna end for the [underside SIM and base hatch](../docs/sim-access.md). Check the real module before committing those footprints. Keep Walter IO0 and 3V3 OUT disconnected. Walter and the LCD are removable modules priced separately from their sockets.

| Function | Walter GPIO | Interface |
| --- | --- | --- |
| Clock, MOSI, MISO, select | 12, 11, 13, 10 | SPI through U6 group 1, enabled low on IO15 |
| Data ready | 7 | AVR PD0 high turns Q1 on and pulls IRQ_N low |
| Programmer TX, RX | 17, 18 | U6 group 2 for UPDI or U13 for SWCLK and bidirectional SWDIO. Use only one programmer at a time |
| Heartbeat and VIN ADC | 38, 1 | WDI and the 100 kΩ / 82 kΩ divided module rail |
| SDA, SCL | 8, 9 | U22 and TMP75B on V33_SW. Q2/Q3 link to U12 |
| Walter TX, RX to USB host | 43, 44 | J2.3 and J2.2 via U13. Framed Pico data only |
| UART_N | 4 | J3.14 low allows UART when Pico power is present. P2 additionally gates SWD |
| BL_PWM | 5 | J3.13 through R93 to Q12. Active high |
| Spare | 2, 6 | Leave J2.13 and J3.12 open |
| Ethernet SCK, MOSI, MISO, CS_N | 39, 40, 41, 42 | J2.9–12, dedicated SPI via U18. Keep external pin JTAG disabled |

Both U6 buffer groups default disabled. Initialize SPI mode and deassert select before bringing LINK_N low. For remote UPDI, clear U12 P2, verify SWD isolated, release the SPI group, set UART TX idle high, then enable the programming group. Check echo and bus contention at the desired rate. For local programming, keep PROG_N high and use J4 in order of 3.3 V reference, data and ground. Supply the target from J1. Do not inject programmer power or high-voltage UPDI.

[U6 supports partial power-down](https://www.ti.com/lit/ds/symlink/sn74lvc244a.pdf). Verify disabled outputs and leakage through both ramps, especially MISO and UPDI. The MOSFET on the interrupt line keeps the pull-up on the switched side. Test the loss of Walter power with the AVR actively logging.

### Capture and consoles

Use the [AVR DA PORTMUX tables](https://ww1.microchip.com/downloads/en/DeviceDoc/AVR128DA28-32-48-64-Data-Sheet-40002183C.pdf#page=153). SPI0 is a client on PA4–PA7. SPI1 ALT1 uses PC4–PC7 for [23AA04M SRAM](https://www.microchip.com/en-us/product/23aa04m). Operate it in ordinary SPI mode and use PC7 as GPIO select. Reserve PF0 and PF1 for the [optional 32.768 kHz crystal](#crystal-routing).

| Port | TX and RX | USART route | RS-232 pair | Jack |
| --- | --- | --- | --- | --- |
| 1 | PA0, PA1 | 0 default | U9 channel 1 | J5 |
| 2 | PC0, PC1 | 1 default | U9 channel 2 | J6 |
| 3 | PF4, PF5 | 2 ALT1 | U10 channel 1 | J7 |
| 4 | PB0, PB1 | 3 default | U10 channel 2 | J8 |

**Mark J5–J8 SERIAL.** On J5 through J8, BaudGuard receives on pin 3 and transmits on pin 6. Pins 4 and 5 and the shield share ground. Pins 1, 2, 7 and 8 are open. U9 and U10 are both [TRS3232E](https://www.ti.com/lit/ds/symlink/trs3232e.pdf) dual transceivers. Each RS-232 line connects directly to its jack with a protection diode to ground. These four jacks have no Ethernet, PoE or galvanic isolation.

Use a straight-through cable when the target transmits on 3, receives on 6 and has compatible ground wiring. Trace the actual cable and check the [target console documentation](https://www.cisco.com/c/en/us/support/docs/routers/7000-series-routers/12223-14.html). If TX and RX need crossing, add a null-modem adapter at the equipment. Check the ground and handshake connections separately on RJ45 to DE-9 leads. Verify idle polarity, ground voltage, ESD protection and cable loading. Test with flow control off.

### Management Ethernet

Solder the [WIZ850io](https://docs.wiznet.io/Product/ioModule/WIZ850io) pins directly to **J15 and J16** without sockets for a separate rear ETH port. The module supplies the W5500, magnetics and 10/100 jack. Keep the paired Ethernet traces on the module. No PoE. This option is independent of the USB host and hub. The [network boundary](../docs/recovery.md#network-boundary) defines when firmware may use ETH for management or as an emergency Internet gateway. Both roles use the same wiring.

| Carrier lands | Module connector | Pins in ascending order |
| --- | --- | --- |
| J15 | J1 | GND, GND, MOSI, SCLK, active-low select, unused INTn |
| J16 | J2 | GND, 3.3 V, 3.3 V, NC, active-low reset, MISO |

On [sheet 11](Ethernet.kicad_sch), U17 is a [TLV75533P](https://www.ti.com/lit/ds/symlink/tlv755p.pdf) fed from W_VIN after D3. U5 keeps its existing loads. Budget 200 mA for the option against WIZnet’s 141 mA normal figure. At 4.6 V in and 200 mA, U17 dissipates about 0.26 W. Measure its temperature and rail droop with simultaneous LTE, Ethernet and USB loads. Check effective capacitance at bias. Probe TP13 for discharge.

[U19](https://www.ti.com/lit/ds/symlink/sn74lvc1g125.pdf) passes P1 to EN while V33_SW is present. R75 pulls EN low with U19 off. [U18](https://assets.nexperia.com/documents/data-sheet/74LVC125A.pdf) runs from ETH_3V3 with partial power-down protection. Three channels drive the module. The fourth drives Walter IO41. Fit R80–R83 at the buffer outputs. Check leakage in both directions and ringing at the receivers. Keep the SPI runs short over continuous return copper. Refine the buffer positions before routing.

1. Start with P1 and P6 low. No probe until authorized. If the option is omitted leave both low. Keep Ethernet independent of the AVR SPI host. Assign a [second SPI controller](https://docs.espressif.com/projects/esp-idf/en/v5.1.5/esp32s3/api-reference/peripherals/spi_master.html) in mode 0 with select high and clock low. Start at 1 MHz for bring-up.
2. Raise P6 to pull RSTn low through Q9. Enable P1, allow the rail to settle and hold reset for at least 500 µs after it is stable. Clear P6, wait at least 50 ms, then verify the W5500 version. Use [bounded polling](https://components.espressif.com/components/espressif/w5500) with INTn disconnected. Distinguish no response from a working chip with no cable.
3. To power down, close sessions, stop polling, deselect, assert reset, clear P1 and release P6 after rail collapse. Never block LTE or AVR capture on a missing module. A Walter cycle also cuts W_VIN. U12 can retain a high P1 and reapply Ethernet power when Walter returns. Reconcile the latch and policy before enabling traffic and repeat the reset sequence.

### Optional USB assembly

Use a plain **Pico 2 (RP2350, no W suffix)**. Solder two downward 20-pin strips and three matching DEBUG pins. Micro-USB faces the rear panel. With that end at the top, pad 1 of both 2.54 mm pitch sockets faces USB. The rows are 17.78 mm apart. J10 runs from Pico pins 1 to 20 and J11 from 40 to 21. J14 is a separate 3-way socket underneath the DEBUG row. Match SWCLK, ground and SWDIO by signal. Check the [mechanical drawing and pinout](https://datasheets.raspberrypi.com/pico/pico-2-datasheet.pdf) at actual scale and dry-fit all three strips. A factory-header variant with a keyed debug connector needs different mating hardware.

| Carrier pad | Pico 2 pin | Connection |
| --- | --- | --- |
| J10.1 / J10.2 | 1 GP0 TX / 2 GP1 RX | UART0 to Walter RX / from Walter TX |
| J11.1 | 40 VBUS | From U16. Direct to the onboard USB connector. Keep J11.2 (VSYS) open |
| J11.5 | 36 3V3 OUT | PICO_3V3 for sensing and Q6 gate only |
| J11.11 | 30 RUN | Q5 pulls low for reset |
| J14.1 / .2 / .3 | DEBUG | SWCLK / GND / SWDIO |

For serial only omit both USB groups. Leave J10, J11 and J14 empty and J13 unwired. Leave the U12 detection path populated. Remove all power before fitting or removing the option and commission USB as expected for the first test.

R69 (1 kΩ) and R67 (10 kΩ) give about 3.0 V at P0 for 3.3 V at J11.5, above the [TCA9534 threshold](https://www.ti.com/lit/ds/symlink/tca9534.pdf) of 0.7 × VCC. P0 alone cannot distinguish a missing board from a dead supply or identify a working application. Check both ramps and leakage with the socket empty.

### Control expander

U12 is a [TCA9534PWR](https://www.ti.com/lit/ds/symlink/tca9534.pdf) at 7-bit address **0x20**. A0, A1 and A2 are grounded. Use the plain TCA9534 variant. Q2 and Q3 connect switched SCL and SDA to the always-on segment. Their sources and gates face the switched side, with the gates on V33_SW. Each segment has its own 4.7 kΩ pull-ups. Measure low levels and rise times at 100 kHz. Recover a stuck bus before issuing commands. Bound retries so failed I²C does not stall AVR capture.

| Bit | Signal | Function |
| --- | --- | --- |
| P0 | PICO_OK input | Pico 3V3 OUT via R69. R67 biases low when absent |
| P1 | ETH_ON | High requests U17 through U19. R68 biases low |
| P2 | SWD_REQ | High permits the SWD pair when IO4 is low and the Pico rail is present |
| P3 | RESET_REQ | High turns on Q5, grounding RUN. The hub stays on |
| P4 | USB_ON | High enables U15 and U16 together. R47 holds both off at cold start |
| P5 | FAULT_N input | Low reports the U16 Pico and cable VBUS fault. R48 pulls high |
| P6 | ETH_RST | High pulls module RSTn low via Q9. R49 biases low |
| P7 | HUB_FAULT_N input | Low reports the U15 hub DC fault. R50 pulls high even with U15 omitted |

At **cold start**, write 0x00 to output register 1 before setting direction register 3 to 0xA1. Leave polarity register 2 zero. Verify the writes. Serialize register 1 updates from the verified output latch. Mask USB writes to P2–P4 (0x1C) and Ethernet writes to P1 and P6 (0x42). Preserve all other bits. The [monitor](../firmware/README.md) requests P4 **before** checking P0 and probing UART. Never apply the previous upstream-only enable sequence.

On a **Walter-only restart**, keep IO4 and PROG_N high. Read retained configuration, output latch and update journal before changing outputs. Resolve any pending recovery first. Preserve a healthy powered host across a Walter reboot.

### USB host and recovery link

[U13](https://www.ti.com/lit/ds/symlink/sn74cbtlv3125.pdf) is a bidirectional 3.3 V bus switch with power-off isolation, powered by V33_SW. R53, R54 and R70 hold the paths disabled by default. With Pico power present Q6 lets Walter IO4 pull UART_OE_N low. Q4 can then pull SWD_OE_N low if P2 is high. Disable UART0 logging and set TX idle high before enabling the link. Check IO4, both OE nets, the Pico pins and Walter RX during each power transition. Measure backfeed on both rails.

U13 channels 1–2 pass UART via R57/R58. Channels 3–4 pass programming signals via R59/R60. P2 enables debug alongside UART. **Keep IO16 high throughout SWD** so U6 releases the shared pins, especially IO18 during direction changes. Verify P2 low before enabling UPDI. Firmware must enforce that exclusion. See [recovery](../docs/recovery.md#usb-controller-recovery).

Mount the USB-A socket of the Pico OTG adapter in the [printed rear holder](panel/README.md). The supplied A-to-B cable runs from there to the external [Waveshare hub](https://www.waveshare.com/wiki/USB-HUB-4U). No USB receptacle or D+/D− routing on the carrier. Pin 40 supplies upstream VBUS as required by [Pico 2 host mode, page 17](https://datasheets.raspberrypi.com/pico/pico-2-datasheet.pdf#page=17). Remove the Pico for PC USB service. Never connect a PC to the powered Pico socket.

Prototype with [TinyUSB serial host drivers](https://github.com/hathach/tinyusb/blob/master/src/class/cdc/cdc_host.c). Enable the hub and required serial drivers only. Key ports by physical hub path and interface. Test actual VID/PID pairs, boot-time detach, line coding, break and concurrent traffic. Four physical ports are planned. Four simultaneous captures remain a bench target.

### Shared USB power

P4 drives both active-high [TPS2553DBVR switches](https://www.ti.com/lit/ds/symlink/tps2553.pdf). R47 holds the enables low while U12 starts up. Both switch inputs come from USB_5V. The switches limit current independently. P3 resets only the Pico.

| Switch | Output | Current setting | Fault to Walter |
| --- | --- | --- | --- |
| U15 | J13.1 → Waveshare DC plug | R86 26.1 kΩ 1%, 989 mA typical, 908–1081 mA range | P7 through U12, TP14, R50 pull-up |
| U16 | J11.1 → Pico pin 40 and upstream cable VBUS | R61 49.9 kΩ, 520 mA typical, 475–565 mA at nominal resistance | P5 through U12, R48 pull-up |

The [1 A design row](https://www.ti.com/lit/ds/symlink/tps2553.pdf#page=21) covers the entire J13 lead including the hub electronics and attached devices drawing from it. Keep sustained draw below 0.90 A there and below 0.40 A on U16. Measure each branch with the intended consoles. The hub can also draw via upstream USB. Removing its DC cable can shift load to U16. Keep its wall supply disconnected. Fit the 4 mm round lead through the M8 gland. Wire J13.1 to the center of the 5.5 × 2.1 mm plug and J13.2 to its sleeve. Check the hub polarity and measure plug voltage before connecting it.

**USB voltage requires a loaded test.** At nominal 5.111 V and [135 mΩ hot switch resistance](https://www.ti.com/lit/ds/symlink/tps2553.pdf#page=6), U15 loses about 122 mV at 0.90 A and U16 loses 54 mV at 0.40 A. That leaves 239 mV and 307 mV respectively above the [4.75 V port minimum](https://www.usb.org/sites/default/files/USB20_32_BC12_Drop_Droop_1_4_1.pdf#page=6). Converter error, ripple, board traces, connectors, the DC pigtail and the hub can consume this allowance. A 4% low U21 output would leave only about 35 mV on the hub path. Check the high end at no load as well. Use a short, low-resistance pigtail and verify every port.

C59 and C60 sit at U21. Review effective capacitance under bias. Murata lists 200 µF for 1–15 mΩ ESR and 1,000 µF above 15 mΩ. The nominal unswitched bank is about 180 µF including C53, C60, C42 and C44. Check tolerance, ESR and the additional switched capacitance during enable.

C53 provides bulk on the U21 output. C42/C55 bypass U15, C54 is on HUB_DC and C46 is on PICO_5V. Check startup with both outputs charging at once. A low fault pin can indicate sustained overload, excessive temperature or reverse voltage. The switch limits current in hardware independently of Walter. The [Walter monitor](../firmware/README.md#startup-and-field-failures) latches each fault **it samples** over I²C. Polling can miss a short pulse. With UART isolated and SWD disabled, clear P4 on either fault. Save the cause before a service reset. R62 and R74 bleed the two switched rails. Check that TP10 and TP12 discharge with powered equipment attached while TP9 stays live. Follow the [bench checklist](../docs/a15-bringup.md) before relying on the two-second dwell.

### Panel and mechanical fit

The [Newhaven NHD-02161Z-FSY-YBW-C](https://newhavendisplay.com/content/specs/NHD-02161Z-FSY-YBW-C.pdf#page=4) has a 5 V ST7066U parallel interface. J9 is a [TE 1-84952-6](https://www.te.com/en/product-1-84952-6.html) horizontal 16-way, 1 mm pitch, bottom-contact ZIF on the **top side**. Feed the integral flex straight from the front, exposed pads toward the PCB and stiffener up. Looking down with the rear jacks at the top, pin 1 is on the left. The LCD and J9 use the same numbering. The A14 top-contact part is incompatible with this assembly.

| LCD contact | J9 pad | Signal and destination |
| --- | --- | --- |
| 1, 2, 3 | 1, 2, 3 | GND, SW_5V and VO from 10 kΩ RV1 |
| 4, 5, 6 | 4, 5, 6 | RS at P0, R/W grounded, E at P1 with R90 pull-down |
| 7–10 | 7–10 | DB0–DB3 open for four-bit writes |
| 11–14 | 11–14 | DB4–DB7 in order from P4–P7 |
| 15, 16 | 15, 16 | LED anode through 68 Ω R92 and cathode to Q12 drain |

[U22](https://www.ti.com/lit/ds/symlink/tca6408a.pdf) uses V33_SW for VCCI and SW_5V for VCCP. ADDR tied to VCCP selects 0x21. C61 and C62 bypass the two supplies. R89 and R94 pull RESET and INT high on the 3.3 V side. The [TMP75B](https://www.ti.com/lit/ds/symlink/tmp75b.pdf) uses 0x48. Leave U12 at 0x20.

Take LCD power after U2 and before D3 so the watchdog cycles it with Walter. Verify **4.8–5.2 V at J9.2 relative to J9.1** under load. Set RV1 for about 0.5 V on VO at room temperature and adjust by eye. With a 4 V LED drop, 5 V supply and negligible switch drop, R92 sets about 15 mA during each on period. Check current on the bench. R91 keeps Q12 off at reset. IO5 drives the gate via R93. Include the backlight in the system rail budget.

For first light hold IO5 low. Write 0x00 to U22 output register 0x01 before setting configuration register 0x03 to 0x00. Leave unused P2 and P3 low. Follow the ST7066U power-up delays and four-bit entry sequence. Pulse E high then low for each nibble, high nibble first. Allow the full instruction times, especially for clear and home. The grounded R/W prevents busy-flag reads. See the [panel firmware plan](../firmware/README.md#character-lcd).

Check the [panel drawing](../docs/BaudGuard-A15-fit.pdf), [placement print](BaudGuard-placement.pdf) and [cradle and flex clearances](../docs/hardware.md#removable-front) before cutting the replaceable panels. Secure the hub beside the case and route the [captive DC cable over H2](../docs/hardware.md#rear-hub-leads) after installing the screw. Check USB-A clearance above J1 with both plugs fitted. SW1 and all six power indicators stay inside.

## Check and render

From the repository root, use Python 3, KiCad 9 with its Python bindings and standard libraries and Poppler tools (`pdftocairo`, `pdfinfo`, `pdfunite` and `pdftoppm`) for print copies and previews.

```sh
python3 hardware/check.py
python3 hardware/check.py --render
```

The first command reports the serial-only subtotal after Modules and the full electronics subtotal after Ethernet option. It runs ERC, checks critical physical pin paths in the exported XML and reconciles references, values, population, footprints and extended prices against the CSV. It also checks placement, schematic parity, the panel centers, rear cable keepouts, board profile, mounting drill export, protected input and hub trace widths and fit PDF. It fails on open connections, DRC issues, missing inner planes or a via drill closer than 0.08 mm to a surface pad’s bounding box. The second repeats the checks, plots the placement and copper layers, renders both schematic PDF sizes, verifies every page and refreshes the README previews. The editable KiCad sheets are the design source. Update the price summary when the BOM changes. These checks cannot validate symbol pinouts against silicon, mechanical fit, component tolerances or operation on a bench.

To regenerate the PCB images, install the KiCad 9 Python bindings and 3D model library. Run `python3 hardware/render_pcb.py` from the repository root. Use `--view top`, `--view bottom` or `--view carrier` for a single image. Add `--preview` for small files in the current directory. The script uses temporary board copies and accepts a local model tree at `~/.cache/baudguard-kicad/3dmodels` or the path in `KICAD9_3DMODEL_DIR`.
