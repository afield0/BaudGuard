# BaudGuard carrier · Rev A10

[US Letter PDF · 8½ × 11](BaudGuard-Letter.pdf) · [Full-size PDF · 11 × 17](BaudGuard.pdf) · [KiCad project](BaudGuard.kicad_pro) · [Priced parts list](BOM.csv)

Revision A10 uses four identically wired RS-232 jacks and independently optional Ethernet and USB hardware. The [USB monitor and display logic](../firmware/README.md) have host tests. The [board](BaudGuard.kicad_pcb) uses four layers with revised USB and Ethernet placement. The applications and bench validation are still in progress. All eleven editable sheets use US ANSI B (11 × 17 inches). The US Letter print copy scales each drawing uniformly to about 65% on 8½ × 11 inch paper. Both PDFs use landscape orientation. Print at actual size. The title block records the original drawing size and board revision. Follow wires within each sheet and use the sheet pins on page 1 to trace signals between sheets. Supply and ground symbols connect across the hierarchy. Keep the project, symbol library, library table and child sheets together. The symbols use the project-local BG library and the footprints use the KiCad 9 libraries plus [BaudGuard.pretty](BaudGuard.pretty) and [fp-lib-table](fp-lib-table). The local RJ45 and barrel-jack variants trim KiCad silkscreen at the rear edge while preserving the original lands. The other local footprints define Hammond mounting holes, direct-solder WIZ850io rows and the five-pin U15 converter.

## PCB review

[Editable board](BaudGuard.kicad_pcb) · [Placement print](BaudGuard-placement.pdf) · [Copper layers at 1:1](BaudGuard-routing.pdf) · [Carrier render](../docs/images/pcb-a10-carrier.png)

| Component side | Underside |
| --- | --- |
| [![Component outlines, module seats and pin markings](../docs/images/pcb-a10-top.png)](../docs/images/pcb-a10-top.png) | [![Back traces and test point legend](../docs/images/pcb-a10-bottom.png)](../docs/images/pcb-a10-bottom.png) |

The 1.6 mm carrier keeps the A9 panel and mounting coordinates. The copper PDF shows all four layers looking down from the component side. Print at actual size and verify the 25.4 mm bar before checking fit.

| Layer | Use |
| --- | --- |
| F.Cu | Components, signal traces and the main DC and hub feeds |
| In1.Cu | GND plane |
| In2.Cu | V33_AO plane, always on |
| B.Cu | Signal crossovers, 12 V to U15 and W_VIN to Walter |

