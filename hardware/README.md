# BaudGuard A1 carrier

[Open the schematic PDF](BaudGuard.pdf) · [KiCad project](BaudGuard.kicad_pro) · [Priced parts list](BOM.csv)

A1 retains the A0 connections and adds six independent power indicators. No PCB layout, mechanical fit test, firmware or bench results exist yet. All seven sheets are editable and use ANSI B paper (17 × 11 inches, landscape). Follow wires within each sheet and use the sheet pins on page 1 to trace signals between sheets. Supply and ground symbols connect across the hierarchy. Keep the project, symbol library, library table and child sheets together. The symbols use the project-local BG library and the footprints use the KiCad 9 libraries.

## One-unit cost model

USD planning snapshot, 14 December 2026. The [CSV](BOM.csv) includes order codes or generic specifications, quantities, reference designators, footprints, price basis and links. Supplier amounts use single-unit pricing multiplied by fitted count, with no assumed reel discount. Catalogue listings can be cached, unavailable or from a marketplace seller. Recheck stock, minimums, delivery costs and packaging before ordering, especially U2, U6 and the port suppressors.

| Add in order | Increment | Running total |
| --- | ---: | ---: |
| Carrier parts including sockets, four jacks and U8 | $51.89 | $51.89 |
| [Walter SoM](https://www.crowdsupply.com/dptechnics/walter/) | $77.00 | $128.89 |
| [LTE antenna allowance based on Taoglas pricing](https://www.digikey.com/en/products/detail/taoglas-limited/fxub63-07-0150c/4965532) | $7.67 | $136.56 |
| OLED module estimate | $6.00 | **$142.56** |
| Bare PCB allowance for one board in a small batch | $10.00 | $152.56 |
| Printed case, fasteners, feet and harness | $9.00 | **$161.56** |
| [New 12 V supply](https://www.digikey.com/en/products/detail/mean-well-usa-inc/GST25A12-P1J/7703648) and cord | $18.30 | **$179.86** |
| Optional pair of extended metal rack ears and hardware | $20.00 | **$199.86** |

Of the $142.56 electronics subtotal, $128.05 is based on listings and $14.51 is estimated. The fabrication, print and rack amounts are provisional. Exclude Y1, C22 and C23 marked DNP, meaning do not populate. TP1–TP8 are exposed copper pads. The total excludes tax, shipping, an existing shelf, console cables, SIM and service, labor, tools and compliance work. A reused supply saves $18.30 if it meets the input specification.

The original $150 target still works for a bench experiment using borrowed hardware. For the full four-port shelf unit, a reused adapter and display still leave $5.56 to trim. Validate one port before spending money on rack hardware.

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
| TP6 | V33_SW | U5 powers the display, temperature sensor and buffer from W_VIN |
| TP7 | GND | Common return for both domains and every console |
| TP8 | V5_AO | Regulated 5 V from U3 |

**Keep powered USB disconnected during normal use and cold-restart testing.** [Walter §5.1](https://quickspot.io/datasheet/walter_datasheet.pdf#page=8) ties VIN directly to USB VBUS. D3 isolates the carrier upstream of Walter. USB power can still sustain Walter and U5. Start with a current-limited supply and dummy load. Verify the 5.5 V absolute maximum at TP4 during hot plug and release, measure the actual voltage minimum during LTE bursts and confirm the module fully discharges before restart. Check each [MCP1700](https://www.microchip.com/en-us/product/mcp1700) against measured load, temperature and dropout. See the [timing calculations and fault tests](../docs/watchdog.md).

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

With DC present and USB unplugged, all six should light during normal operation. A watchdog cycle should leave all three greens on, drop D21 first and extinguish D22 and D23 as the downstream supply decays. If D21 goes out but D22 or D23 stays lit, check for USB power or signal backfeed. Scope TP3, TP4 and TP6 with the LEDs fitted before signing off on the cold restart.

### Walter and the power boundary

Looking down at the [Walter module](https://quickspot.io/datasheet/walter_datasheet.pdf#page=10) with USB at the top, J2 runs from Walter 1 to 14 on the left. J3 runs from Walter 28 to 15 on the right. Both socket pad 1 marks face USB. The pitch is 2.54 mm, with 17.78 mm between rows. Reserve access from the antenna end for the [underside SIM and base hatch](../docs/sim-access.md). Check the real module before committing those footprints. Keep IO0 and 3V3 OUT disconnected. Walter and the OLED are removable modules priced separately from their sockets.

| Function | Walter GPIO | Interface |
| --- | --- | --- |
| Clock, MOSI, MISO, select | 12, 11, 13, 10 | SPI through U6 group 1, enabled low on IO15 |
| Data ready | 7 | AVR PD0 high turns Q1 on and pulls IRQ_N low |
| Programmer TX, RX | 17, 18 | U6 group 2 enabled low on IO16, R19 limits TX contention |
| Heartbeat and VIN ADC | 38, 1 | WDI and the 100 kΩ / 82 kΩ divided module rail |
| SDA, SCL | 8, 9 | J9 OLED and TMP75B |
| Page, locator, application heartbeat | 6, 5, 2 | SW2, D17, D16 |
| Console activity 1–4 | 39, 40, 41, 42 | D12–D15, reclaim JTAG pins in firmware |

Both buffer groups default disabled. Initialize SPI mode and deassert select before bringing LINK_N low. For remote UPDI, release the SPI group, set UART TX idle high, then enable the programming group. Check echo and bus contention at the desired rate. For local programming, keep PROG_N high and use J4 in order of 3.3 V reference, data and ground. Supply the target from J1. Do not inject programmer power or high-voltage UPDI.

[U6 supports partial power-down](https://www.ti.com/lit/ds/symlink/sn74lvc244a.pdf). Verify disabled outputs and leakage through both ramps, especially MISO and UPDI. The MOSFET on the interrupt line keeps the pull-up on the switched side. Test the loss of Walter power with the AVR actively logging.

### Capture and consoles

Use the [AVR DA PORTMUX tables](https://ww1.microchip.com/downloads/en/DeviceDoc/AVR128DA28-32-48-64-Data-Sheet-40002183C.pdf#page=153). SPI0 is a client on PA4–PA7. SPI1 ALT1 uses PC4–PC7 for [23AA04M SRAM](https://www.microchip.com/en-us/product/23aa04m). Operate it in ordinary SPI mode and use PC7 as GPIO select. The initial clock is internal. Leave PF0 and PF1 available for an optional crystal.

| Port | TX and RX | USART route | RS-232 pair | Jack |
| --- | --- | --- | --- | --- |
| 1 | PA0, PA1 | 0 default | U9 channel 1 | J5 |
| 2 | PC0, PC1 | 1 default | U9 channel 2 | J6 |
| 3 | PF4, PF5 | 2 ALT1 | U10 channel 1 | J7 |
| 4 | PB0, PB1 | 3 default | U10 channel 2 | J8 |

**Mark every jack SERIAL.** From BaudGuard, pin 3 is RX, 6 is TX, 4 and 5 are ground and 1, 2, 7 and 8 are open. The mating target must transmit on 3 and receive on 6 for a straight-through lead. Check against the [target console documentation](https://www.cisco.com/c/en/us/support/docs/routers/7000-series-routers/12223-14.html) and confirm with one known device. Test with flow control off. The [TRS3232E](https://www.ti.com/lit/ds/symlink/trs3232e.pdf) ports share ground and shield connections. Verify idle polarity, ground voltage, ESD protection and cable loading before connecting rack equipment. No Ethernet, PoE or galvanic isolation.

### Panel and mechanical fit

J9 expects ground, 3.3 V, SCL and SDA. Verify the [display module](https://electropeak.com/0-96-inch-i2c-oled-display-module-ssd1306) before plugging it in. Account for parallel pull-ups. Use a short harness if needed for the front panel. Mount the [TMP75B](https://www.ti.com/lit/ds/symlink/tmp75b.pdf) near a vent, address 0x48. Check the button actuators and light pipes against the panel. The [case concept](../docs/images/baudguard-1u.png) is illustrative. Check [clearances and antenna placement](../docs/hardware.md#mechanical-constraints) before selecting ears or printing.

## Check and render

From the repository root, use Python 3, KiCad 9 with its standard libraries and Poppler for PNG export.

```sh
python3 hardware/check.py
python3 hardware/check.py --render
```

The first command runs ERC, checks critical physical pin paths in the exported XML and reconciles references, values, population, footprints and extended prices against the CSV. The second repeats the checks and refreshes the PDF and README previews. The editable KiCad sheets are the design source. Update the price summary when the BOM changes. These checks cannot validate symbol pinouts against silicon, mechanical fit, component tolerances or operation on a bench.
