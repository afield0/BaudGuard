# BaudGuard

A cellular console with four RS-232 jacks and an optional USB host for recovering remote network equipment when the site’s firewall, switch or Internet connection is down.

![Front with OLED and USB hub, rear with Ethernet, 12 V and serial jacks S1 through S4](docs/images/panel-1.png)

**Rev A6 · December 2026.** The rear 12 V jack separates a new **10/100 Ethernet** port from the four serial consoles. The front keeps RUN and FIND. The 128 × 64 OLED can show per-port RX and TX activity. The enclosure proposal is 244 × 155 × 41 mm with a separate bay for the Waveshare hub.

[Panel and top view · US Letter at 100%](docs/BaudGuard-A6-fit.pdf) · [KiCad board](hardware/BaudGuard.kicad_pcb) · [Placement PDF](hardware/BaudGuard-placement.pdf)

**Placement only.** The 141 × 143 mm carrier has footprints and an outline. Routing, mounting holes, the SIM cutout and physical checks are pending. The USB monitor has host tests. Ethernet, display and cloud behavior are design targets.

[US Letter PDF · 8½ × 11](hardware/BaudGuard-Letter.pdf) · [Full-size PDF · 11 × 17](hardware/BaudGuard.pdf) · [KiCad 9 project](hardware/BaudGuard.kicad_pro) · [Priced BOM](hardware/BOM.csv) · [Pin assignments and bring-up](hardware/README.md)

## One carrier with independent options