A10 keeps the protected feed, Walter supply and hub feed. Short hand-routed connections join U15, the trim pair, the damping components and the two USB branches. The WIZ850io bypass parts C49 and C50 sit on the back at J16. The WIZ placement restriction on top still applies. [FreeRouting 2.6.0](https://github.com/freerouting/freerouting/releases/tag/v2.6.0) routed the remaining connections through a local Specctra DSN/SES exchange. Two front pours spread heat from D1. Check both pad temperatures in the closed enclosure. The board uses a 0.20 mm minimum trace, 0.20 mm net-class clearance, 0.50 mm copper-to-edge clearance and standard 0.60/0.30 mm through vias. Two vias on the Walter feed and two on the protected 12 V feed use 0.80/0.40 mm. The module and cable lanes restrict component placement. The Walter antenna/SIM and screw keepouts also exclude copper. Keep this distinction when exporting another routing pass.

### Routing changes

These distances follow track centerlines between the indicated pad centers. They exclude via barrels and ground return paths.

| Path | A9 | A10 | A10 vias |
| --- | ---: | ---: | ---: |
| C45 to U16 pin 1, USB input bypass | 44.74 mm | 2.81 mm | 0 |
| C44 to U16 pin 1 | 43.05 mm | 5.96 mm | 0 |
| C43 to U16 pin 6, Pico branch | 20.28 mm | 3.46 mm | 0 |
| C50 to J16 pin 3, Ethernet bypass | 19.17 mm | 3.18 mm | 0 |
| C49 to J16 pin 3 | 25.80 mm | 5.86 mm | 0 |
| U18 pin 6 to R81, buffered Ethernet clock | 12.44 mm | 2.61 mm | 0 |
| J2 pin 9 to U18 pin 5, incoming Ethernet clock | 66.23 mm | 67.32 mm | 3 |
| J2 pin 5 to U6 pin 2, AVR link clock | 9.85 mm | 6.64 mm | 1 |
| U12 pin 11 to Q9 gate, Ethernet reset | 203.40 mm | 147.14 mm | 6 |
| J3 pin 5 to J9 pin 3, SCL | 140.57 mm | 139.21 mm | 1 |
| J3 pin 6 to J9 pin 4, SDA | 161.57 mm | 161.13 mm | 2 |

The board has 331 through vias, down from 333. R80–R83 each connect to U18 in less than 3 mm on the front layer. The incoming Ethernet clock now crosses layers three times, up from one. Check the return path at each transition and scope the clock at U18 before increasing SPI speed.

### Assembly views

The front retains pin 1 and polarity marks. Added outlines move with their components in named KiCad groups. Where space is tight, use the placement PDF for the complete references. The back carries the TP1–TP15 key. Page two of the placement PDF shows the underside. The carrier render omits Walter, Pico 2 and WIZ850io. The U15 module, new capacitors, R85 and F3 use approximate envelopes. The render uses the RJHSE538X family model for J5–J8 and approximate bodies for J1, J13, F1, F2, U1, U3 and U6. Use part drawings for panel cuts and height checks.

**Before ordering** follow the [assembly checklist](../docs/a10-bringup.md) and check the board against the actual case and modules, especially S4 screw access, the Pico plug, J13 cable bend, Walter underside clearance and SIM travel. Review converter keepouts, high-current widths, return paths around the opening and decoupling loops. Confirm the stackup, via tenting and clearances with the fabricator. The long control and I²C routes and the SPI paths need timing checks. Bench-test the loaded rails, temperature rise, RF performance and recovery paths before field use.

## One-unit cost model

USD planning snapshot, 15 December 2026. The [CSV](BOM.csv) includes order codes or generic specifications, quantities, reference designators, footprints, price basis and links. Supplier amounts use single-unit pricing multiplied by fitted count, with no assumed reel discount. Catalogue listings can be cached, unavailable or from a marketplace seller. Recheck stock, minimums, delivery costs and packaging before ordering, especially U2, U6 and the port suppressors.

| Add in order | Increment | Running total |
| --- | ---: | ---: |
| Carrier with sockets, service switch and protection, before USB options | $72.63 | $72.63 |
| [Walter SoM](https://www.crowdsupply.com/dptechnics/walter/) | $77.00 | $149.63 |
| [LTE antenna](https://www.digikey.com/en/products/detail/taoglas-limited/fxub63-07-0150c/4965532) | $7.67 | $157.30 |
| OLED module, completing serial-only electronics | $6.00 | **$163.30** |
| [Murata USB supply](#shared-usb-power) including fuse, damping, trim and Q7 | $12.40 | $175.70 |
| [Pico 2](https://www.raspberrypi.com/products/raspberry-pi-pico-2/) and three header strips | $5.90 | $181.60 |
| [USB-HUB-4U](https://www.waveshare.com/usb-hub-4u.htm), short OTG and USB cables, DC pigtail | $22.99 | **$204.59** |
| Ethernet switched supply, buffers, reset and passives | $2.72 | $207.31 |
| [WIZ850io](https://www.digikey.com/en/products/detail/wiznet/WIZ850IO/8789619) | $24.52 | **$231.83** |
| Bare PCB allowance for one board in a small batch | $10.00 | $241.83 |
| [1598BBBK](https://www.newark.com/hammond/1598bbbk/case-black-36x154x179mm/dp/24B7989) ($17.89), fasteners, cable grips, printed panel and harness ($5 allowance) | $22.89 | **$264.72** |
| [12 V adapter](https://www.digikey.com/en/products/detail/mean-well-usa-inc/GST60A12-P1J/7703712) and cord | $23.40 | **$288.12** |
| Optional no-lip 1U shelf, restraints and bezel materials | $55.19 | **$343.31** |

With the TI alternate, add $5.79 for $237.62 in electronics. The Murata electronics subtotal includes $199.39 in catalogue pricing and $32.44 in estimates. To omit Ethernet, skip both **Ethernet hardware** and **Ethernet option** ($27.24). To omit USB, skip **USB hardware** (U15 and support parts) and **USB option** (plug-in parts and cables), saving $41.29. Fit the complete USB supply before installing the USB option on an existing serial carrier. Y1, C22 and C23 remain DNP. TP1–TP15 are copper pads. Recheck fit, prices and thermal limits before ordering. Excludes tax, shipping, equipment console leads, adapters at the target, SIM and service, labor, tools and compliance work.

## Electrical review

### Power and restart

J1 takes **regulated 12 V DC, center positive, 5.5 × 2.1 mm, 5 A supply**. The 5 A jack feeds a 4 A hold PTC (F1) and a 5 A, 40 V Schottky (D1). Use wide copper and thermal relief appropriate to the load. D2 is a transient suppressor on the protected input. U3 is a [TRACO TSR 2-2450N](https://www.tracopower.com/sites/default/files/products/datasheets/tsr2n_datasheet.pdf) with a 5 V, 2 A output. Keep traces clear of the converter underside. Check the jack switch terminals with a meter before fitting U3.

| Probe | Net | Expected behavior |
| --- | --- | --- |
| TP1 | WDI | Walter IO38 drives falling edges |
| TP2 | SW_ON | Open-drain watchdog output pulled up on the always-on side |
| TP3 | SW_5V | U2 output before the blocking diode, discharged by QOD |
| TP4 | W_VIN | Walter pin 28 after D3, with R4 bleed and C14/C15 close to the socket |
| TP5 | V33_AO | U4 supplies the AVR, SRAM, transceivers and watchdog throughout a Walter restart |
| TP6 | V33_SW | U5 powers the display, sensor, U6 and U13 from W_VIN |
| TP7 | GND | Common return for both domains and every console |
| TP8 | V5_AO | Regulated 5 V from U3 |
| TP9 | USB_5V | U15 output to both USB branches, enabled by P4 |
| TP10 | PICO_5V | U16 output to Pico pin 40 and its onboard USB VBUS |
| TP11 | V12_SAFE | Protected 12 V input to U3 and the source side of F3 |
| TP12 | HUB_DC | J13 pin 1 after F2. Check voltage at the hub plug under load as well |
| TP13 | ETH_3V3 | U17 output with the Ethernet option. Expect 3.3 V only when W_VIN is present and P1 is enabled |
| TP14 | USB_VIN | U15 pin 2 after F3. Live even with USB off |
| TP15 | GND | Local ground for a short probe spring at TP14 |

**Budget the two buck converters together.** Allow 1.50 A on U3 (1.30 A for controller and capture plus 0.20 A for Ethernet), 2.00 A through F2 and 0.40 A through U16. At 11.5 V after D1 and 85% efficiency, the estimated input is 5 × 3.90 / (11.5 × 0.85) ≈ 1.99 A before idle losses. At the same efficiency even a 2 A U3 load plus the same USB budget draws about 2.25 A. At 2.25 A and a 0.5 V drop D1 dissipates about 1.13 W. Check hot PTC hold current, diode temperature, jack drop, converter cooling and startup under LTE bursts. PTC hold current is neither a precise current limit nor a guarantee of tripping with a current-limited adapter. Test coordination with the actual supply. These are prototype estimates for serial equipment. The individual converter nameplates cannot all be allocated to peripheral loads.

**Unplug Walter service USB during normal use and restart testing.** [Walter §5.1](https://quickspot.io/datasheet/walter_datasheet.pdf#page=8) ties VIN directly to USB VBUS. D3 isolates the carrier upstream of Walter. USB power can still sustain Walter, U5 and the Ethernet regulator input. Start with a current-limited supply and dummy load. Verify the 5.5 V absolute maximum at TP4 during hot plug and release, measure the actual voltage minimum during LTE bursts and confirm the module fully discharges before restart. Check each [MCP1700](https://www.microchip.com/en-us/product/mcp1700) against measured load, temperature and dropout. See the [timing calculations and fault tests](../docs/watchdog.md).

### Power indicators

The six main-board indicators on sheet 2 are wired from their respective rails through individual resistors to ground. They draw no GPIO current and work without firmware. Place them in two labeled groups visible during bench service. D24 on sheet 10 adds a seventh indication for the hub connector.

| LED | Marking | Supply | Resistor | Approximate LED current |
| --- | --- | --- | --- | ---: |
| D18 green | IN | V12_SAFE after F1 and D1 | R39 10 kΩ | 0.96 mA |
| D19 green | 5V | V5_AO at TP8 | R40 4.7 kΩ | 0.64 mA |
| D20 green | 3V3 | V33_AO at TP5 | R41 1 kΩ | 1.30 mA |
| D21 amber | SW | SW_5V at TP3, before D3 | R42 4.7 kΩ | 0.64 mA |
| D22 amber | VIN | W_VIN at TP4, after D3 | R43 4.7 kΩ | 0.55 mA |
| D23 amber | AUX | V33_SW at TP6 | R44 1 kΩ | 1.30 mA |
| D24 amber | HUB | HUB_DC at TP12 | R66 4.7 kΩ | 0.64 mA |

Estimates assume a 2 V LED drop, about 11.6 V past D1 and 4.6 V past D3. Use high-efficiency, low-forward-voltage LEDs and verify brightness on the bench. These are presence indicators. They cannot certify voltage tolerance or prove a rail reached zero. Keep R4 as a dedicated bleed.

With DC present and service USB unplugged, D18–D23 should light during normal operation. D24 follows the hub supply. A watchdog cycle should leave all three greens on, drop D21 first and extinguish D22 and D23 as the downstream supply decays. If D21 goes out but D22 or D23 stays lit, check for USB power or signal backfeed. Scope TP3, TP4 and TP6 with the LEDs fitted before signing off on the cold restart.

### Walter and the power boundary

Looking down at the [Walter module](https://quickspot.io/datasheet/walter_datasheet.pdf#page=10) with USB at the top, J2 runs from Walter 1 to 14 on the left. J3 runs from Walter 28 to 15 on the right. Both socket pad 1 marks face USB. The pitch is 2.54 mm, with 17.78 mm between rows. Reserve access from the antenna end for the [underside SIM and base hatch](../docs/sim-access.md). Check the real module before committing those footprints. Keep Walter IO0 and 3V3 OUT disconnected. Walter and the OLED are removable modules priced separately from their sockets.

| Function | Walter GPIO | Interface |
| --- | --- | --- |
| Clock, MOSI, MISO, select | 12, 11, 13, 10 | SPI through U6 group 1, enabled low on IO15 |
| Data ready | 7 | AVR PD0 high turns Q1 on and pulls IRQ_N low |
| Programmer TX, RX | 17, 18 | U6 group 2 for UPDI or U13 for SWCLK and bidirectional SWDIO. Use only one programmer at a time |
| Heartbeat and VIN ADC | 38, 1 | WDI and the 100 kΩ / 82 kΩ divided module rail |
| SDA, SCL | 8, 9 | J9 OLED, TMP75B and U12 through Q2 and Q3 |
| Walter TX, RX to USB host | 43, 44 | J2.3 and J2.2 via U13. Framed Pico data only |
| UART_N | 4 | J3.14 low allows UART when Pico power is present. P2 additionally gates SWD |
| Spare | 2, 5, 6 | Leave J2.13, J3.13 and J3.12 open |
| Ethernet SCK, MOSI, MISO, CS_N | 39, 40, 41, 42 | J2.9–12, dedicated SPI via U18. Keep external pin JTAG disabled |

Both U6 buffer groups default disabled. Initialize SPI mode and deassert select before bringing LINK_N low. For remote UPDI, clear U12 P2, verify SWD isolated, release the SPI group, set UART TX idle high, then enable the programming group. Check echo and bus contention at the desired rate. For local programming, keep PROG_N high and use J4 in order of 3.3 V reference, data and ground. Supply the target from J1. Do not inject programmer power or high-voltage UPDI.

[U6 supports partial power-down](https://www.ti.com/lit/ds/symlink/sn74lvc244a.pdf). Verify disabled outputs and leakage through both ramps, especially MISO and UPDI. The MOSFET on the interrupt line keeps the pull-up on the switched side. Test the loss of Walter power with the AVR actively logging.

### Capture and consoles

Use the [AVR DA PORTMUX tables](https://ww1.microchip.com/downloads/en/DeviceDoc/AVR128DA28-32-48-64-Data-Sheet-40002183C.pdf#page=153). SPI0 is a client on PA4–PA7. SPI1 ALT1 uses PC4–PC7 for [23AA04M SRAM](https://www.microchip.com/en-us/product/23aa04m). Operate it in ordinary SPI mode and use PC7 as GPIO select. The initial clock is internal. Leave PF0 and PF1 available for an optional crystal.

| Port | TX and RX | USART route | RS-232 pair | Jack |
| --- | --- | --- | --- | --- |
| 1 | PA0, PA1 | 0 default | U9 channel 1 | J5 |
| 2 | PC0, PC1 | 1 default | U9 channel 2 | J6 |
| 3 | PF4, PF5 | 2 ALT1 | U10 channel 1 | J7 |
| 4 | PB0, PB1 | 3 default | U10 channel 2 | J8 |

**Mark J5–J8 SERIAL.** On J5 through J8, BaudGuard receives on pin 3 and transmits on pin 6. Pins 4 and 5 and the shield share ground. Pins 1, 2, 7 and 8 are open. U9 and U10 are both [TRS3232E](https://www.ti.com/lit/ds/symlink/trs3232e.pdf) dual transceivers. Each RS-232 line connects directly to its jack with a protection diode to ground. These four jacks have no Ethernet, PoE or galvanic isolation.

Use a straight-through cable when the target transmits on 3, receives on 6 and has compatible ground wiring. Trace the actual cable and check the [target console documentation](https://www.cisco.com/c/en/us/support/docs/routers/7000-series-routers/12223-14.html). If TX and RX need crossing, add a null-modem adapter at the equipment. Check the ground and handshake connections separately on RJ45 to DE-9 leads. Verify idle polarity, ground voltage, ESD protection and cable loading. Test with flow control off.

### Management Ethernet

Solder the [WIZ850io](https://docs.wiznet.io/Product/ioModule/WIZ850io) pins directly to **J15 and J16** without sockets for a separate rear ETH port. The module supplies the W5500, magnetics and 10/100 jack. Keep the paired Ethernet traces on the module. No PoE. This option is independent of the USB host and hub. The [network boundary](../docs/recovery.md#network-boundary) describes the proposed management role.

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

U12 is a [TCA9534PWR](https://www.ti.com/lit/ds/symlink/tca9534.pdf) at 7-bit address **0x20**. A0, A1 and A2 are grounded. Use the plain TCA9534 variant. Q2 and Q3 connect switched SCL and SDA to the always-on segment. Their sources and gates face the switched side, with the gates on V33_SW. Each segment has its own 4.7 kΩ pull-ups. Check the OLED for extra pull-ups and measure low levels and rise times at 100 kHz. Recover a stuck bus before issuing commands. Bound retries so failed I²C does not stall AVR capture.

| Bit | Signal | Function |
| --- | --- | --- |
| P0 | PICO_OK input | Pico 3V3 OUT via R69. R67 biases low when absent |
| P1 | ETH_ON | High requests U17 through U19. R68 biases low |
| P2 | SWD_REQ | High permits the SWD pair when IO4 is low and the Pico rail is present |
| P3 | RESET_REQ | High turns on Q5, grounding RUN. The hub stays on |
| P4 | USB_ON | High releases U15 enable, powering the Pico and hub together |
| P5 | FAULT_N input | Low reports the U16 Pico branch fault. No F2 or hub telemetry |
| P6 | ETH_RST | High pulls module RSTn low via Q9. R49 biases low |
| P7 | Spare input | R50 pulls low |

At **cold start**, write 0x00 to output register 1 before setting direction register 3 to 0xA1. Leave polarity register 2 zero. Verify the writes. Serialize register 1 updates from the verified output latch. Mask USB writes to P2–P4 (0x1C) and Ethernet writes to P1 and P6 (0x42). Preserve all other bits. The [monitor](../firmware/README.md) requests P4 **before** checking P0 and probing UART. Never apply the previous upstream-only enable sequence.

On a **Walter-only restart**, keep IO4 and PROG_N high. Read retained configuration, output latch and update journal before changing outputs. Resolve any pending recovery first. Preserve a healthy powered host across a Walter reboot.

### USB host and recovery link

[U13](https://www.ti.com/lit/ds/symlink/sn74cbtlv3125.pdf) is a bidirectional 3.3 V bus switch with power-off isolation, powered by V33_SW. R53, R54 and R70 hold the paths disabled by default. With Pico power present Q6 lets Walter IO4 pull UART_OE_N low. Q4 can then pull SWD_OE_N low if P2 is high. Disable UART0 logging and set TX idle high before enabling the link. Check IO4, both OE nets, the Pico pins and Walter RX during each power transition. Measure backfeed on both rails.

U13 channels 1–2 pass UART via R57/R58. Channels 3–4 pass programming signals via R59/R60. P2 enables debug alongside UART. **Keep IO16 high throughout SWD** so U6 releases the shared pins, especially IO18 during direction changes. Verify P2 low before enabling UPDI. Firmware must enforce that exclusion. See [recovery](../docs/recovery.md#usb-controller-recovery).

Run a flexible Micro-USB OTG pigtail and A-to-B cable from Pico to the upstream USB-B socket on the external [Waveshare hub](https://www.waveshare.com/wiki/USB-HUB-4U). No USB receptacle or D+/D− routing on the carrier. Pin 40 supplies upstream VBUS as required by [Pico 2 host mode, page 17](https://datasheets.raspberrypi.com/pico/pico-2-datasheet.pdf#page=17). Remove the Pico for PC USB service. Never connect a PC to the powered Pico socket.

Prototype with [TinyUSB serial host drivers](https://github.com/hathach/tinyusb/blob/master/src/class/cdc/cdc_host.c). Enable the hub and required serial drivers only. Key ports by physical hub path and interface. Test actual VID/PID pairs, boot-time detach, line coding, break and concurrent traffic. Four physical ports are planned. Four simultaneous captures remain a bench target.

### Shared USB power

U15 converts the protected 12 V input to 5 V for the Pico and hub. Fit the [standard Murata OKR-T/3-W12-C](https://www.digikey.com/en/products/detail/murata-power-solutions-inc/OKR-T-3-W12-C/2095720) or evaluate the [TI PTR08060WVD](https://www.digikey.com/en/products/detail/texas-instruments/PTR08060WVD/1698955) at $14.06. The branch budget stays at 2.4 A with either module. The [Murata drawing, pp. 3–4 and 14](https://www.farnell.com/datasheets/2613793.pdf#page=14) and [TI drawing, pp. 3–4, 8–9 and 15](https://www.ti.com/lit/ds/symlink/ptr08060w.pdf#page=15) give the limits used here.

| Pin from the square end | Function | A10 connection |
| --- | --- | --- |
| 1 | ON/OFF or Inhibit | Q7 drain. Open enables, grounded disables |
| 2 | VIN | TP14 after F3 |
| 3 | Common | GND plane |
| 4 | VOUT | USB_5V, TP9, F2 and U16 |
| 5 | Trim | R86 and R87 to ground, 536 Ω each in parallel for 268 Ω |

**Assembly.** Use the 1.70 mm pitch drawing and square pin 1. Do not install a Pololu or forced-enable W12E module. The [common footprint](BaudGuard.pretty/DC_DC_SIP5_P1.70.kicad_mod) uses 1.42 mm pads and a nominal 1.10 mm plated hole. TI calls for at least 0.040 in (1.016 mm) finished. Murata recommends 0.037 ±0.003 in. There is no useful common production tolerance. The prototype favors TI clearance and deliberately exceeds Murata’s recommended hole. Obtain finished-hole and annular-ring tolerances, then qualify both lead styles on samples before treating them as substitutes. Check joint fill, rocking and case clearance. Fit both 0.1% trim resistors next to pin 5. Leave trim free of capacitors.

**Control.** R71/R72 bias Q7 on at cold start. P4 high drives Q8, pulling the Q7 gate low and releasing pin 1. Q7 uses the [Diodes BSS123-7-F](https://www.diodes.com/datasheet/download/BSS123.pdf#page=2) with a 10 nA off-state limit at 20 V and 25 °C. TI recommends leakage below 100 nA. Verify hot leakage, startup and shutdown on each module. P4 controls conversion while the input remains live.

**Input.** F3 is a [3 A fast fuse](https://www.digikey.com/en/products/detail/bourns-inc/SF-1206F300-2/1948171) in the U15 feed only. Confirm pulse withstand and fault clearing with the actual adapter and F1. C53 is the direct 150 µF input capacitor. Its nominal value allows for −20% tolerance against TI’s 100 µF minimum. Check ripple rating ≥650 mA RMS and ESR <100 mΩ. R85 (0.22 Ω) is in series with C55 (220 µF) to ground, away from the DC load path. These are trial values for [cable damping](https://www.analog.com/media/en/technical-documentation/application-notes/an88f.pdf#page=3). Neither this network nor [D2](https://www.diodes.com/part/view/SMBJ15A) ensures a 14 V ceiling. Use only regulated 12 V. Measure TP14 on live insertion before fitting U15 and redesign the protection if margin is insufficient.

**Output.** C54 supplies 150 µF non-ceramic directly at U15. C46 is downstream of U16. Include the switching state of U16, effective ceramic capacitance, cables and hub when evaluating the load. Murata allows 200 µF at 1–15 mΩ and 1000 µF above 15 mΩ. Confirm the effective network over frequency and temperature. Check TI’s ceramic and bulk limits as well. The [bench checklist](../docs/a10-bringup.md) covers the open items.

- **J13** carries 5 V after F2 on pin 1 and GND on pin 2. Use a short pigtail rated for at least 3 A and a 5.5 × 2.1 mm plug. Confirm polarity against the supplied adapter with a meter before connection. Budget 2 A total at the jack. Leave the hub wall adapter disconnected.
- **U16** turns on with USB_5V and protects the Pico and upstream cable together. R61 is 49.9 kΩ. The [TPS2553 table](https://www.ti.com/lit/ds/symlink/tps2553.pdf#page=7) gives 475–565 mA over temperature, 520 mA typical. Keep steady draw below 400 mA including both loads. Test C46 inrush, fault latency and P5 leakage with U15 off. A missing DC pigtail can move hub load onto VBUS.
- **Shutdown** isolates IO4 and clears P2 before P4 falls. R62 and R74 bleed the branches. Scope TP9, TP10 and TP12 with downstream equipment independently powered. Ensure neither the hub nor a console holds the rails up. Verify actual cold resets before relying on the firmware dwell. Use P3 for Pico-only reset. Power cycling P4 interrupts every USB session.

### Panel and mechanical fit

J9 expects ground, 3.3 V, SCL and SDA. Verify the [display module](https://electropeak.com/0-96-inch-i2c-oled-display-module-ssd1306) before plugging it in. Account for parallel pull-ups. Use a short harness if needed for the front panel. Mount the [TMP75B](https://www.ti.com/lit/ds/symlink/tmp75b.pdf) near a vent, address 0x48. Check the OLED window and optional LTE opening against the loose front panel. The [display](../docs/rack.md) handles status and identification over I²C. SW1 and all seven power indicators stay inside the case. The [panel drawing](../docs/BaudGuard-A10-fit.pdf) and [placement print](BaudGuard-placement.pdf) are fit studies. Check [clearances and antenna placement](../docs/hardware.md#mechanical-constraints) before routing or cutting the replaceable panels. Secure the hub beside the case and fit the [split rear grip](../docs/hardware.md#rear-hub-leads) around the two leads after installing the H2 screw.

## Check and render

From the repository root, use Python 3, KiCad 9 with its Python bindings and standard libraries and Poppler tools (`pdftocairo`, `pdfinfo`, `pdfunite` and `pdftoppm`) for print copies and previews.

```sh
python3 hardware/check.py
python3 hardware/check.py --render
```

The first command reports the serial-only subtotal after Modules and the full electronics subtotal after Ethernet option. It runs ERC, checks critical physical pin paths in the exported XML and reconciles references, values, population, footprints and extended prices against the CSV. It also checks placement, schematic parity, the panel centers, rear cable keepouts, board profile, mounting and U15 drill exports, minimum USB track widths and fit PDF. It fails on open connections, DRC issues, missing inner planes or a via drill closer than 0.08 mm to a surface pad’s bounding box. The second repeats the checks, plots the placement and copper layers, renders both schematic PDF sizes, verifies every page and refreshes the README previews. The editable KiCad sheets are the design source. Update the price summary when the BOM changes. These checks cannot validate symbol pinouts against silicon, mechanical fit, component tolerances or operation on a bench.

To regenerate the PCB images, install the KiCad 9 Python bindings and 3D model library. Run `python3 hardware/render_pcb.py` from the repository root. Use `--view top`, `--view bottom` or `--view carrier` for a single image. Add `--preview` for small files in the current directory. The script uses temporary board copies and accepts a local model tree at `~/.cache/baudguard-kicad/3dmodels` or the path in `KICAD9_3DMODEL_DIR`.
