# BaudGuard carrier · Rev A4

[US Letter PDF · 8½ × 11](BaudGuard-Letter.pdf) · [Full-size PDF · 11 × 17](BaudGuard.pdf) · [KiCad project](BaudGuard.kicad_pro) · [Priced parts list](BOM.csv)

Revision A4 uses four identically wired RS-232 jacks and an optional removable USB host with Walter-controlled recovery. The [host-tested monitor](../firmware/README.md) is the first firmware component. Board layout, complete applications and bench validation are pending. All nine editable sheets use US ANSI B (11 × 17 inches). The US Letter print copy scales each drawing uniformly to about 65% on 8½ × 11 inch paper. Both PDFs use landscape orientation. Print at actual size. The title block records the original drawing size and board revision. Follow wires within each sheet and use the sheet pins on page 1 to trace signals between sheets. Supply and ground symbols connect across the hierarchy. Keep the project, symbol library, library table and child sheets together. The symbols use the project-local BG library and the footprints use the KiCad 9 libraries.

## One-unit cost model

USD planning snapshot, 14 December 2026. The [CSV](BOM.csv) includes order codes or generic specifications, quantities, reference designators, footprints, price basis and links. Supplier amounts use single-unit pricing multiplied by fitted count, with no assumed reel discount. Catalogue listings can be cached, unavailable or from a marketplace seller. Recheck stock, minimums, delivery costs and packaging before ordering, especially U2, U6 and the port suppressors.

