# BaudGuard

A cellular console with four RS-232 jacks and an optional USB host for recovering remote network equipment when the site’s firewall, switch or Internet connection is down.

[Bench firmware and wiring](firmware/bench/README.md) · [Management dashboard and enrollment](management/README.md) · [Validation results](docs/validation.md)

## Working bench prototype

The standalone prototype pairs a Walter ESP32-S3 and LTE-M modem with a WIZnet W5500-EVB-Pico2. It runs independently of a laptop once provisioned. The A15 carrier described below is a separate hardware design.

| Component | Responsibilities |
| --- | --- |
| Walter | Direct outbound LTE management connection, radio measurements, IPv4 NAT and Pico programming over SWD |
| Pico 2 | W5500 Ethernet, DHCP or static addressing, LLDP/CDP discovery and up to four USB serial interfaces through one hub |
| Dashboard | Multiple devices, shared browser terminals, persistent adapter names, LTE signal history and separate LTE and gateway traffic charts |

Start with the [bench wiring and power options](firmware/bench/README.md), then [deploy the management service](management/README.md#deployment). Add a device in the dashboard and use Walter’s local USB `setup` command to provision its management host, key, APN and optional operator selection. Gateway forwarding is off by default.

The Pico firmware pins [TinyUSB 0.22.0](https://github.com/hathach/tinyusb/releases/tag/0.22.0). After cloning or pulling, initialize its submodule from the repository root before [building the firmware](firmware/bench/README.md#rebuild-and-service).

```sh
git submodule update --init firmware/bench/third_party/tinyusb
```

The [overnight loopback test](docs/validation.md#overnight-usb-loopback) on the earlier TinyUSB 0.18.0 build recorded 915 successful rounds on each of two FTDI adapters and one CP2102. A fourth adapter returned no data. The Pico watchdog recovered a deliberate halt during a separate test.

## A15 carrier design

![BaudGuard concept on a 1U shelf with a printed bezel and a separate Waveshare hub](docs/images/baudguard-1u-a9.png)

*The shelf concept above shows the earlier A9 faceplate. Use the A15 panel drawing below for the LCD window.*

**Carrier A15 · December 2026.** The carrier is designed for the black **[Hammond 1598BBBK](https://www.hammfg.com/electronics/small-case/plastic/1598)**. Four serial jacks, optional Ethernet and 9 V input face the rear. A USB-A host socket sits above the 9 V jack. The captive 5 V lead for the external Waveshare hub passes through a cable gland between 9 V and ETH. The only front openings are the LCD window and an optional LTE antenna connection. The LCD will show status and help locate the unit in a rack.

[Panel and top view · US Letter at 100%](docs/BaudGuard-A15-fit.pdf) · [PCB layout](#pcb-layout) · [KiCad board](hardware/BaudGuard.kicad_pcb) · [Placement PDF](hardware/BaudGuard-placement.pdf) · [Copper layers](hardware/BaudGuard-routing.pdf)

**A15 prototype · pending physical validation.** The 140.5 × 160.5 mm carrier includes four mounting holes, side clearances for the shell screws, a SIM opening and a recess for the LCD and flex. The [four-layer layout](hardware/README.md#pcb-review) passes the KiCad connectivity and clearance checks. Enclosure fit, power delivery and signal timing still need physical validation. Host tests cover USB monitoring and display state. The A15 LCD driver, Ethernet and management integration remain open.

[US Letter PDF · 8½ × 11](hardware/BaudGuard-Letter.pdf) · [Full-size PDF · 11 × 17](hardware/BaudGuard.pdf) · [KiCad 9 project](hardware/BaudGuard.kicad_pro) · [Priced BOM](hardware/BOM.csv) · [Pin assignments and bring-up](hardware/README.md)

## One carrier with independent options

One regulated 9 V, 3.33 A adapter powers the carrier and external hub. For a serial-only unit, omit both USB groups from the BOM. For USB consoles, add a **Raspberry Pi Pico 2**, a **Waveshare USB-HUB-4U** and the [USB power option](hardware/README.md#shared-usb-power). The [WIZ850io option](hardware/README.md#management-ethernet) fits independently of USB. The goal is one Walter image for all assemblies.

The [rear insert](hardware/panel/README.md) holds the USB-A end of the Pico OTG adapter. Plug the hub’s A-to-B cable into it. A separate round cable runs from J13 straight to the hub’s 5.5 × 2.1 mm DC input. The carrier supplies power and routes the UART and programming signals. **USB data stays off the carrier.** Walter can reset the Pico alone or remove power from the Pico and hub together, with LTE and AVR capture still running.

The [USB monitor](firmware/README.md) requests shared power, checks the module’s 3.3 V rail and asks the USB application to identify itself over UART0. An empty serial-only unit reports **USB not detected** without raising an alarm. A unit commissioned with USB or previously seen with a working host raises an alert if it disappears. USB faults leave all four AVR consoles and LTE available when those subsystems are healthy.

## Changes in A15

The optional 32.768 kHz crystal sits beside the AVR oscillator pins. Both [crystal traces](hardware/README.md#crystal-routing) measure **4.78 mm** on top copper with no vias. The [routing around RV1 and U22](docs/images/pcb-a15-lcd.png) uses **0.35 mm** traces on both layers. All signal traces except the two crystal nets use that width, covering **99.8%** of routed signal length. The [routing rules](hardware/README.md#pcb-review) keep at least **0.15 mm** between different nets.

The LCD plugs into [J9 on top of the board](hardware/README.md#panel-and-mechanical-fit). Use **TE 1-84952-6**, with the flex contacts facing down and pin 1 on the left. The A14 socket and reversed pad numbering belong to the previous layout.

### SIM access

The [SIM window](docs/sim-access.md) extends **6 mm farther under Walter** between the socket rows. The 10 mm wide extension lines up with the underside holder. Its shoulders and tip have 2 mm radii. The SIM opening and outer profile carry over from A14.1.

[![Rounded SIM opening between the Walter sockets](docs/images/pcb-a15-sim.png)](docs/images/pcb-a15-sim.png)

## Changes in A14

The [M8 gland and captive power lead](docs/hardware.md#rear-hub-leads) cost **$4.94** together. The USB connection stays removable at the rear. A printed cradle captures a $2.50 OTG adapter. The PCB reserves clearance for the gland without moving any parts or rerouting copper.

**Print the [55 mm test piece](hardware/panel/rear-A14-test.stl) and [retaining shim](hardware/panel/usb-shim.stl) first.** Check the actual socket molding and both plugs together before printing the [full rear panel](hardware/panel/rear-A14.stl). See [assembly and fit checks](hardware/panel/README.md).

### LCD and board outline retained from A13

A [Newhaven NHD-02161Z-FSY-YBW-C](https://newhavendisplay.com/content/specs/NHD-02161Z-FSY-YBW-C.pdf#page=4) mounts directly to the printed front panel. The 16 × 2 transflective LCD and its backlight share one flex cable to J9 on top of the carrier. [U22 and RV1](hardware/README.md#panel-and-mechanical-fit) handle the parallel interface and contrast. Walter controls brightness on IO5.

The carrier is 6.5 mm shorter at the front. It keeps all four case screws and the rear connectors. The [fit study](docs/BaudGuard-A15-fit.pdf) shows the new window and the flex path. Verify the fold with the display and socket in hand before ordering boards.

### Power retained from A12

**Use the [9 V, 3.33 A adapter](https://www.meanwell.com/Upload/PDF/NGE30/NGE30-spec.pdf#page=2) with A12 through A15. Never connect it to a 5 V A11 carrier.** Check the board revision and label the plug and J1. The connectors look alike.

The [protected input](hardware/README.md#power-and-restart) feeds two buck converters. U20 supplies Walter, capture and the watchdog at 5 V. U21 supplies the Pico and Waveshare switches at about 5.11 V. Both converters share the adapter and ground. Test the actual USB ports under load before relying on the extra voltage margin.

[U15](hardware/README.md#shared-usb-power) limits the hub DC lead to about 1 A. U16 separately limits the Pico and upstream VBUS. Walter reads the two fault outputs through P7 and P5. The monitor requests both switches off on a sampled fault and reports `hub_fault`, `vbus_fault` or `hub_vbus_fault`. The [bench checklist](docs/a15-bringup.md) covers current limits, startup, backfeed and fault recovery.

## Prototype budget

| One unit | Estimated USD |
| --- | ---: |
| Serial-only electronics including Walter, antenna, LCD and SRAM | $166.63 |
| Electronics with Pico 2, hub, two switches and cables | $211.18 |
| Electronics with both USB and Ethernet | $238.42 |
| Desktop unit with bare PCB, Hammond case and panel hardware, reusing a suitable 9 V, 3.33 A supply | $271.31 |
| Desktop unit including a new wall adapter | $286.51 |
| Rack unit including new power supply, 1U shelf and restraints | $341.70 |

Both desktop and rack totals include USB and Ethernet. The $7.44 USB adapter, gland and power lead replace a $6 cable allowance in A13. The small-batch PCB allowance remains $10. See the [separate prototype pricing comparison](hardware/README.md#board-size-and-prototype-pricing). Subtract $44.55 to omit USB or $27.24 to omit Ethernet. The [cost model](hardware/README.md#one-unit-cost-model) separates supplier prices from allowances.

## What should happen during an outage?

A firewall restarts while the site is offline. BaudGuard captures the boot output even if nobody is connected. An authorized operator uses a browser to read the recent console history, see whether bytes were lost, and take control of one port. A technician on site can check signal, cloud contact, temperature and port activity without a laptop.

```mermaid
flowchart LR
  browser[Operator browser] <-->|Encrypted session| service[Management service]
  radio[Walter ESP32-S3 + LTE-M] -->|Outbound via LTE| service
  radio <-->|Second SPI bus| eth[Optional WIZ850io Ethernet]
  gpio -->|P1 power and P6 reset| eth
  radio <-->|SPI + interrupt| avr[AVR128DA48]
  radio -->|UPDI programming| avr
  avr <-->|4 UARTs| drivers[2 dual RS-232 transceivers]
  drivers <-->|4 fixed RS-232 ports| rack[Managed equipment]
  radio <-->|UART0 data and switched SWD| host[Optional Pico 2]
  radio <-->|I2C| gpio[TCA9534]
  supply[9 V 3.33 A input] -->|F1 and protected MOSFET pair| dc[VIN_PROT]
  dc -->|U20 system buck| main[V5_AO]
  dc -->|U21 optional buck| usb[USB_5V]
  main -->|Watchdog switch| radio
  main -->|3.3 V always on| avr
  usb --> power[U15 hub switch]
  usb --> limiter[U16 Pico switch]
  gpio -->|P4 enable| power
  gpio -->|P4 enable| limiter
  power -->|J13 via M8 gland| hub[Waveshare USB-HUB-4U]
  power -->|P7 fault| gpio
  limiter -->|VBUS pin 40| host
  limiter -->|P5 fault| gpio
  gpio -->|P2 SWD gate and P3 RUN| host
  host -->|3.3 V sense on P0| gpio
  host <-->|OTG| socket[Rear USB-A]
  socket <-->|A to B| hub
  hub <-->|USB serial| rack
  avr <-->|SPI| ram[512 KiB serial SRAM]
  radio -->|I2C| panel[U22 LCD interface]
  panel -->|Four-bit writes| screen[LCD status and locator]
  radio -->|IO5 PWM via Q12| screen
  temp[Temperature sensor] --> radio
```

The AVR handles the four serial ports and their buffers only. Walter drives the display, reads temperature and manages the LTE connection. During a Walter reboot the panel stops updating, but an AVR that stays powered can continue collecting bytes until its buffers fill.

**LTE remains the cloud uplink.** The optional rear ETH jack defaults off. An operator can use it for [management access](docs/recovery.md#network-boundary) to specific site equipment. J5–J8 stay RS-232 only. If LTE drops, local capture continues within buffer capacity.

### Optional emergency Internet gateway

**Disabled by default.** During an outage, an authorized operator could use the same ETH jack to supply a firewall’s backup WAN with limited IPv4 Internet access over LTE-M. The firewall selects essential traffic. Walter always serves console traffic first and can suspend forwarding entirely. Management access over ETH and gateway mode are mutually exclusive.

This is a [firmware design](docs/recovery.md#emergency-internet-gateway) for the existing A15 Ethernet option. The [bench prototype](firmware/bench/README.md#isolated-lte-gateway-test) forwards IPv4 TCP, UDP and ICMP echo over LTE using Pico Ethernet and Walter NAT. The gateway checkbox persists across reboots and uses the current DHCP or static address with no time or volume limit. The APN is set only over the USB console. A15 Ethernet integration and [console priority under load](docs/validation.md#emergency-gateway-tests) remain open.

Power must survive the failure being diagnosed. Use a UPS-backed supply independent of any outlet BaudGuard might eventually control.

## PCB layout

Viewed from the component side, the rear connectors are at the top and the LCD recess is at the bottom. **Red** shows front copper, **blue** shows back copper, and the dark outlines and labels show the front silkscreen.

[![BaudGuard A15 routing with four rear serial ports, Walter SIM opening, Pico 2 sockets and top-side LCD socket](docs/images/pcb-a15-layout.png)](docs/images/pcb-a15-layout.png)

The [four-layer PDF](hardware/BaudGuard-routing.pdf) shows each layer separately, including the ground and always-on 3.3 V planes. Open the [KiCad board](hardware/BaudGuard.kicad_pcb) to inspect individual nets.

## Schematics · Rev A15

Open [BaudGuard.kicad_sch](hardware/BaudGuard.kicad_sch) from the project directory to navigate the hierarchy. All eleven sheets print in landscape. Use the [US Letter PDF](hardware/BaudGuard-Letter.pdf) for 8½ × 11 inch paper or the [full-size ANSI B PDF](hardware/BaudGuard.pdf) for 11 × 17 inch paper. Select actual size in the print dialog. Junction dots mark connected branches. Crossing wires without a dot are separate nets.

![01 — BaudGuard sheet hierarchy and signal paths](docs/images/sheet-1.png)

### 02 · [DC input and watchdog](hardware/Power.kicad_sch)

U20 supplies the system at 5 V. The watchdog cycles Walter while the AVR and serial drivers stay powered. [Five LEDs on this sheet](hardware/README.md#power-indicators) show the two always-on supplies and the three switched rails. Disconnect service USB cables for a cold restart.

![DC input and watchdog schematic](docs/images/sheet-2.png)

### 03 · [Walter sockets](hardware/Walter.kicad_sch)

Two 14-pin sockets carry the removable module. The second row runs from Walter pin 28 down to 15. The [bottom hatch study](docs/sim-access.md) shows the carrier opening and optional case cutout for changing the underside nano-SIM with Walter installed.

![Walter sockets schematic](docs/images/sheet-3.png)

### 04 · [SPI, interrupt and UPDI](hardware/Bridge.kicad_sch)

A switched buffer separates the two power domains. Walter programs the AVR over a dedicated line, leaving all four console UARTs available.

![SPI, interrupt and UPDI schematic](docs/images/sheet-4.png)

### 05 · [AVR and serial memory](hardware/Capture.kicad_sch)

The AVR handles serial traffic and buffering. The AVR can keep writing to external SRAM while Walter restarts, subject to remaining space.

![AVR and serial memory schematic](docs/images/sheet-5.png)

### 06 · [Four RS-232 ports](hardware/Consoles.kicad_sch)

J5 through J8 all receive on pin 3, transmit on pin 6 and use pins 4 and 5 for ground. Check the cable and target pinout. If TX and RX need crossing, fit a null-modem adapter at the equipment.

![Four RS-232 ports schematic](docs/images/sheet-6.png)

### 07 · [Display and sensors](hardware/Panel.kicad_sch)

The [16 × 2 display](docs/rack.md) uses a dedicated TCA6408A on the temperature sensor bus. Walter can pulse the backlight for up to 60 seconds to identify a unit. The LCD is write-only. A response from the expander cannot confirm that the flex is seated.

![Display and sensors schematic](docs/images/sheet-7.png)

### 08 · [Expander and recovery controls](hardware/Control.kicad_sch)

U12 at 0x20 retains the USB enable through a Walter reset. P0 senses Pico power, P2 permits SWD, P3 asserts RUN low, P4 powers both USB branches and P5 and P7 read the Pico and hub faults respectively. P1 controls Ethernet power and P6 requests Ethernet reset.

![Pico detection, reset, SWD request and shared power controls](docs/images/sheet-8.png)

### 09 · [Pico 2 host and recovery link](hardware/USB.kicad_sch)

UART0 carries framed data. For [Pico recovery](docs/recovery.md#usb-controller-recovery), U13 routes Walter IO17 and IO18 to the Pico debug pads while AVR programming is disabled. The SWD programmer and USB host application still need implementation. Test four simultaneous captures with the actual console chips before advertising concurrency.

![Socketed Pico 2, debug contacts and UART and SWD isolation](docs/images/sheet-9.png)

### 10 · [Shared USB power](hardware/USBPower.kicad_sch)

U21 supplies both USB switches. U15 feeds the 5 V pigtail to the external hub. D24 shows hub DC. U16 supplies the Pico and its USB cable. Leave the hub wall adapter unplugged.

![USB load switches, fault sensing, Pico VBUS and Waveshare power terminal](docs/images/sheet-10.png)

### 11 · [Management Ethernet](hardware/Ethernet.kicad_sch)

Solder the WIZ850io pins directly to J15 and J16 to clear the lid. It uses Walter IO39–42 and a dedicated switched 3.3 V supply. The module includes the jack and magnetics. The Pico and AVR keep their existing links.

![WIZ850io power, SPI and reset](docs/images/sheet-11.png)

## PCB and enclosure

![A15 carrier viewed from the rear, with four console connectors, DC input and USB supply](docs/images/pcb-a15-carrier.png)

The [front silkscreen](docs/images/pcb-a15-top.png) shows the module outlines, component positions and power indicators. The [underside](docs/images/pcb-a15-bottom.png) includes a test-point key. The KiCad preview uses [simplified models](hardware/README.md#pcb-review) for some packages.

### Placement and enclosure

![Front and rear panel fit study with an external Waveshare hub](docs/images/panel-1.png)

![Top view of the 1598BBBK, mounting holes, SIM cutout and cable lanes to the external hub](docs/images/panel-2.png)

![Rear panel test piece, gland dimensions and USB-A holder](docs/images/panel-3.png)

The top view looks down from the front. The rear panel view faces the cable ends, so S1 appears on the other side. Check [mechanical constraints](docs/hardware.md#mechanical-constraints) before cutting either panel.

## Design notebook

- [Carrier and enclosure](docs/hardware.md) covers the candidate parts, port wiring, timing budget and mechanical constraints.
- [Front panel and rack features](docs/rack.md) defines status indicators, temperature sensing and optional hardware.
- [Walter cold restart](docs/watchdog.md) covers the independent heartbeat timer, switched modem power and bench checks.
- [Remote access and recovery](docs/recovery.md) describes trust boundaries, buffering and updating all three processors.
- [Prototype and launch gates](docs/validation.md) gives a build sequence, failure tests, pricing assumptions and US compliance questions.

## First decisions

Start with RS-232 and one interactive operator per port. Listen on all four ports concurrently. Optimize for responsive live sessions and capturing a managed device’s reboot, including its earliest boot messages. Continuous line-rate logging on every port is outside the design target. Defer HDMI/KVM, switching power to customer equipment and custom tooling. Use sockets for Walter and Pico, exposed-lead packages and replaceable end panels so the early design can be assembled and repaired by hand.
