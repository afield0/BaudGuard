# Carrier and enclosure

The [A6 electrical design](../hardware/README.md) records the current wiring, [priced BOM](../hardware/BOM.csv) and revision-specific checks.

## Candidate parts

| Function | First choice | Prototype checks |
| --- | --- | --- |
| Cellular and application CPU | Socketed [DPTechnics Walter](https://quickspot.io/datasheet/walter_datasheet.pdf), ESP32-S3 and Sequans GM02SP LTE-M | Start with P000000100, 16 MiB flash and 2 MiB PSRAM. Request a quote for P000000118 with 8 MiB PSRAM. Verify GPIO availability on both memory variants and test the intended SIM at a rack site. |
| Serial processor | [AVR128DA48-I/PT](https://www.microchip.com/en-us/product/AVR128DA48), TQFP-48, 16 KiB SRAM | Check PORTMUX assignments for four TX/RX pairs, SPI client to Walter, SPI controller for SRAM, interrupt, UPDI, clock and spare pins together. |
| Line drivers | Two TI [TRS3232E](https://www.ti.com/product/TRS3232E) dual transceivers | Four TX/RX pairs at 3.3 V logic. Use the selected part’s charge-pump capacitor values. Add connector-side protection and check grounding across rack equipment. |
| [Optional USB host](../hardware/README.md#optional-usb-assembly) | Socketed Pico 2, Waveshare USB-HUB-4U and direct OTG cable | Check [UART isolation, socket dimensions, power and host capacity](../hardware/README.md#usb-host-and-recovery-link). |
| [Management Ethernet](../hardware/README.md#management-ethernet) | WIZ850io on J15/J16, switched 3.3 V, second Walter SPI bus | Check the header stack, plug clearance, TP13 and polling under simultaneous serial load. |
| Walter I²C | TCA9534 at 0x20, [TMP75B](https://www.ti.com/product/TMP75B) SOIC-8 and SSD1306 128 × 64 OLED | Confirm 3.3 V pull-ups and address straps. Check the display module’s onboard pull-ups. |
| Power | One 12 V adapter, main and [switched USB](../hardware/README.md#shared-usb-power) 5 V converters, independent 3.3 V regulators | Walter alone specifies a 1 A peak at 5 V. Measure LTE transients with display and all ports active. Do not assume Walter’s auxiliary rail powers the whole carrier. Prevent USB backfeed. |

Use the [Walter cold-restart circuit](watchdog.md) for the power split. IO38 provides the heartbeat. Keep the AVR, serial SRAM and line drivers on the always-on side so they can capture traffic while Walter is off.

Prefer readily available, hand-solderable devices and avoid MAX-family dependencies unless justified by supply history. The familiar RS-232 transceiver family is acceptable. The proposed TI part runs on the carrier’s 3.3 V rail. Do not substitute a [5 V MAX232](https://www.ti.com/product/MAX232) directly. Recheck pinout, capacitor values, logic levels and footprint for any alternate.

## Interfaces

- Reserve ETH for optional management access. Default to power off. Use LTE for the cloud connection. No PoE. Walter’s integrated Wi-Fi stays disabled, including during provisioning and recovery. USB exposes no network interface. See the [network boundary](recovery.md#network-boundary).
- Walter owns RUN and FIND, display rendering, temperature sampling, page selection, network sessions, extended history and updates. The [power LEDs](../hardware/README.md#power-indicators) and manual cycle button operate independently. Use a display module with onboard reset and 3.3 V I²C. Walter UART0 is dedicated to the USB host. Keep the LTE UART dedicated. IO17 and IO18 serve either AVR UPDI through U6 or Pico SWD through U13. Keep both gates closed until firmware selects the target. Avoid sharing boot messages with customer ports.
- AVR firmware is limited to UART configuration, RX/TX, buffering and the host interface for these functions. Return per-port byte, overrun and drop counters to Walter. Use SPI with Walter as controller, AVR as client and a data-ready line. Define port, length, sequence, error flags and integrity check per frame. Limit burst sizes so one busy port cannot starve another.
- Reserve USART0–3 for consoles and USART4 as a spare. A 1 Mbaud interprocessor link is an alternative to SPI if pin routing or AVR SPI service latency proves difficult. The [A6 port table](../hardware/README.md#capture-and-consoles) records the selected routes for testing.
- Target 3-wire RS-232 TX, RX and ground, 9600 through 115200 baud, 8N1, independent speeds and explicit break support. No RTS/CTS, galvanic isolation or Ethernet on these connectors. Mark them **SERIAL**. Verify the A6 pinout against actual switch and firewall cables before publishing an adapter table. Check for unintended break or output during reset.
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

Measure stack headroom under full duplex load. The OLED framebuffer lives on Walter. Keep extended history in Walter PSRAM while it is running.

Reserve capacity per port so that a noisy neighbor cannot erase another port’s history. Prioritize live input and current output over bulk history replay. Keep recent data on overflow and flag the gap with dropped-byte counts. For an armed reboot capture, preserve the beginning in Walter memory and explicitly mark any truncation. Avoid retaining console text in flash by default.

A6 fits a [23AA04M](https://www.microchip.com/en-us/product/23aa04m) on the AVR’s second SPI bus. One 512 KiB chip gives four 128 KiB RX rings, about 11.4 seconds per port at 115200 8N1 before metadata. Revisit population after measuring the capture workload. Record usable payload after framing and bookkeeping. Keep AVR and SRAM powered across Walter resets. Neither RAM tier preserves data through power loss. Budget LTE uplink separately from local capture.

A [MAX14830](https://www.analog.com/en/products/max14830.html) has four UARTs but a leadless package. Two [SC16IS752IPW](https://www.nxp.com/docs/en/data-sheet/SC16IS752_SC16IS762.pdf) chips in TSSOP are the fallback if maintaining AVR firmware costs too much. Their 64-byte RX FIFOs fill in about 5.6 ms at line rate. A 74HC4052 analog mux only captures the selected port.

## Mechanical constraints

Reserve room for the [SIM access window and bottom door](sim-access.md) beyond the last Walter socket pads. The card slides out toward the antenna end.

Use the [A6 panel and space study](BaudGuard-A6-fit.pdf) for the 244 × 155 × 41 mm enclosure. The [original concept](images/baudguard-1u.png) illustrates shelf and rack mounting only. The wider shell adds 34 mm to the previous 210 mm hub proposal to accommodate the module, the DC jack as a divider and cable clearance. Leave the optional external LTE feed on the front. A fitted adhesive antenna needs no bulkhead hole.

### Placement datums

The [KiCad placement](../hardware/BaudGuard.kicad_pcb) uses a 141 × 143 mm outline with its rear left corner at (70, 30) mm on the drawing. For this table use the **carrier corner** as (0, 0) in top view. X increases to the right and Y toward the front. Place that corner 6 mm from the left of the case and 2 mm from the rear. The trial rear panel centers below are measured from the left when facing the cables. Compute them as 244 − 6 − carrier X.

| Rear function | Carrier X (mm) | Rear panel X (mm) | Footprint datum |
| --- | ---: | ---: | --- |
| ETH | 127 | 111 | Center of WIZ850io |
| 12 V | 102 | 136 | J1 centerline |
| S1 | 76 | 162 | J5 centerline |
| S2 | 55 | 183 | J6 centerline |
| S3 | 34 | 204 | J7 centerline |
| S4 | 13 | 225 | J8 centerline |

The [WIZnet v1.1 CAD file](https://docs.wiznet.io/assets/files/wiz850io_sch_v110-ec1c257b62d9727b8fb2f0489c17c87e.zip) gives a 23 × 25 mm PCB. With the connector toward the rear, J15 mates to module J1 on the left, J16 to module J2 on the right. Pin 1 centers sit at (116.84, 6.40) and (137.16, 6.40) mm, 20.32 mm apart. Both rows progress toward the front in 2.54 mm steps. The module jack sits higher than the serial jacks. Measure its socket height, metal shield, latch and projection with the actual parts before cutting the panel. Add support for plug forces. Blank the hole if the option is omitted.

Keep the 86 × 47.8 mm hub in the right bay, with 5 mm nominal lateral separation from the carrier. Verify mounting tabs, upstream cable bend and strain relief. Keep J13 and the 5 V pigtail inside. Check the front actuator at X = 71 mm and the RUN and FIND light pipes at X = 93 and 113 mm from the front left. Use the [placement print](../hardware/BaudGuard-placement.pdf) at actual size. Module outlines and the SIM opening on User.Drawings are guides. The RF clearance on User.Comments is a reminder. Validate the full stacks, service plug access, edge recesses, mounting holes, antenna clearance, copper keepouts and SIM travel before routing. No drill template is released.

For rack mounting, remove the feet and aim for 482.6 mm overall width inside a 44.45 mm rack unit. A centered 244 mm box leaves about 119 mm per side for the ears. Use folded flanges or a spanning metal support to resist cable torque. Check actual hole spacing and loaded deflection. For shelf mounting, include the shelf lip and feet in the height check. The illustration does not define an opening pattern or the size of the OLED window.

Use printed PETG for fit checks, M3 inserts, replaceable panels and rubber feet. Prototype on a commodity rack shelf. Select a real metal ear or shelf hole pattern before fixing side bosses. Test cable strain, heat creep, ventilation and material suitability before shipping.

Keep the LTE antenna accessible outside a metal rack. Validate any bulkhead, cable and antenna combination against Walter’s integration instructions. Even with Wi-Fi disabled, follow the module’s mechanical guidance for its built-in antenna. Prefer board-edge overhang, preserve the full 24.8 × 6 mm keepout and leave 15 mm clear of metal in all directions, including screws, screen and rack ears. See the [Walter mechanical guidance](https://quickspot.io/datasheet/walter_datasheet.pdf#page=12).
