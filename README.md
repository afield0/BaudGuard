# BaudGuard

A four-port cellular serial console for recovering remote network equipment when the site’s firewall, switch or Internet connection is down.

![BaudGuard as a compact shelf unit and with extended 19-inch rack ears](docs/images/baudguard-1u.png)

**A1 electrical design · December 2026.** One printed enclosure can sit on a shelf or bolt to removable metal ears for a 19-inch rack. The illustration shows the mounting concept. PCB layout, mechanical fit, firmware and compliance testing are still ahead.

[Seven-sheet PDF](hardware/BaudGuard.pdf) · [KiCad 9 project](hardware/BaudGuard.kicad_pro) · [Priced BOM](hardware/BOM.csv) · [Pin assignments and bring-up](hardware/README.md)

## Prototype budget

| One unit | Estimated USD |
| --- | ---: |
| Electronics including Walter, LTE antenna, OLED and 512 KiB SRAM | $142.56 |
| Shelf unit with bare PCB and printed case, reusing a suitable 12 V supply | $161.56 |
| Shelf unit including a new adapter and cord | $179.86 |
| Rack unit including new power supply, cord and long metal ears | $199.86 |

These are cumulative estimates. The [cost model](hardware/README.md#one-unit-cost-model) separates supplier pricing from allowances. The complete shelf build exceeds the original $150 bench target, so start by validating a single port with borrowed hardware.

## What should happen during an outage?

A firewall restarts while the site is offline. BaudGuard captures the boot output even if nobody is connected. An authorized operator uses a browser to read the recent console history, see whether bytes were lost, and take control of one port. A technician on site can check signal, cloud contact, temperature and port activity without a laptop.

```mermaid
flowchart LR
  browser[Operator browser] <-->|Encrypted session| relay[Cloud relay]
  radio[Walter ESP32-S3 + LTE-M] -->|Outbound via LTE| relay
  radio <-->|SPI + interrupt| avr[AVR128DA48]
  radio -->|UPDI programming| avr
  avr <-->|4 UARTs| drivers[2 dual RS-232 transceivers]
  drivers <-->|4 RJ45 serial ports| rack[Managed equipment]
  avr <-->|SPI| ram[512 KiB serial SRAM]
  radio --> screen[Status display and LEDs]
  temp[Temperature sensor] --> radio
```

The AVR handles the four serial ports and their buffers only. Walter drives the panel LEDs and display, reads temperature and manages the LTE connection. During a Walter reboot the panel stops updating, but an AVR that stays powered can continue collecting bytes until its buffers fill.

**LTE is the only network path.** BaudGuard has no site LAN interface. The four RJ45 jacks carry RS-232 only. USB is for local serial service and programming. If LTE drops, console capture continues within buffer capacity and remote access waits for LTE to return.

Power must survive the failure being diagnosed. Use a UPS-backed supply independent of any outlet BaudGuard might eventually control.

## A1 schematic

Open [BaudGuard.kicad_sch](hardware/BaudGuard.kicad_sch) from the project directory to navigate the hierarchy. The [seven-sheet PDF](hardware/BaudGuard.pdf) is laid out for **11 × 17 inch paper in landscape orientation** (ANSI B). Print at actual size. Junction dots mark connected branches. Crossing wires without a dot are separate nets.

![01 — BaudGuard sheet hierarchy and signal paths](docs/images/sheet-1.png)

### 02 · [DC input and watchdog](hardware/Power.kicad_sch)

The watchdog cycles Walter while the AVR and serial drivers stay powered. [Six hardware LEDs](hardware/README.md#power-indicators) show the protected input, the two always-on supplies and the three switched rails. Disconnect USB VBUS for a cold restart.

![DC input and watchdog schematic](docs/images/sheet-2.png)

### 03 · [Walter sockets](hardware/Walter.kicad_sch)

Two 14-pin sockets carry the removable module. The second row runs from Walter pin 28 down to 15. The [bottom hatch study](docs/sim-access.md) shows a proposed routed window for changing the underside nano-SIM with Walter installed.

![Walter sockets schematic](docs/images/sheet-3.png)

### 04 · [SPI, interrupt and UPDI](hardware/Bridge.kicad_sch)

A switched buffer separates the two power domains. Walter programs the AVR over a dedicated line, leaving all four console UARTs available.

![SPI, interrupt and UPDI schematic](docs/images/sheet-4.png)

### 05 · [AVR and serial memory](hardware/Capture.kicad_sch)

The AVR handles serial traffic and buffering. The external SRAM keeps capturing while Walter restarts, subject to the remaining space.

![AVR and serial memory schematic](docs/images/sheet-5.png)

### 06 · [Four RS-232 ports](hardware/Consoles.kicad_sch)

Each jack carries RX on 3, TX on 6 and common ground on 4 and 5. Check the target pinout before using a straight-through lead.

![Four RS-232 ports schematic](docs/images/sheet-6.png)

### 07 · [Display and sensors](hardware/Panel.kicad_sch)

Walter drives the OLED, heartbeat, locator and activity LEDs. It reads the page button and the TMP75B temperature sensor.

![Display and sensors schematic](docs/images/sheet-7.png)

## Design notebook

- [Carrier and enclosure](docs/hardware.md) covers the candidate parts, port wiring, timing budget and mechanical constraints.
- [Front panel and rack features](docs/rack.md) defines status indicators, temperature sensing and optional hardware.
- [Walter cold restart](docs/watchdog.md) covers the independent heartbeat timer, switched modem power and bench checks.
- [Remote access and recovery](docs/recovery.md) describes trust boundaries, buffering and updating both processors.
- [Prototype and launch gates](docs/validation.md) gives a build sequence, failure tests, pricing assumptions and US compliance questions.

## First decisions

Start with RS-232 and one interactive operator per port. Listen on all four ports concurrently. Optimize for responsive live sessions and capturing a managed device’s reboot, including its earliest boot messages. Continuous line-rate logging on every port is outside the design target. Defer HDMI/KVM, switching power to customer equipment and custom tooling. Use socketed modules, exposed-lead packages and a printable case so the early design can be assembled and repaired by hand.
