# Prototype and launch gates

## Walter and W5500-EVB-Pico2 bench wiring

The planned revision combines Ethernet and USB hosting on the W5500-EVB-Pico2. These standalone boards passed SWD programming, bidirectional UART and Ethernet checks with the [bench bridge](../firmware/bench/README.md). The [A15 carrier](../hardware/README.md#optional-usb-assembly) uses a plain Pico 2 powered through VBUS and a separate WIZ850io. Keep its VSYS pin open.

Disconnect power before wiring. Check physical pin numbers against the [Walter datasheet](https://quickspot.io/datasheet/walter_datasheet.pdf) and [WIZnet pinout](https://docs.wiznet.io/Product/Chip/Ethernet/W5500/w5500-evb-pico2). Use the six connections below for SWD programming and 3.3 V UART communication.

| Walter pin and signal | W5500-EVB-Pico2 pin and signal | Function |
| --- | --- | --- |
| 28 VIN | 39 VSYS | 5 V from Walter USB-C |
| 27 GND | 38 GND | Common ground |
| 21 IO17 | DEBUG SWCLK | Programming clock |
| 22 IO18 | DEBUG SWDIO | Bidirectional programming data |
| 3 IO43 TX0 | 2 GP1 RX | Walter to RP2350 |
| 2 IO44 RX0 | 1 GP0 TX | RP2350 to Walter |

**Optional reset.** Leave pin 30 RUN disconnected initially. For bench firmware configured for open-drain reset, connect Walter pin 15 IO4 to RUN. Pull low to reset and release to run. Never drive RUN high. A15 uses IO4 for isolation and Q5 for reset.

**Power for SWD and Ethernet.** Walter VIN connects directly to its USB VBUS. With the table above, power through Walter USB-C only. Leave the WIZnet USB connector and pin 40 disconnected. Verify VSYS stays within 4.3–5.5 V under load.

**Power for USB hosting.** Follow the [separate VBUS instructions](../firmware/bench/README.md#wiring-and-power) before attaching a hub. D2 blocks power from pin 39 to the connector. GP24 senses the downstream VSYS rail on the V1.0 schematic. Check host power at the connector.

The RP2350 controls its onboard W5500 over SPI. No SPI jumpers to Walter are required. The [bench bridge](../firmware/bench/README.md#use-the-installed-bridge) uses UART0 and SWD. The bridge automatically starts Simbase LTE-M on boot. See the [power test procedure](../firmware/bench/README.md#automated-power-tests). The [standalone LTE diagnostic](../firmware/walter_diag/README.md) remains available separately.

### Standalone bench results · 2026-12-31

| Path | Evidence |
| --- | --- |
| SWD | Walter detected DPIDR `0x4c013477` after dormant activation. The SRAM loader programmed the Pico and readback matched before and after reset. |
| UART0 | The final 1 Mbaud 8N1 run exceeded 3,700 valid requests with zero invalid frames or receive overruns. |
| Ethernet | The W5500 negotiated 100 Mbps full duplex and acquired DHCP. All 200 workstation-initiated UDP exchanges passed byte comparison through Walter in both directions, 256 bytes each way. All 20 simultaneous 1,472-byte ICMP echo probes returned. A separate Pico-initiated UDP test timed out across the two subnets. |
| USB | Walter reported the physical `1a40:0101` hub configured on the root port. Its descriptor reported four downstream ports. The full-speed frame counter advanced. All 100 additional Ethernet round trips passed with the hub present at every inventory check. This test does not measure upstream VBUS or reverse current. |
| USB serial | An FTDI `0403:6001` on hub port 4 enumerated at 115200 baud. Walter reported the same handle through 100 further Ethernet exchanges, with one mount and zero removals. The physical test stopped at enumeration. A separate [simulation](../firmware/bench/tests/usb_sim.c) tested four serial interfaces and binary loopback. Physical serial transfer and concurrent capture remain unverified. |

## Spend in stages

Start with a standard Walter, LTE antenna, SIM, one 3.3 V logic RS-232 breakout and a known console cable. Use an available supply and borrow a display if possible. The [standard Walter listing](https://www.crowdsupply.com/dptechnics/walter/) showed $77 during planning. Check current pricing. Get the 8 MiB option’s price, minimum order and lead time from DPTechnics before budgeting a production run.

| Gate | Evidence to collect before moving on |
| --- | --- |
| One port | With the site WAN disconnected, use a browser over LTE to read a complete boot log and interact with a lab console. Measure session latency, idle bytes per day, reconnect time and peak input current. |
| LTE uplink | Verify provisioning, boot, operation, recovery and update paths with no site network. Inspect interfaces and routes for LTE-only uplink, confirm Wi-Fi remains off and USB never enumerates as a NIC. Drop LTE during a session. Verify local capture continues, no fallback or watchdog loop occurs and reconnect requires authentication. |
| Ethernet assembly | Check J15 and J16 orientation, WIZ850io support, panel height and cable boots with all rear connectors occupied. Verify no contact with the lid or neighbors. Test boot with no Ethernet parts, empty J15/J16 lands and an uncommissioned module. Check TP13 remains off on cold start. |
| Ethernet operation | Verify P6 reset polarity and timing, TP13 at load and through a watchdog cycle, SPI integrity and correct chip ID. Exercise link loss and recovery. Confirm Ethernet power cycling preserves P2–P4, P4 cycling preserves P1/P6 and serial and LTE service stay responsive. Check simultaneous LTE transmit, USB startup and Ethernet load at rack temperature. |
| Management boundary | In management mode, verify only authorized targets work, inbound access and forwarding stay disabled and no default route, DNS or cloud traffic shifts to ETH. Drop LTE and verify management sessions end. |
| Panel | Exercise S1–S4 one at a time in both directions. Check automatic page rotation, port numbering and stale data after a reset. Verify the triangle changes only on fresh Walter health checks, including while LTE is down. |
| Identify | Check the correct unit ID and pulsing backlight from the aisle. Test cancel, reboot and local timeout after loss of LTE. Reject unauthorized requests. Simulate a U22 bus error and check for an unavailable response. Verify the screen visually because the LCD is write-only. |
| Live session | At 9600 and 115200 8N1, measure keystroke-to-echo latency during background output on other ports, display refresh and history replay. Check for duplicated input, unexpected breaks and cross-port leakage. |
| Reboot capture | Record representative switch and firewall boot transcripts locally from first byte through login prompt. Replay sanitized captures at original timing with Walter running and the browser disconnected. Reconnect and compare bytes, ordering and first and last lines. Require complete playback for supported traces. Record total bytes, peak queue use and longest drain gap. |
| Overload only | Saturate four ports at 115200 with numbered streams. Verify fair service, accurate gap indicators and recovery when traffic subsides. Lossless continuous capture at this rate is outside scope. |
| Processor isolation | Stream numbered data to all ports. Stall Walter’s I²C bus and check that SPI draining continues. Reset Walter alone and verify uninterrupted AVR capture within measured buffer capacity, explicit gaps beyond it and fresh panel state after boot. Reset the AVR alone and verify that Walter still updates the display and temperature. |
| Recovery | Remove LTE, stall SPI beyond the buffer budget, disconnect the display, hold the I²C bus low and boot with a blank AVR. Verify explicit gap reporting, independent network recovery and no unintended console output. Interrupt each processor’s update during download, erase, write and first boot. |
| Serial-only assembly | Omit both USB groups including U21, U15 and U16. Fit R48 and R50. Verify four active RS-232 ports, LTE and WDI. P4 should request a single startup check, P5 and P7 should stay high, P0 should stay low, IO4 and Walter RX should stay high and P4 should return low. Expect [USB not detected](../firmware/README.md) without an alarm. |
| USB power | Follow the [A15 checklist](a15-bringup.md). At 8, 9 and 10 V at J1, scope TP11, VIN_PROT, TP8 and TP9 at startup and full load. Verify both USB outputs at the actual port connectors. P4 low keeps TP10 and TP12 off. Load each branch separately. Verify the hub limit, TP14 and P7, then the Pico limit and P5. Check both fault outputs together, latched shutdown, recovery and uninterrupted capture. |
| USB wiring | Connect the Pico OTG adapter to the rear holder and fit the Waveshare A-to-B cable. Verify the J13 lead polarity and test loaded port voltage with the final cable. Check upstream attach with the DC pigtail connected, missing and reconnected. With P4 low and powered consoles attached, check reverse current and actual discharge at TP10 and TP12 while TP9 stays live. Measure a safe off interval across temperature and loads. P0 only senses Pico logic power. |
| USB host | Test actual CDC ACM, FTDI, CP210x, CH34x and PL2303 devices. Open one through four simultaneously, including identical adapters. Record port mapping, break, baud changes, byte loss, hotplug and re-enumeration while other streams are active. Reject other classes. Verify hub and Pico separately. |
| USB field failure | Commission USB, then cold boot without the Pico. Expect an alert after the grace period, including across restart. Separately test a silent peer, a stuck I²C bus, loss of the Pico rail, a missing hub, P5 low, P7 low and both low. Check UART isolation on power loss. Maintain LTE and four numbered AVR streams. |
| USB recovery and reporting | During an LTE outage reset P3 and verify only Pico RUN drops. Then cycle P4, verify both branches cold start and restore fresh port enumeration. Check the next report for status and fault count. Reject stale replies and discard pending input. Upgrade a serial-only carrier with power removed. |
| Fixed serial wiring | Check J5–J8 for RX on 3, TX on 6 and ground on 4 and 5. Verify each cable and any equipment-side null-modem adapter by continuity. Scope all four transmitters during cold start, supply dips and Walter restarts. Check for unintended output and false breaks. |
| USB recovery | Start with a blank Pico. Confirm IO16 high during SWD and P2 low during UPDI. Check IO18 turnaround with a scope. Verify SWD access, flash, readback and rollback. Interrupt Walter and USB power at each stage. Check uninterrupted AVR capture, no stray TX and no change to AVR flash. |
| Cold restart | Run the [watchdog bring-up gates](watchdog.md#bring-up-gates) and measure real loss at each baud rate. |
| 1598BBBK fit | Print the [fit study](BaudGuard-A15-fit.pdf) at actual size. Check all four bosses and both side slots with a dummy carrier. Test the LCD recess, flex clearance, display visibility through the bezel, plug release and lid closure. With power off, test the [rear insert](../hardware/panel/README.md) with the gland, DC cable above H2 and USB cable above the DC pair. Tug the jacket and insert and remove the USB plug repeatedly. Check that the socket, J13 and Pico plug stay still. Verify the 9 V, USB and ETH plugs can all be released. Check SIM service and antenna clearance on the actual shelf. |
| Enclosure | Compare signal and sensor readings with case open, closed and rack mounted. Verify locator visibility, cable clearance, supply margin and sustained operation in a warm rack. |
| Pilot readiness | Run a multi-day soak, exercise tenant isolation and revoked credentials, test rollback, document restore steps and confirm the applicable evaluation and sales rules. Validate interest with demos and nonbinding feedback before ordering inventory. |

## Bench LTE gateway results · 2027-01-01

The initial time-limited build used a direct Linux Ethernet connection on 192.168.250.0/30 and an
explicit source-specific test route. The normal default remained on Wi-Fi.
See the [test procedure](../firmware/bench/README.md#isolated-lte-gateway-test).
The W5500-EVB-Pico2 forwarded selected packets over UART to Walter. The
ESP32-S3 handled lwIP NAPT and PPP over LTE-M.

* The time-limited build refused a start before registration. After registration
  the laptop received both local echo replies and three of three Internet
  echo replies (155–347 ms), resolved example.com by UDP and completed
  an HTTPS request with TLS 1.3 and HTTP/2. Walter reported zero queue
  drops. The Pico reported zero bad frames and UART overflows.
* At expiry the gateway reported off, the Pico cleared its static
  address and the source-bound Internet ping received no reply. The
  session counted 3,680 outbound and 8,187 inbound IP bytes.
* After automatic modem recovery a second explicit grant delivered two
  more echo replies. Operator stop closed forwarding with the same Walter
  boot ID. The modem resets between sessions.
* The LTE link used the test SIM. No production firewall, authenticated
  remote grants, data cutoff under load or console latency guarantees
  were tested. The A15 Ethernet wiring differs from this bench.

### Bench build without time, volume or destination limits

Both boards were reflashed and verified. Linux table 25250 now serves
traffic sourced from the dedicated laptop address. Ordinary Internet
traffic continued to use Wi-Fi.

* A 307,200-byte HTTPS download completed in 37.18 seconds. The gateway
  remained online past the old 256 KiB cutoff. UDP DNS to 8.8.8.8 and
  HTTP to example.com on port 80 also succeeded.
* After the transfer, the session lost PPP while idle between the
  90-second and 100-second checks (lwIP PPPERR_CONNECT, result 6).
  The cause is undetermined. Walter stayed up and resumed monitoring.
* A new session with a ping about every 12 seconds passed 135 seconds.
  Three more Internet echo requests, DNS, HTTP and HTTPS succeeded.
  The gateway reported zero drops at 141 seconds. A manual stop
  returned the gateway to off. This does not establish idle reliability.

### Partial speed test with the traffic chart

The gateway delivered 1,175,552 file bytes in about 116 seconds before an
operator stop of the download, approximately 81 kb/s of HTTPS payload.
The modem serial counter increased by 1,262,473 received bytes, about 94%
of the 115,200 baud 8N1 link capacity (11,520 bytes per second). The
[GM02SP specification](https://sequans.com/wp-content/uploads/2023/07/PI-GM02SP-3-20230623_WEB.pdf#page=2)
lists a Cat M1 downlink peak of 590 kb/s. This run measured the complete
gateway path, including the serial bottleneck. The radio's independent
throughput and upload performance remain unmeasured. The dashboard received
five-second counter samples during the run with zero reported queue drops.

After stopping the download, both PPP serial counters were unchanged
from gateway second 177 to 490. Three source-bound pings then returned
in 585, 200 and 162 ms on the same PPP session. This check did not
reproduce the earlier link loss. Its cause remains undetermined.

### Faster UART bench results

The modem reported 921600 as a supported UART rate. Readback confirmed it
during PPP. Two sessions of the final build returned to 115200 for modem
monitoring. Startup probes both rates because an earlier experiment with
a single-argument IPR command left the modem at 921600 after reset.

Each single-stream run downloaded 307,200 bytes over HTTPS with the wired
source address. Rates include connection setup. These are individual
observations and network conditions can vary between transfers.

| Modem baud | Pico baud | Cloudflare | OVH range |
| ---: | ---: | ---: | ---: |
| 115200 | 1000000 | 37.18 s · 66.1 kb/s | — |
| 921600 | 1000000 | 36.87 s · 66.7 kb/s | 36.29 s · 67.7 kb/s |
| 921600 | 2500000 | 31.27 s · 78.6 kb/s | 33.78 s · 72.8 kb/s |

A synthetic 24-frame local link test measured 749–751 kb/s of aggregate
decoded payload with 1500-byte frames. This excludes LTE and Ethernet.
Two simultaneous 153,600-byte transfers completed at 65.5 kb/s combined.
The gateway counted one drop in this parallel test. The Pico reported zero
CRC/format errors and zero UART ring overflows. These results do not
isolate the remaining end-to-end bottleneck.

### Native modem versus gateway HTTP

Two alternating pairs used the same Cloudflare plain HTTP test URL and
307,200-byte body at 921600 modem baud. See the [native test procedure](../firmware/bench/README.md#native-modem-http-benchmark).
All four requests returned HTTP 200 and delivered the requested byte count.
The native timer covers the GET command through receipt of the last byte
on the ESP32. The gateway timer is curl's total time. Both include setup
of the HTTP request and exclude LTE registration and PPP negotiation.

| Run | Native modem | Laptop through Pico and Walter |
| --- | ---: | ---: |
| 1 | 29.861 s · 82.3 kb/s | 26.080 s · 94.2 kb/s |
| 2 | 26.673 s · 92.1 kb/s | 27.398 s · 89.7 kb/s |

The native test used the modem TCP/IP stack with forwarding off. The
gateway runs reported no drops, invalid UART frames or receive overruns.
The paths traded places between runs. There is no evidence here of a
large consistent penalty from PPP, NAT or the Pico link. Both paths still
share the radio, cellular network, modem UART and public service. This
comparison cannot assign the remaining limit to any one of them.

## USB serial loopback through the hub

A sustained 230400-baud FTDI loopback reproduced a Walter UART FIFO overflow
with a 505-byte partial reply, one invalid frame and one timeout. Pico
reported no invalid requests or receive ring overruns. With the receive
threshold lowered from 120 to 32 bytes and the UART interrupt handler in
RAM, the same bridge verified 1 MiB at 18244 B/s and two further 128 KiB
runs at 18732 and 18654 B/s. A 128 KiB run at 115200 verified 11518 B/s.
Both boards reported zero link errors after the update. The two changes
were tested together. These are single-adapter results with LTE management
enabled and gateway forwarding off. See the [bench commands](../firmware/bench/README.md)
for the sustained test and link counters.

## Browser console latency

With a 9600-baud FTDI loopback, type two bursts totaling 26 characters
at 130 ms intervals in a foreground tab. Measure from keydown to the
terminal row update. A background tab can throttle rendering. On the same
updated firmware and server, the previous browser script measured 393 ms
median and 561 ms maximum. Four outstanding writes with immediate sending
measured 265 ms median and 300 ms maximum. Each run returned all 26 bytes
in order over LTE. These are single-run observations. Radio conditions
and the attached equipment can change the response time.

## Single VLAN bench verification

On a direct cable to a Linux 802.1Q interface, VLAN 307 carried static IPv4
and DHCP. ARP requests received a reply only on VLAN 307, with no reply
on VLAN 308 or the untagged link. The laptop fetched HTTPS through the LTE gateway with a
source-specific 1280-byte route and received HTTP 200. On the local tagged
link, both 1496-byte IPv4 echo requests succeeded and both 1500-byte
requests timed out. The host framing test covers all 4094 VLAN IDs and
rejects mismatched and stacked tags.

With configurable IP MTU at the 1500 default, an untagged 1500-byte ping
passed. On VLAN 307 a 1496-byte ping passed, but 1497 and 1500 each
incremented the laptop TX counter without incrementing Pico RX or errors.
These counters alone cannot distinguish adapter loss from W5500 filtering.
The 1496 override was confirmed over LTE and passed a local 1496-byte
ping and an HTTPS request over the smaller LTE test route. Restoring
untagged DHCP returned the reported MTU to 1500.

## Passive switch discovery bench verification

On the isolated W5500-EVB-Pico2 cable without an IPv4 lease, test LLDP
and CDP advertisements reached the dashboard through Walter's LTE link.
The UI showed the change from Gi1/0/7 to Gi1/0/8 for both protocols.
Socket 0 mode read back 0x04 while listening and 0x84 when disabled.
The disabled listener returned an empty array when the fixtures were sent.
The Pico build changed from 107648 to 111520 bytes of text and from
67012 to 67672 bytes of BSS. CPU usage under multicast load was not measured.

## Persistent gateway bench verification

With Ethernet set to static 192.168.250.1/29, the dashboard enabled LTE
forwarding. The source-bound laptop received HTTP 200 over HTTPS before
and after a five-second power cycle. Both controllers reported 28 seconds
of uptime after restart with the saved /29 mask and forwarding active.
Switching to DHCP while enabled acquired 192.168.250.1/30 and the HTTPS
check passed again. Disabling forwarding retained the DHCP lease. A test
DHCP server was bound only to the dedicated adapter and limited to Pico's
MAC. The temporary server was stopped after testing. Dashboard tests also
verified the settings API rejects APN and cellular-disable fields.

## Emergency gateway tests

Run these checks before enabling the [optional gateway](recovery.md#emergency-internet-gateway) in the field. Use the standard Walter, the intended SIM and an isolated firewall WAN port.

1. **Default and isolation.** Check cold boot, watchdog restart with P1 retained, a plugged cable, site WAN loss, unauthorized requests and management mode. With forwarding disabled require zero transit packets and no NAT state. With forwarding enabled verify on-subnet traffic and replies work. Reject other sources, disallowed destinations, unsolicited inbound traffic and access to Walter. Confirm management stays on LTE.
2. **Measure a baseline.** With forwarding off, replay the supported boot traces and measure keystroke-to-echo latency, maximum drain gap, queue depths and minimum free internal heap. Set console latency and drain deadlines, memory reserves and traffic caps before the loaded run. Keep gateway mode unavailable until those limits are validated.
3. **Prove priority.** Saturate upload, download and both together. Repeat with small packets and a full NAT table. Open a console during load, exercise RS-232 and USB sessions, replay history and reconnect to management. Trace scheduling decisions. Fail if a transit packet is selected while console work is ready, a supported capture loses bytes, input duplicates, deadlines slip or the watchdog trips. Verify gateway drops and suspension down to zero throughput, then recovery only while forwarding is enabled.
4. **Stop under load.** Exercise operator disable, sustained pressure, stale health data, ETH and LTE loss, management connection loss, update and reset. Check both directions for leaked packets and stale mappings. Verify automatic restart only when enabled, no replay of queued traffic and continued local capture within buffer capacity.

## US compliance questions

Keep separate records for the radio module and the assembled product. The [Walter datasheet, sections 11–12](https://quickspot.io/datasheet/walter_datasheet.pdf#page=16) identifies P000000100 and P000000118 as covered variants. The external Wi-Fi antenna version P000000119 needs separate review. Confirm the exact [grant for 2BDGUWALTER](https://fccid.io/2BDGUWALTER), fixed installation, 20 cm separation, antenna gains including cable losses, other transmitters, labeling and user instructions with the manufacturer.

Ask a US EMC lab for a written classification of the populated carrier sold alone and the assembled appliance. Include schematics, photos, intended customers, enclosure, Ethernet module and cable, serial cable lengths, power adapter and actual marketing description. External serial interfaces raise the [peripheral definition](https://www.law.cornell.edu/cfr/text/47/15.3). Check [authorization and subassemblies](https://www.law.cornell.edu/cfr/text/47/15.101) and [import exclusions](https://www.law.cornell.edu/cfr/text/47/2.1202) separately. A kit label or shipping from abroad does not establish an exemption.

Request separate estimates for module integration review, Class B [conducted](https://www.law.cornell.edu/cfr/text/47/15.107) and [radiated](https://www.law.cornell.edu/cfr/text/47/15.109) testing, reporting and retests. Include the external adapter and exercise all ports. Confirm the appropriate authorization path, responsible party and required records before commercial distribution. No compliance determination or lab quote has been obtained.

## Overnight USB loopback

On 1–2 January 2027 the Pico 2 ran the SDK 2.2.0 build with TinyUSB 0.18.0,
equal 4096-byte USB FIFOs, short CP210x transfers and a six-second watchdog.
The [test runner](../firmware/bench/README.md#unattended-serial-loopback)
sent distinct printable payloads every 30 seconds for about 7 hours 38 minutes.
One management request timed out before serial I/O. Each of the other 915
rounds tested all four adapters, rotating through 16, 63, 64, 65 and 256 bytes.

| Hub port | Adapter | Baud | Exact echoes | Returned bytes |
| --- | --- | ---: | ---: | ---: |
| 1 | FTDI | 9600 | 915 | 84,912 |
| 2 | CP2102 | 9600 | 915 | 84,912 |
| 3 | FTDI | 115200 | 0 | 0 |
| 4 | FTDI | 115200 | 915 | 84,912 |

Port 3 completed USB writes but returned no serial data. Its physical loopback
remains unverified. No new watchdog resets, UART timeouts or USB removals
were observed. The watchdog count started at one after a deliberate SWD halt.
These are cumulative byte totals across independent probes. Continuous transfer
at this volume still requires a separate test.

## TinyUSB 0.22.0 upgrade

On 2 January 2027 the Pico 2 reported TinyUSB 0.22.0 after SWD flash
verification and a reset. All four USB adapters retained their fingerprints.
The hardware watchdog was enabled after boot. Hub ports 1, 2 and 4 echoed
16, 63, 64, 65 and 256 bytes exactly. Port 3 returned no data on the first
16-byte probe, consistent with the previous build.

The CP2102 on port 2 then echoed a continuous 131,072-byte stream at
115,200 baud in 11.376 seconds. The host compared every byte. Walter's
UART error and timeout counters did not increase during the stream.
The test restored 9,600 baud. The 63-byte CP210x USB transfer limit
remained enabled, so the result does not establish whether an unmodified
full-size transfer would work on this adapter.
