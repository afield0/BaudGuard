# BaudGuard

A four-port cellular serial console for recovering remote network equipment when the site’s firewall, switch or Internet connection is down.

**Early design · December 2026.** No PCB, firmware or compliance testing yet. The part choices below are candidates for bench validation. The first milestone is one working console over LTE, with a target of $150 or less in prototype hardware.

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
  avr <-->|SPI| ram[Optional serial SRAM]
  radio --> screen[Status display and LEDs]
  temp[Temperature sensor] --> radio
```

The AVR handles the four serial ports and their buffers only. Walter drives the LEDs and display, reads temperature and manages the LTE connection. During a Walter reboot the panel stops updating, but an AVR that stays powered can continue collecting bytes until its buffers fill.

**LTE is the only network path.** BaudGuard has no site LAN interface. The four RJ45 jacks carry RS-232 only. USB is for local serial service and programming. If LTE drops, console capture continues within buffer capacity and remote access waits for LTE to return.

Power must survive the failure being diagnosed. Use a UPS-backed supply independent of any outlet BaudGuard might eventually control.

## Design notebook

- [Carrier and enclosure](docs/hardware.md) covers the candidate parts, port wiring, timing budget and mechanical constraints.
- [Front panel and rack features](docs/rack.md) defines status indicators, temperature sensing and optional hardware.
- [Walter cold restart](docs/watchdog.md) covers the independent heartbeat timer, switched modem power and bench checks.
- [Remote access and recovery](docs/recovery.md) describes trust boundaries, buffering and updating both processors.
- [Prototype and launch gates](docs/validation.md) gives a build sequence, failure tests, pricing assumptions and US compliance questions.

## First decisions

Start with RS-232 and one interactive operator per port. Listen on all four ports concurrently. Optimize for responsive live sessions and capturing a managed device’s reboot, including its earliest boot messages. Continuous line-rate logging on every port is outside the design target. Defer HDMI/KVM, switching power to customer equipment and custom tooling. Use socketed modules, exposed-lead packages and a printable case so the early design can be assembled and repaired by hand.
