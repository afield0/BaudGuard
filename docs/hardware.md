# Carrier and enclosure

The [A13 electrical design](../hardware/README.md) records the current wiring, [priced BOM](../hardware/BOM.csv) and revision-specific checks.

## Candidate parts

| Function | First choice | Prototype checks |
| --- | --- | --- |
| Cellular and application CPU | Socketed [DPTechnics Walter](https://quickspot.io/datasheet/walter_datasheet.pdf), ESP32-S3 and Sequans GM02SP LTE-M | Start with P000000100, 16 MiB flash and 2 MiB PSRAM. Request a quote for P000000118 with 8 MiB PSRAM. Verify GPIO availability on both memory variants and test the intended SIM at a rack site. |
| Serial processor | [AVR128DA48-I/PT](https://www.microchip.com/en-us/product/AVR128DA48), TQFP-48, 16 KiB SRAM | Check PORTMUX assignments for four TX/RX pairs, SPI client to Walter, SPI controller for SRAM, interrupt, UPDI, clock and spare pins together. |
| Line drivers | Two TI [TRS3232E](https://www.ti.com/product/TRS3232E) dual transceivers | Four TX/RX pairs at 3.3 V logic. Use the selected part’s charge-pump capacitor values. Add connector-side protection and check grounding across rack equipment. |
| [Optional USB host](../hardware/README.md#optional-usb-assembly) | Socketed Pico 2, external Waveshare USB-HUB-4U and direct OTG cable | Check [UART isolation, socket dimensions, power and host capacity](../hardware/README.md#usb-host-and-recovery-link). |
| [Management Ethernet](../hardware/README.md#management-ethernet) | Direct-solder WIZ850io on J15/J16, switched 3.3 V, second Walter SPI bus | Check the header stack, plug clearance, TP13 and polling under simultaneous serial load. |
| Walter I²C | TCA9534 at 0x20, TCA6408A at 0x21 and [TMP75B](https://www.ti.com/product/TMP75B) at 0x48 | Check both 3.3 V bus segments. U22 drives the 5 V LCD in four-bit mode. |
| Power | One regulated 9 V, 3.33 A adapter, protected input, separate system and USB buck converters and [two USB switches](../hardware/README.md#shared-usb-power), independent 3.3 V regulators | Walter alone specifies a 1 A peak at 5 V. Measure LTE transients with display and all ports active. Do not assume Walter’s auxiliary rail powers the whole carrier. Prevent USB backfeed. |

Use the [Walter cold-restart circuit](watchdog.md) for the power split. IO38 provides the heartbeat. Keep the AVR, serial SRAM and line drivers on the always-on side so they can capture traffic while Walter is off.

Prefer readily available, hand-solderable devices and avoid MAX-family dependencies unless justified by supply history. The familiar RS-232 transceiver family is acceptable. The proposed TI part runs on the carrier’s 3.3 V rail. Do not substitute a [5 V MAX232](https://www.ti.com/product/MAX232) directly. Recheck pinout, capacitor values, logic levels and footprint for any alternate.

## Interfaces

- Keep ETH off by default. The same WIZ850io supports two proposed roles, management access or a temporary emergency Internet gateway. Use LTE for the cloud connection. No PoE. Walter’s integrated Wi-Fi stays disabled, including during provisioning and recovery. USB exposes no network interface. See the [network boundary](recovery.md#network-boundary).
- Walter manages the [LCD status and locator](rack.md), temperature sampling, network sessions, extended history and updates. The [power LEDs](../hardware/README.md#power-indicators) and manual cycle button operate independently. Use a display module with onboard reset and 3.3 V I²C. Walter UART0 is dedicated to the USB host. Keep the LTE UART dedicated. IO17 and IO18 serve either AVR UPDI through U6 or Pico SWD through U13. Keep both gates closed until firmware selects the target. Avoid sharing boot messages with customer ports.
- AVR firmware is limited to UART configuration, RX/TX, buffering and the host interface for these functions. Return per-port byte, overrun and drop counters to Walter. Use SPI with Walter as controller, AVR as client and a data-ready line. Define port, length, sequence, error flags and integrity check per frame. Limit burst sizes so one busy port cannot starve another.
- Reserve USART0–3 for consoles and USART4 as a spare. A 1 Mbaud interprocessor link is an alternative to SPI if pin routing or AVR SPI service latency proves difficult. The [A13 port table](../hardware/README.md#capture-and-consoles) records the selected routes for testing.
- Target 3-wire RS-232 TX, RX and ground, 9600 through 115200 baud, 8N1, independent speeds and explicit break support. No RTS/CTS, galvanic isolation or Ethernet on these connectors. Mark them **SERIAL**. Verify the A13 pinout against actual switch and firewall cables before publishing an adapter table. Check for unintended break or output during reset.
- Start with the internal 24 MHz clock. Reserve space for a 32.768 kHz tuning reference and appropriate load parts. Verify error over supply and rack temperatures before deciding whether to populate it.

## Buffer budget

Distinguish a managed device reboot from a Walter reset. During a switch or firewall reboot, Walter normally keeps draining the AVR into PSRAM even when the browser disconnects. Size PSRAM from the complete log in bytes, including any desired pre-reboot context. During a Walter reset, size the AVR buffer from the bytes arriving between successful drains. A long quiet boot can take very little space.

At 115200 8N1, each byte consumes ten bit times. A 2 KiB queue per port buys about 178 ms from empty. The AVR still has to service each hardware receiver promptly. This queue covers short stalls. A full ESP32 reboot can exceed it.

| AVR SRAM use | Bytes |
| --- | ---: |
| Four RX queues at 2048 | 8192 |
| Four TX queues at 512 | 2048 |
| SPI staging | 1024 |
| Remaining for stack, globals and driver state | 5120 |

Measure stack headroom under full duplex load. Walter formats both rows of LCD text. Keep extended history in Walter PSRAM while it is running.

Reserve capacity per port so that a noisy neighbor cannot erase another port’s history. Prioritize live input and current output over bulk history replay. Keep recent data on overflow and flag the gap with dropped-byte counts. For an armed reboot capture, preserve the beginning in Walter memory and explicitly mark any truncation. Avoid retaining console text in flash by default.

A13 fits a [23AA04M](https://www.microchip.com/en-us/product/23aa04m) on the AVR’s second SPI bus. One 512 KiB chip gives four 128 KiB RX rings, about 11.4 seconds per port at 115200 8N1 before metadata. Revisit population after measuring the capture workload. Record usable payload after framing and bookkeeping. Keep AVR and SRAM powered across Walter resets. Neither RAM tier preserves data through power loss. Budget LTE uplink separately from local capture.

A [MAX14830](https://www.analog.com/en/products/max14830.html) has four UARTs but a leadless package. Two [SC16IS752IPW](https://www.nxp.com/docs/en/data-sheet/SC16IS752_SC16IS762.pdf) chips in TSSOP are the fallback if maintaining AVR firmware costs too much. Their 64-byte RX FIFOs fill in about 5.6 ms at line rate. A 74HC4052 analog mux only captures the selected port.

## Mechanical constraints

The enclosure is the **[Hammond 1598BBBK](https://www.hammfg.com/electronics/small-case/plastic/1598)**, black ABS with two removable aluminum end panels. The optional [Waveshare USB-HUB-4U](https://www.waveshare.com/wiki/USB-HUB-4U) mounts separately beside it. The carrier takes 9 V from the 3.33 A adapter and supplies regulated USB power to the hub through J13. A split grip between the rear 9 V input and ETH holds both hub leads. The same front insert accommodates every build.

[Panel and case study](BaudGuard-A13-fit.pdf) · [KiCad board](../hardware/BaudGuard.kicad_pcb) · [Placement print](../hardware/BaudGuard-placement.pdf) · [Copper layers](../hardware/BaudGuard-routing.pdf) · [Hammond drawing](https://www.hammfg.com/files/parts/pdf/1598BBBK.pdf?v=1697661944)

### Carrier and screws

Print the two US Letter drawings at actual size. Compare the 50 mm scale with a ruler. Look down at the component side with the cable jacks at the top. All dimensions are in mm. Use the rear left PCB corner as (0, 0), corresponding to (70, 30) in KiCad. X runs right and Y runs toward the front.

| Feature | A13 nominal geometry |
| --- | --- |
| Shell | 154.50 wide × 179 deep × 35 high. Internal space 145.21 × 168.80 × 30 |
| Carrier | 140.50 × 160.50 × 1.60, centered across the 141.05 maximum width. Leave 0.90 at the rear and 7.40 at the front, measured to the inner panel faces |
| H1–H4 | Four Ø3.51 non-plated holes. X = 23.05 and 117.45, Y = 11.18 and 155.82. Fit four #6 × 1/4 inch PCB screws of the 1598ATS100 type, sold separately |
| Shell screw reliefs | 13 wide U-slots centered at Y = 83.50, with R6.50 ends centered at X = 4.495 and 136.005. Nominal radial gap to Ø11.69 posts is 0.655 |
| Walter opening | X = 41.50–69.50, Y = 84–116, R2. [SIM travel and optional base hatch](sim-access.md) |
| LCD recess | X = 56–112, Y = 147–160.50, R2 inside corners. Up to 20.90 depth from the inner front panel at the center |

The profile and SIM window are part of Edge.Cuts. The board has rule areas around the screws, Walter antenna, modules and hub cable paths. The Ø8 boss circles mark the **underside** supports. Check the top screw heads and driver access with J8 and Ethernet fitted. S4 is the tightest fit. Its nominal body stops 4.695 from H1's axis. Check molded ribs, guide slots and the top bosses in a real case before ordering the [routed prototype](../hardware/README.md#pcb-review).

### Rear connector alignment

Measure the loose 146 × 29 panel from its own left edge when looking at the outside. Rear X = 143.25 minus carrier X. Take heights from the panel bottom. The trial stack assumes a centered panel 1.65 thick as drawn, a 5.25 boss and a 1.60 board. The carrier top is 6.35 above the panel bottom. Measure the supplied blanks and hardware before machining.

| Rear label | Carrier X | Panel X | Nominal center height | Footprint datum |
| --- | ---: | ---: | ---: | --- |
| 9 V DC, 3.33 A | 130.50 | 12.75 | 12.85 | J1 pin 1 at Y = 11.15 |
| HUB 5V | 121.75 | 21.50 | 18.75 | J13 lead limited by U15, nearest the DC input |
| HUB USB | 115.75 | 27.50 | 18.75 | Pico OTG lead, nearest ETH |
| ETH | 100.50 | 42.75 | 17.30 | J15/J16 pin 1 at Y = 6.40 |
| S1 | 78.00 | 65.25 | 13.08 | J5 pin 1 at Y = 5.06 |
| S2 | 57.75 | 85.50 | 13.08 | J6 |
| S3 | 37.50 | 105.75 | 13.08 | J7 |
| S4 | 10.10 | 133.15 | 13.08 | J8 |

[Amphenol's panel drawing, page 3](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/2089/PCN-C1298-Generic-RJHSE-538X.pdf#page=3) places the inside panel face 2.04 behind the nose of each serial jack. Check that the springs compress, latches release and plug boots clear the panel. The [PJ-102AH](https://www.sameskydevices.com/product/resource/pj-102ah.pdf#page=2) front is nominally flush with the outside. Fit a trial rear plate before cutting the aluminum. Distinguish ETH clearly from S1–S4 and blank ETH when omitted.

Solder the [WIZ850io](https://media.soselectronic.com/KatList/Wiznet/WIZ850io.pdf#page=10) directly through J15 and J16, with the jack toward the rear. The 23 × 25 board starts at X = 89, Y = 0. Its jack projects 2.70 beyond the board. Module J1 pin 1 lands at (90.34, 6.40) and J2 pin 1 at (110.66, 6.40). Check the module revision against [WIZnet CAD](https://docs.wiznet.io/assets/files/wiz850io_sch_v110-ec1c257b62d9727b8fb2f0489c17c87e.zip).

The lid is 23.15 above the carrier. The 2.54 header spacer, 1.60 module PCB, 13.61 jack and 2.00 tab total 19.75, leaving 3.40 nominal. Standard socket strips would consume this margin. Check the underside solder joints before seating the module. Trim long leads below the carrier, inspect the 5.25 under-board gap and support the jack against insertion loads. Verify Walter, the sockets, cable overmolds and electrolytics against the installed lid as well.

### Removable front

Front X = carrier X + 2.75, measured on the loose panel. The visible area is about 142.50 × 26.60. Use the panel edge thickness from the sample for a printed insert. Leave the surface beside the LCD solid. The shelf bezel must keep the full display visible.

| Feature | Panel X | Assembly |
| --- | ---: | --- |
| LTE | 14.75 | Optional approved bulkhead. Omit for an adhesive antenna |
| Newhaven LCD | 86.75 | Center the 36 × 10 trial window 16.50 above the bottom. Center the module at carrier X = 84 |

Mount the [NHD-02161Z-FSY-YBW-C](https://newhavendisplay.com/content/specs/NHD-02161Z-FSY-YBW-C.pdf#page=4) to a printed cradle on the loose panel. Allow for a 53 ± 0.5 × 20 ± 0.5 body, 8.5 maximum depth and four Ø2.5 holes on a 48 × 15 grid. Support the module at the mounting tabs. Keep pressure off the glass. Check the opening against the active 34.1 × 7.4 area and the shelf bezel.

With power disconnected, fold the attached 52 ± 2 long, 17 wide flex toward the rear through the recess. J9 is at (84, 125.90) on the underside with its mouth facing front. The nominal stack leaves 5.25 − 2.56 = 2.69 below the connector. Insert the stiffened end straight, exposed pads toward the case floor, and close the latch before seating the carrier on its bosses. Leave a smooth bend in the recess. Check the actual flex reach, side clearance, contact order and slack with the lid and panel installed. Keep the flex clear of solder joints and edges. Do a continuity check against the [J9 table](../hardware/README.md#panel-and-mechanical-fit) on a sample first.

### Rear hub leads

The [fit drawing](BaudGuard-A13-fit.pdf) shows a **12 × 8 mm split grip** centered at X = 24.50 on the rear panel. Its two cable centers are 6 mm apart. Treat these as trial dimensions. Measure the jackets, boots and retention hardware before making the panel. The WIZ850io board ends at carrier X = 112 and the DC jack body begins at 126. Within that 14 mm gap the grip spans 112.75–124.75. Limit its inward projection to 5 mm from the inside face so it ends at Y = 4.10 ahead of H2.

1. Use a removable top key in the rear insert so the terminated cables can drop in from the edge. Restore the panel lip with the key and secure both jackets independently. Keep the grip edges smooth. Omit the opening when USB is absent.
2. Install the carrier screws before fitting the leads. At H2 the jacket centers are 12.40 above the PCB. With Ø4 jackets and a 3 mm screw head, nominal gaps are 7.40 above the head and 3.50 below the lid boss. Check sag, compression and screw access with the actual parts. Release and lift the leads before servicing H2.
3. The [Pico 2](https://datasheets.raspberrypi.com/pico/pico-2-datasheet.pdf#page=8) faces the rear. J10 is on the left, J11 on the right and DEBUG at the front end of the module. Its USB end is 94.90 from the panel's inner face. The OTG overmold has a 13.5 × 34 reserve at X = 109–122.50, Y = 59–93. Use a flexible pigtail long enough to keep the USB-A connection outside the case.
4. J13 faces the rear with pin 1 (+5 V) on the right in top view. Dress the pair from X = 131 toward X = 121.75 alongside the OTG cable. Keep it clear of U3 and the hot input parts. The [U15 hub switch](../hardware/README.md#shared-usb-power) sits at X = 105, Y = 78.50. Check the OTG plug against C54 and the routed cable against C53. On Ethernet builds check underside capacitor clearance beneath J16. Allow for the underside parts near U20 and U21. Check the height of the upright Murata module above its soldered leads and the lateral clearance between U21 and the OTG plug.

Secure the 86 × 47.8 × 27.6 hub beside the case with its four ports accessible. Attach the A-to-B lead to its upstream USB-B socket and the switched J13 pigtail to the DC jack. Leave the hub adapter unplugged. Verify the [USB power budget and discharge tests](../hardware/README.md#shared-usb-power). For a rack installation, use a low-profile no-lip 1U shelf without feet. Check the shelf and retention hardware within 44.45 mm. Allow a service loop at the rear and measure voltage at the hub with the final cable length. The shelf supports both units. Leave the SIM accessible by sliding the case out.

Keep the LTE antenna accessible outside a metal rack. Validate the cable and antenna against [Walter's mechanical guidance](https://quickspot.io/datasheet/walter_datasheet.pdf#page=12). Preserve the 24.8 × 6 antenna region and 15 mm clearance to surrounding metal including the shelf, wiring and display. Measure the assembled spacing below Walter, especially with shorter sockets. Check LTE reception and temperature with the shell closed.