| Add in order | Increment | Running total |
| --- | ---: | ---: |
| Carrier including sockets and USB power circuit | $76.99 | $76.99 |
| [Walter SoM](https://www.crowdsupply.com/dptechnics/walter/) | $77.00 | $153.99 |
| [LTE antenna allowance](https://www.digikey.com/en/products/detail/taoglas-limited/fxub63-07-0150c/4965532) | $7.67 | $161.66 |
| OLED module estimate, completing the serial-only electronics | $6.00 | **$167.66** |
| [ESP32-S3-DevKitC-1-N32R16V](https://www.adafruit.com/product/5364) | $19.95 | $187.61 |
| [Four-port powered hub, adapter and upstream cable](https://plugable.com/products/usb2-hub4bc/) | $23.95 | **$211.56** |
| Bare PCB allowance for one board in a small batch | $10.00 | $221.56 |
| Printed case, fasteners, feet and harness | $9.00 | **$230.56** |
| [New 12 V supply](https://www.digikey.com/en/products/detail/mean-well-usa-inc/GST25A12-P1J/7703648) and cord | $18.30 | **$248.86** |
| Optional pair of extended metal rack ears and hardware | $20.00 | **$268.86** |

Of the $211.56 electronics subtotal, $193.55 comes from listings and $18.01 from estimates. For a serial-only assembly omit the two USB option rows in the BOM, saving $43.90. Allow separately for any adapters needed at the equipment. Reprice the PCB and case after fitting the hub and second module. Exclude Y1, C22 and C23 marked DNP, meaning do not populate. TP1–TP11 are exposed copper pads. The total excludes tax, shipping, an existing shelf, console cables, SIM and service, labor, tools and compliance work. A reused supply saves $18.30 if it meets the input specification.

## Electrical review

### Power and restart

J1 takes **regulated 12 V DC, center positive, 5.5 × 2.1 mm, 2 A supply**. F1 and D1 provide resettable overcurrent and reverse polarity protection. D2 is a transient suppressor on the protected input. U3 is a [TRACO TSR 2-2450N](https://www.tracopower.com/sites/default/files/products/datasheets/tsr2n_datasheet.pdf) with a 5 V, 2 A output. Keep traces clear of the converter underside. Check the jack switch terminals with a meter before fitting U3.

| Probe | Net | Expected behavior |
| --- | --- | --- |
| TP1 | WDI | Walter IO38 drives falling edges |
| TP2 | SW_ON | Open-drain watchdog output pulled up on the always-on side |
| TP3 | SW_5V | U2 output before the blocking diode, discharged by QOD |
| TP4 | W_VIN | Walter pin 28 after D3, with R4 bleed and C14/C15 close to the socket |
| TP5 | V33_AO | U4 supplies the AVR, SRAM, transceivers and watchdog throughout a Walter restart |
| TP6 | V33_SW | U5 powers the display, sensor and buffers U6, U13 and U14 from W_VIN |
| TP7 | GND | Common return for both domains and every console |
| TP8 | V5_AO | Regulated 5 V from U3 |
| TP9 | V5_USB | U15 supplies the DevKit and U16 through a Walter reset |
| TP10 | HUB_VBUS | U16 output to the self-powered hub. Off at cold start |
| TP11 | V12_SAFE | Protected input to U3 and U15 after D1 |

**Budget both converters together.** At 11.6 V after D1, assume 85% conversion efficiency, 1.30 A on U3 and 0.60 A on U15. The estimated input current is 5 × 1.90 / (11.6 × 0.85) ≈ 0.96 A before indicator and idle losses. These are planning loads. Running both converters at full rating would require about 1.52 A, above F1’s room-temperature 1.5 A hold rating. Keep the hub on its own supply. Check F1 hot derating, LTE peaks, inrush and dropouts together before approving the input stage.

**Unplug Walter and DevKit service USB cables during normal use and cold-restart testing.** [Walter §5.1](https://quickspot.io/datasheet/walter_datasheet.pdf#page=8) ties VIN directly to USB VBUS. D3 isolates the carrier upstream of Walter. USB power can still sustain Walter and U5. Start with a current-limited supply and dummy load. Verify the 5.5 V absolute maximum at TP4 during hot plug and release, measure the actual voltage minimum during LTE bursts and confirm the module fully discharges before restart. Check each [MCP1700](https://www.microchip.com/en-us/product/mcp1700) against measured load, temperature and dropout. See the [timing calculations and fault tests](../docs/watchdog.md).

### Power indicators

The six onboard debug LEDs are wired from their respective rails through individual resistors to ground. They draw no GPIO current and work without firmware. Place them in two labeled groups visible during bench service. The added 0805 parts cost an estimated $0.99 per build, included in the BOM above.

| LED | Marking | Supply | Resistor | Approximate LED current |
| --- | --- | --- | --- | ---: |
| D18 green | IN | V12_SAFE after F1 and D1 | R39 10 kΩ | 0.96 mA |
| D19 green | 5V | V5_AO at TP8 | R40 4.7 kΩ | 0.64 mA |
| D20 green | 3V3 | V33_AO at TP5 | R41 1 kΩ | 1.30 mA |
| D21 amber | SW | SW_5V at TP3, before D3 | R42 4.7 kΩ | 0.64 mA |
| D22 amber | VIN | W_VIN at TP4, after D3 | R43 4.7 kΩ | 0.55 mA |
| D23 amber | AUX | V33_SW at TP6 | R44 1 kΩ | 1.30 mA |

Estimates assume a 2 V LED drop, about 11.6 V past D1 and 4.6 V past D3. Use high-efficiency, low-forward-voltage LEDs and verify brightness on the bench. These are presence indicators. They cannot certify voltage tolerance or prove a rail reached zero. Keep R4 as a dedicated bleed.

With DC present and service USB unplugged, all six should light during normal operation. A watchdog cycle should leave all three greens on, drop D21 first and extinguish D22 and D23 as the downstream supply decays. If D21 goes out but D22 or D23 stays lit, check for USB power or signal backfeed. Scope TP3, TP4 and TP6 with the LEDs fitted before signing off on the cold restart.

### Walter and the power boundary

Looking down at the [Walter module](https://quickspot.io/datasheet/walter_datasheet.pdf#page=10) with USB at the top, J2 runs from Walter 1 to 14 on the left. J3 runs from Walter 28 to 15 on the right. Both socket pad 1 marks face USB. The pitch is 2.54 mm, with 17.78 mm between rows. Reserve access from the antenna end for the [underside SIM and base hatch](../docs/sim-access.md). Check the real module before committing those footprints. Keep Walter IO0 and 3V3 OUT disconnected. Walter and the OLED are removable modules priced separately from their sockets.

| Function | Walter GPIO | Interface |
| --- | --- | --- |
| Clock, MOSI, MISO, select | 12, 11, 13, 10 | SPI through U6 group 1, enabled low on IO15 |
| Data ready | 7 | AVR PD0 high turns Q1 on and pulls IRQ_N low |
| Programmer TX, RX | 17, 18 | U6 group 2 enabled low on IO16, R19 limits TX contention |
| Heartbeat and VIN ADC | 38, 1 | WDI and the 100 kΩ / 82 kΩ divided module rail |
| SDA, SCL | 8, 9 | J9 OLED, TMP75B and U12 through Q2 and Q3 |
| Walter TX, RX to USB host | 43, 44 | J2.3 and J2.2 via U13 and U14. Normal data and ROM programming |
| UART_N | 4 | J3.14 enables the two UART buffers when low |
| Page, locator, application heartbeat | 6, 5, 2 | SW2, D17, D16 |
| Console activity 1–4 | 39, 40, 41, 42 | D12–D15, reclaim JTAG pins in firmware |

Both U6 buffer groups default disabled. Initialize SPI mode and deassert select before bringing LINK_N low. For remote UPDI, release the SPI group, set UART TX idle high, then enable the programming group. Check echo and bus contention at the desired rate. For local programming, keep PROG_N high and use J4 in order of 3.3 V reference, data and ground. Supply the target from J1. Do not inject programmer power or high-voltage UPDI.

[U6 supports partial power-down](https://www.ti.com/lit/ds/symlink/sn74lvc244a.pdf). Verify disabled outputs and leakage through both ramps, especially MISO and UPDI. The MOSFET on the interrupt line keeps the pull-up on the switched side. Test the loss of Walter power with the AVR actively logging.

### Capture and consoles

Use the [AVR DA PORTMUX tables](https://ww1.microchip.com/downloads/en/DeviceDoc/AVR128DA28-32-48-64-Data-Sheet-40002183C.pdf#page=153). SPI0 is a client on PA4–PA7. SPI1 ALT1 uses PC4–PC7 for [23AA04M SRAM](https://www.microchip.com/en-us/product/23aa04m). Operate it in ordinary SPI mode and use PC7 as GPIO select. The initial clock is internal. Leave PF0 and PF1 available for an optional crystal.

| Port | TX and RX | USART route | RS-232 pair | Jack |
| --- | --- | --- | --- | --- |
| 1 | PA0, PA1 | 0 default | U9 channel 1 | J5 |
| 2 | PC0, PC1 | 1 default | U9 channel 2 | J6 |
| 3 | PF4, PF5 | 2 ALT1 | U10 channel 1 | J7 |
| 4 | PB0, PB1 | 3 default | U10 channel 2 | J8 |

**Mark every jack SERIAL.** On J5 through J8, BaudGuard receives on pin 3 and transmits on pin 6. Pins 4 and 5 and the shield share ground. Pins 1, 2, 7 and 8 are open. U9 and U10 are both [TRS3232E](https://www.ti.com/lit/ds/symlink/trs3232e.pdf) dual transceivers. Each RS-232 line connects directly to its jack with a protection diode to ground. There is no Ethernet, PoE or galvanic isolation.

Use a straight-through cable when the target transmits on 3, receives on 6 and has compatible ground wiring. Trace the actual cable and check the [target console documentation](https://www.cisco.com/c/en/us/support/docs/routers/7000-series-routers/12223-14.html). If TX and RX need crossing, add a null-modem adapter at the equipment. Check the ground and handshake connections separately on RJ45 to DE-9 leads. Verify idle polarity, ground voltage, ESD protection and cable loading. Test with flow control off.

### Optional USB assembly

For both builds populate the same Rev A4 carrier, including U12, U13–U16, J10/J11 sockets and the sense resistors. For serial only, leave the sockets empty and J12 unused. To add USB later, remove all power before installing the prepared DevKit and self-powered hub. Commission USB as expected before the first functional test.

The [DevKit rail](https://dl.espressif.com/dl/schematics/SCH_ESP32-S3-DevKitC-1_V1.1_20220413.pdf#page=2) at J10.1 feeds P0 through R69 (1 kΩ). R67 (10 kΩ) pulls P0 low with the socket empty. At nominal 3.3 V this yields 3.0 V at P0, above the [TCA9534 input threshold](https://www.ti.com/lit/ds/symlink/tca9534.pdf#page=5) of 0.7 × VCC. Verify margins and power sequencing on both ramps. P0 measures a logic level. It cannot distinguish an empty socket from a dead regulator, or prove that firmware is running. A3 had no sense connection and cannot use this test unmodified.

R70 (10 kΩ) holds J11.2 and the [U14 buffer input](https://www.ti.com/lit/ds/symlink/sn74lvc1g125.pdf#page=10) low when the DevKit is missing. Leave IO4 high to isolate the link and let R55 keep Walter RX idle high. Check for backfeed at J10.1 and J11.3 on loss of the DevKit supply with UART enabled. The sense circuit provides telemetry. Verify electrical isolation separately on the bench.

### USB control expander

U12 is a [TCA9534PWR](https://www.ti.com/lit/ds/symlink/tca9534.pdf) at 7-bit address **0x20**. A0, A1 and A2 are grounded. Use the plain TCA9534 variant. Q2 and Q3 connect switched SCL and SDA to the always-on segment. Their sources and gates face the switched side, with the gates on V33_SW. Each segment has its own 4.7 kΩ pull-ups. Check the OLED for extra pull-ups and measure low levels and rise times at 100 kHz. Recover a stuck bus before issuing commands. Bound retries so failed I²C does not stall AVR capture.

| Bit | Signal | Function |
| --- | --- | --- |
| P0 | KIT_PWR input | High when the optional DevKit rail is present. R67 pulls low with an empty socket |
| P1 | Spare input | R68 pulls low |
| P2 | BOOT_REQ | High turns on Q4 to pull DevKit GPIO0 low |
| P3 | RESET_REQ | High turns on Q5 to pull DevKit EN low and holds the USB CPU in reset |
| P4 | BUS_ON | High enables upstream VBUS through U16 |
| P5 | FAULT_N input | Normal when high. Poll for a low fault from U16 |
| P6, P7 | Spare inputs | R49 and R50 pull low |

At **cold start**, U12 pins are inputs and its output register defaults to all ones. Write 0x00 to output register 1 **before** writing 0xE3 to direction register 3. Only P2, P3 and P4 are outputs. Leave polarity register 2 at zero. Verify the writes. Poll P5 using register 0. Serialize writes to register 1 and mask updates to the three outputs.

On a **Walter-only restart**, read the retained configuration and output latch before writing. Check the USB controller's state and recover any interrupted update before resuming traffic. Do not apply the cold-start sequence to a running expander.

### USB host and recovery link

Fit the [official ESP32-S3-DevKitC-1 v1.1](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html) in J10 and J11. Both pad 1 marks face the antenna. The left strip mates with DevKit J1 and the right with J3, each 22 positions at 2.54 mm pitch and 22.86 mm between rows. Check stacking height and antenna clearance. Feed 5 V only through J10.21. KIT_3V3 supplies R54 and the [P0 sense circuit](#optional-usb-assembly).

**Prepare the DevKit before insertion.** On [Espressif schematic v1.1, page 2](https://dl.espressif.com/dl/schematics/SCH_ESP32-S3-DevKitC-1_V1.1_20220413.pdf#page=2), trace CP2102N TXD to U0RXD and open the zero-ohm link **R7 on the DevKit**. Leave carrier R7 in place. Confirm continuity from J11.3 to GPIO44 and isolation from the bridge output. This disables flashing via the onboard USB-UART bridge until the link is restored. Leave R9 fitted. Keep both onboard USB connectors empty in the carrier. Remove the module for local native USB service. Do not apply this rework blindly to clones.

Walter TX0 goes through U13 and R57 to J11.3. J11.2 returns through U14 and R58 to Walter RX0. These [partial power-down buffers](https://www.ti.com/lit/ds/symlink/sn74lvc1g125.pdf) run on V33_SW. R53 holds IO4 high during reset. Require a stable high on P0, disable UART0 debug output and bring TX idle high before pulling IO4 low. Use a framed link for console traffic and suspend it for [ROM recovery](../docs/recovery.md#usb-controller-recovery). The AVR programmer and LTE modem have separate wiring.

GPIO20 is D+ and GPIO19 is D−. Start with 22 Ω series resistors by the sockets, route the pair together over uninterrupted ground at 90 Ω differential and place [D26](https://www.st.com/resource/en/datasheet/usblc6-2.pdf) beside J12. Check the unused onboard connector stub and signal quality on actual hardware.

[U15](https://www.tracopower.com/sites/default/files/products/datasheets/tsr1_datasheet.pdf) supplies 5 V at 1 A separately from U3. [U16](https://www.ti.com/lit/ds/symlink/tps2552.pdf) limits J12 VBUS to about 266 mA nominal with R61 at 100 kΩ. C46 provides bulk storage and R62 discharges it. Require a self-powered hub drawing at most 100 mA upstream with its adapter attached. Connect J12 to the hub's upstream port. Power the hub with its own adapter on the same UPS. Check for reverse feed on VBUS and data in every power combination. Dropping P4 disconnects upstream VBUS and cannot guarantee a power cycle of downstream devices.

The [four-port hub](https://plugable.com/products/usb2-hub4bc/) is a cost and fit candidate. The [ESP-IDF host stack](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/peripherals/usb_host.html) has eight channels on the S3. Four serial interfaces with bulk IN and OUT already need eight endpoints before the hub and control transfers. Plan for one selected USB console initially. Measure enumeration, simultaneous claims and reconnection by physical port with the actual adapters before advertising concurrency. Limit supported classes to serial devices. Keep Wi-Fi and Bluetooth disabled on both ESPs. Walter uses its separate cellular modem.

### Panel and mechanical fit

J9 expects ground, 3.3 V, SCL and SDA. Verify the [display module](https://electropeak.com/0-96-inch-i2c-oled-display-module-ssd1306) before plugging it in. Account for parallel pull-ups. Use a short harness if needed for the front panel. Mount the [TMP75B](https://www.ti.com/lit/ds/symlink/tmp75b.pdf) near a vent, address 0x48. Check the button actuators and light pipes against the panel. The [case concept](../docs/images/baudguard-1u.png) is illustrative. Check [clearances and antenna placement](../docs/hardware.md#mechanical-constraints) before selecting ears or printing.

## Check and render

From the repository root, use Python 3, KiCad 9 with its standard libraries and Poppler tools (`pdftocairo`, `pdfinfo` and `pdftoppm`) for print copies and previews.

```sh
python3 hardware/check.py
python3 hardware/check.py --render
```

The first command reports the serial-only subtotal after Modules and the full electronics subtotal after USB option. It runs ERC, checks critical physical pin paths in the exported XML and reconciles references, values, population, footprints and extended prices against the CSV. The second repeats the checks, renders both PDF sizes, verifies every page and refreshes the README previews. The editable KiCad sheets are the design source. Update the price summary when the BOM changes. These checks cannot validate symbol pinouts against silicon, mechanical fit, component tolerances or operation on a bench.