One 12 V adapter powers the entire enclosure. For a serial-only unit, leave the Pico sockets and U15 empty. For USB consoles, add a **Raspberry Pi Pico 2**, a **Waveshare USB-HUB-4U** and the [USB power option](hardware/README.md#shared-usb-power). The [WIZ850io option](hardware/README.md#management-ethernet) fits independently of USB. The goal is one Walter image for all assemblies.

The Pico’s Micro-USB port connects straight to the hub through an OTG adapter and a short USB cable. The carrier supplies power and routes the UART and programming signals. **USB data stays off the carrier.** Walter can reset the Pico alone or remove power from the Pico and hub together, with LTE and AVR capture still running.

The [USB monitor](firmware/README.md) requests shared power, checks the module’s 3.3 V rail and asks the USB application to identify itself over UART0. An empty serial-only unit reports **USB not detected** without raising an alarm. A unit commissioned with USB or previously seen with a working host raises an alert if it disappears. USB faults leave all four AVR consoles and LTE available when those subsystems are healthy.

## Prototype budget

| One unit | Estimated USD |
| --- | ---: |
| Serial-only electronics including Walter, antenna, OLED and SRAM | $164.27 |
| Electronics with Pico 2, hub, converter and cables | $226.11 |
| Electronics with both USB and Ethernet | $255.55 |
| Shelf unit with bare PCB and printed case, reusing a suitable 12 V supply | $274.55 |
| Shelf unit including a new adapter and cord | $297.95 |
| Rack unit including new power supply, cord and long metal ears | $317.95 |

Shelf and rack totals include both options. Subtract $61.84 to omit USB or $29.44 to omit Ethernet. Removing four serial lights and resistors saves $0.60 per carrier. The [cost model](hardware/README.md#one-unit-cost-model) separates supplier pricing from allowances. The complete shelf build exceeds the original $150 bench target, so start by validating a single port with borrowed hardware.

## What should happen during an outage?

A firewall restarts while the site is offline. BaudGuard captures the boot output even if nobody is connected. An authorized operator uses a browser to read the recent console history, see whether bytes were lost, and take control of one port. A technician on site can check signal, cloud contact, temperature and port activity without a laptop.

```mermaid
flowchart LR
  browser[Operator browser] <-->|Encrypted session| relay[Cloud relay]
  radio[Walter ESP32-S3 + LTE-M] -->|Outbound via LTE| relay
  radio <-->|Second SPI bus| eth[WIZ850io management port]
  gpio -->|P1 power and P6 reset| eth
  radio <-->|SPI + interrupt| avr[AVR128DA48]
  radio -->|UPDI programming| avr
  avr <-->|4 UARTs| drivers[2 dual RS-232 transceivers]
  drivers <-->|4 fixed RS-232 ports| rack[Managed equipment]
  radio <-->|UART0 data and switched SWD| host[Optional Pico 2]
  radio <-->|I2C| gpio[TCA9534]
  supply[12 V input] --> main[5 V main]
  main -->|Watchdog switch| radio
  main -->|3.3 V always on| avr
  supply --> power[5 V USB converter]
  gpio -->|P4 enable| power
  power -->|F2 and J13 pigtail| hub[Waveshare USB-HUB-4U]
  power --> limiter[U16]
  limiter -->|VBUS pin 40| host
  limiter -->|P5 fault| gpio
  gpio -->|P2 SWD gate and P3 RUN| host
  host -->|3.3 V sense on P0| gpio
  host <-->|Direct USB cable| hub
  hub <-->|USB serial| rack
  avr <-->|SPI| ram[512 KiB serial SRAM]
  radio --> screen[OLED, RUN and FIND]
  temp[Temperature sensor] --> radio
```

The AVR handles the four serial ports and their buffers only. Walter drives the panel LEDs and display, reads temperature and manages the LTE connection. During a Walter reboot the panel stops updating, but an AVR that stays powered can continue collecting bytes until its buffers fill.

**LTE remains the cloud uplink.** The separate rear ETH jack defaults off. Its proposed use is to reach specific management targets on site. No forwarding, bridging, Wi-Fi, USB networking or automatic failover. J5–J8 stay RS-232 only. If LTE drops, local capture continues within buffer capacity. See the [network boundary](docs/recovery.md#network-boundary).

Power must survive the failure being diagnosed. Use a UPS-backed supply independent of any outlet BaudGuard might eventually control.

## Schematics · Rev A6

Open [BaudGuard.kicad_sch](hardware/BaudGuard.kicad_sch) from the project directory to navigate the hierarchy. All eleven sheets print in landscape. Use the [US Letter PDF](hardware/BaudGuard-Letter.pdf) for 8½ × 11 inch paper or the [full-size ANSI B PDF](hardware/BaudGuard.pdf) for 11 × 17 inch paper. Select actual size in the print dialog. Junction dots mark connected branches. Crossing wires without a dot are separate nets.

![01 — BaudGuard sheet hierarchy and signal paths](docs/images/sheet-1.png)

### 02 · [DC input and watchdog](hardware/Power.kicad_sch)

The watchdog cycles Walter while the AVR and serial drivers stay powered. [Six LEDs on this sheet](hardware/README.md#power-indicators) show the protected input, the two always-on supplies and the three switched rails. Disconnect service USB cables for a cold restart.

![DC input and watchdog schematic](docs/images/sheet-2.png)

### 03 · [Walter sockets](hardware/Walter.kicad_sch)

Two 14-pin sockets carry the removable module. The second row runs from Walter pin 28 down to 15. The [bottom hatch study](docs/sim-access.md) shows a proposed routed window for changing the underside nano-SIM with Walter installed.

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

Walter drives the OLED, RUN heartbeat and FIND locator. Walter reads the page button and TMP75B sensor and uses the AVR byte counters for the OLED activity page.

![Display and sensors schematic](docs/images/sheet-7.png)

### 08 · [Expander and recovery controls](hardware/Control.kicad_sch)

U12 at 0x20 retains the USB enable through a Walter reset. P0 senses Pico power, P2 permits SWD, P3 asserts RUN low, P4 powers both USB branches and P5 reads the Pico branch fault. P1 controls Ethernet power and P6 requests Ethernet reset.

![Pico detection, reset, SWD request and shared power controls](docs/images/sheet-8.png)

### 09 · [Pico 2 host and recovery link](hardware/USB.kicad_sch)

UART0 carries framed data. For [Pico recovery](docs/recovery.md#usb-controller-recovery), U13 routes Walter IO17 and IO18 to the Pico debug pads while AVR programming is disabled. The SWD programmer and USB host application still need implementation. Test four simultaneous captures with the actual console chips before advertising concurrency.

![Socketed Pico 2, debug contacts and UART and SWD isolation](docs/images/sheet-9.png)

### 10 · [Shared USB power](hardware/USBPower.kicad_sch)

U15 feeds a protected Pico VBUS branch and a separately fused 5 V pigtail to the hub. D24 shows hub DC. The hub wall adapter stays unplugged.

![Switched USB converter, fault sensing, Pico VBUS and Waveshare power terminal](docs/images/sheet-10.png)

### 11 · [Management Ethernet](hardware/Ethernet.kicad_sch)

The WIZ850io plugs into J15 and J16. It uses Walter IO39–42 and a dedicated switched 3.3 V supply. The module includes the jack and magnetics. The Pico and AVR keep their existing links.

![WIZ850io power, SPI and reset](docs/images/sheet-11.png)

## Placement and enclosure

![Top view of the proposed enclosure and PCB, including the SIM access reserve and USB bay](docs/images/panel-2.png)

The top view looks down from the front. The rear panel view faces the cable ends, so S1 appears on the other side. Check [mechanical constraints](docs/hardware.md#mechanical-constraints) before cutting either panel.

## Design notebook

- [Carrier and enclosure](docs/hardware.md) covers the candidate parts, port wiring, timing budget and mechanical constraints.
- [Front panel and rack features](docs/rack.md) defines status indicators, temperature sensing and optional hardware.
- [Walter cold restart](docs/watchdog.md) covers the independent heartbeat timer, switched modem power and bench checks.
- [Remote access and recovery](docs/recovery.md) describes trust boundaries, buffering and updating all three processors.
- [Prototype and launch gates](docs/validation.md) gives a build sequence, failure tests, pricing assumptions and US compliance questions.

## First decisions

Start with RS-232 and one interactive operator per port. Listen on all four ports concurrently. Optimize for responsive live sessions and capturing a managed device’s reboot, including its earliest boot messages. Continuous line-rate logging on every port is outside the design target. Defer HDMI/KVM, switching power to customer equipment and custom tooling. Use socketed modules, exposed-lead packages and a printable case so the early design can be assembled and repaired by hand.
