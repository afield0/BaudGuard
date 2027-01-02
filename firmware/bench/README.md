# Walter and W5500-EVB-Pico2 bench bridge

Use Walter’s USB-C serial console to operate the WIZnet board. The Pico runs
lwIP over W5500 SPI and TinyUSB in full-speed host mode. Walter handles local
commands, checks the replies on UART0, and can program the Pico over SWD. Both
applications start from flash without a PC program running. Ethernet works
with the hub absent. USB polling continues with the Ethernet cable out.

The unpaired image supports local LTE-M diagnostics. After
[USB enrollment](../../management/README.md), Walter maintains a direct
authenticated management connection over LTE. The dashboard can list
USB serial adapters and open [shared interactive terminals](../../management/README.md#shared-serial-console).
Only the attached serial targets receive terminal input. The Walter debug
console remains local. The [gateway test](#isolated-lte-gateway-test) is off by default. Keep physical access to
Walter trusted. Its local debug console can write Pico memory. The A15 carrier
has different power switches, programming muxes and Ethernet wiring. Use these
images only on the two standalone boards.

## Wiring and power

Use the [six bench leads](../../docs/validation.md#walter-and-w5500-evb-pico2-bench-wiring).
Keep the optional RUN connection open. Disconnect all power and USB cables
before changing wires. The [WIZnet board guide](https://docs.wiznet.io/Product/Chip/Ethernet/W5500/w5500-evb-pico2)
and [revision 1.0 schematic](https://github.com/Wiznet/Hardware-Files-of-WIZnet/blob/master/02_iEthernet/W5500/W5500-EVB-Pico2_V100/Schematic/SCH-W5500-EVB-Pico2-V100.pdf)
show the Ethernet pins and power circuit.

* **Ethernet and SWD only.** Walter USB-C supplies the setup. VIN goes to
  VSYS (39), leaving VBUS (40) and Pico USB-C disconnected.
* **USB host.** D2 conducts from VBUS to VSYS. Supplying 39 alone leaves the
  connector without host power. A self-powered hub can still need VBUS to
  signal attachment. The tested powered hub enumerated, which alone cannot
  establish whether it sources current upstream. Verify isolation before
  supplying VBUS. If host power is needed, use one current-limited 5 V feed
  into VBUS (40) with 39 open. For the shared supply, move the Pico end of
  the existing 5 V wire only if that source and wiring meet the combined load
  and protection requirements. Never short 39 to 40. Confirm VSYS stays
  within 4.3–5.5 V under load and measure VBUS at the port. Walter VIN is
  [directly connected to USB power](https://quickspot.io/datasheet/walter_datasheet.pdf#page=8).
  Keep other power sources off that rail.
* Use a passive USB-C to USB-A host adapter and a data cable to the hub’s
  **upstream** port. Use a self-powered hub verified not to backfeed upstream.
  The WIZnet board has USB-C sink resistors and no host power switch. Never
  connect a PC, charger, powered injector or second host at Pico USB-C with
  this wiring. There is no firmware command that can supply VBUS.
* GP24 senses the node **after** D2 on the published schematic, despite the
  pin table calling it VBUS sense. The controller’s own VBUS detect is
  overridden by TinyUSB. Neither is a voltage measurement at the connector.
  `vsys_mv` estimates VSYS using GP29, a 3:1 divider and nominal 3.3 V ADC
  reference. Check a questionable reading with a meter.

## Use the installed bridge

From this directory use Python 3 with pyserial (on the bench PC,
`source ~/dev/esp-home-env/bin/activate`). Close other serial monitors.
Set PORT to Walter’s Espressif USB Serial/JTAG device. Its by-id name is
stable across reconnects. The examples below use its usual Linux device.

```sh
export PORT=/dev/ttyACM0
python bridge.py -p "$PORT" status
python bridge.py -p "$PORT" usb
# Optional. Watch for physical USB enumeration for up to 120 seconds.
python check.py -p "$PORT" --wait-usb 120
python check.py -p "$PORT" --ethernet --count 5
```

### Walter LTE-M

Connect the LTE antenna and insert the SIM before powering Walter. The
unpaired bridge starts LTE-M with the Simbase APN. Enrolled units use
the saved APN, establish PPP and send telemetry without a laptop. On a USB serial terminal (115200 8N1, local echo and logging off), type
`setup` to set the APN, operator, management hostname, ID and key. Confirm
with `save` or discard with `/cancel`. Use `cloud show` to inspect the profile
without revealing the key. Use `cloud` for connection state and acknowledgment age. Use `gateway` to check forwarding separately. In direct mode the
`lte` and `signal` AT readings are cached before dialing. The following
radio diagnostics require an unpaired unit with the modem in AT mode.
Use the USB terminal or the same client from this directory.

```sh
# Wait for initialization, then repeat the status commands as needed.
python bridge.py -p "$PORT" sim
python bridge.py -p "$PORT" lte
python bridge.py -p "$PORT" signal
# Optional, only when finished monitoring
python bridge.py -p "$PORT" lte stop
```

* `lte start` queues a modem reset, SIM check, LTE-M mode check and
  automatic network selection using IPv4 context 1 with APN `simbase`.
  For the Hologram SIM, use `lte start hologram` instead. Check the APN
  readback with `lte`. The choice lasts for that session, including modem
  recovery. Stop LTE and wait for offline before switching profiles.
  Both `lte start` and `lte start simbase` select Simbase.
  The last context may persist on the modem. The radio mode preference is unchanged.
  Selection can take three minutes. USB and Pico commands remain available.
* `sim` shows the last SIM result. From idle it queues a local check in
  airplane mode. Repeat after initialization. During startup, allow the
  retries to finish before interpreting a missing SIM. READY means readable.
* `lte` shows the cached state and seconds since publication. The `apn` field shows
  the modem’s context 1 readback. The `ctm` field shows the operator
  profile from `AT+SQNCTM?` at startup. The bridge leaves that setting
  unchanged and accepts both home and roaming registration. Monitoring
  refreshes about every 15 seconds. Look for home or roaming and a nonzero
  IPv4 address. Monitoring does not send test packets.
  Keep operator and address information private.
* `signal` gives approximate RSRP in dBm and RSRQ in dB when available.
* `lte stop` queues airplane mode after any pending modem work. Check
  for offline before disconnecting. After a failed setup, retry with
  `lte start`. A Walter reboot clears the monitor and its cached state.
  On reboot the bridge starts Simbase again.
* `lte ping` requests one ICMP echo to 1.1.1.1 via modem context 1.
  Read `lte ping result` until the ID increments. A response confirms
  IP reachability at that moment. A timeout can also mean ICMP filtering.
* `uptime` reports a per-boot token, elapsed milliseconds and the ESP-IDF
  reset reason. `walter restart` restarts the ESP32 without cycling the Pico.

#### Native modem HTTP benchmark

With LTE registered and forwarding off, run `lte http` once and poll
`lte http result` until the ID advances and the result leaves `running`.
This uses cellular data. The modem downloads a fixed 300 KiB public test
body from Cloudflare over plain HTTP using its own TCP/IP stack. There
is no PPP, NAT, Pico or Ethernet traffic. The ESP32 reads and discards the
binary body over the modem UART. The gateway traffic graph excludes it.

The test temporarily uses modem HTTP profile 2 and refuses a populated
server address. Check for `clean=1` after completion. The modem resets
after each test and resumes registration. Wait for the next valid IPv4
address before testing again. Require `result=complete`, `status=200` and
`bytes=307200`. Divide 2,457,600 by `ms` for decimal kb/s including request
setup. `first_ms` is the time until the modem's body marker.

For comparison, activate the [test gateway](#isolated-lte-gateway-test)
and use the identical payload via a source-bound Linux client.

```sh
curl -4 --http1.1 --interface 192.168.250.2 --noproxy '*' --max-filesize 307200 \
  --max-time 120 -fsS -o /dev/null -w '%{http_code} %{size_download} %{time_total}\n' \
  'http://speed.cloudflare.com/__down?bytes=307200'
```

#### Automated power tests

The following test interrupts the entire shared supply seven times.
Run only on the dedicated bench with Walter connected by data-only USB,
both boards powered from the switched feed and no other power source.
Use the stable Walter by-id port and a new log path. The test needs the
host's configured `devpower` utility and an already powered bridge.

```sh
python coldboot.py --port "$PORT" --cycle-devpower --log coldboot.jsonl
```

The sequence restarts the modem, restarts Walter, then turns off power
for 30 seconds, five minutes, and five more 30-second intervals. It
leaves power on. Each attempt allows 15 minutes for automatic registration,
then tests cellular ICMP with at most one retry. Keep the host awake.
Logs include UTC samples, changes of state, uptime, and timestamped meter
reports. Meter values may lag switching. Protect the log as device data.
Registration and IP times are first observations at the console, with
about 15 seconds of modem polling granularity. Cold-boot timing starts
when the host requests power on, after the timed outage. Run
`python coldboot_report.py coldboot.jsonl` for a Markdown table of
observed recovery times, reset checks and ping round-trip times.

#### Radio and packet attachment

Run `python bridge.py -p "$PORT" lte radio` after `lte start`. The bridge
reads the modem revision and the LTE-M band row for its current operator
profile. It does not change either. `power` is the CFUN functionality
mode. Mode 1 enables normal operation. It does not measure transmit power.

* `passes` is the last SQNSEARCHSTEP value observed. Check that
  `search_reports=1` before interpreting it. Notification counts for
  searching, unknown, denied and registered exclude periodic readbacks.
* `attach` shows CGATT (1 attached, 0 detached). In `context`, CGACT
  values 1,0 mean context 1 is inactive. Neither query establishes
  whether an attach request reached the network.
* If `signaling_reports=0`, ignore the connection count. This modem
  does not always support CSCON. The optional cell summary omits tracking
  area and cell IDs. An unavailable summary does not rule out RF reception.
* `baseline` and `latest` show extended error reports before radio startup
  and during monitoring. Reports can persist after an earlier attempt.
* To request one packet attachment while monitoring, run
  `python bridge.py -p "$PORT" lte attach`. Allow up to six minutes.
  Check `lte radio` for `request`, the command result, and `request_cause`,
  the immediate extended report. Check subsequent `lte` and `lte radio`
  samples for registration, packet attachment and an address. A command
  timeout stops monitoring until the next `lte start`.

#### SIM forbidden networks

Run `python bridge.py -p "$PORT" lte fplmn` for the cached SIM list.
The bridge reads EF_FPLMN in airplane mode during `sim` initialization
or `lte start`, before registration. It never writes this file.
The result is a startup snapshot, separate from the radio scan. Each ID
contains the country code and network code. Unused slots are skipped.
Only interpret `networks=none` as an empty file with `result=complete`.
SW 6B00 after successfully reading the slots means the next offset was
out of range. Other errors or the 32-slot limit can indicate a partial read.

#### Operator and registration diagnostics

Once `lte` shows `state=monitoring`, run the following commands. A scan
can interrupt cellular service and pauses normal modem polling. The USB
console and Pico commands remain available. Do not start a new scan to
check progress.

```sh
python bridge.py -p "$PORT" lte scan
python bridge.py -p "$PORT" lte operators
python bridge.py -p "$PORT" lte
```

* `lte scan` queues one `AT+COPS=?` request. No carrier is forced. During
  the scan, `lte` and `signal` show the previous sample with its age.
  Allow up to six minutes. A timeout stops monitoring until `lte start`.
* Repeat `lte operators` to read the result. Each operator tuple gives
  status (0 unknown, 1 available, 2 current, 3 forbidden), long and short
  names, numeric network ID and access technology when supplied. Trailing
  lists after the double comma describe modem options. Visibility alone
  does not establish SIM access. `truncated=1` marks a partial list.
* `lte` retains the latest denial reported by a mode 5 registration query
  or notification during this session. `last_reject=none_seen` means no
  denial was observed. Type 0 is an EPS mobility management cause and
  type 1 is manufacturer-specific. A bare denial has `cause=unknown`.
  A previously reported code remains available if later notifications
  omit the reason. Stop, restart or reboot clears the session history.

#### Cell and channel scan

Run `lte cellscan` from the Walter USB console while monitoring to pause
LTE, enter airplane mode and run a full `AT+SQNINS=0` scan. Allow up to
ten minutes plus modem setup. Keep the board powered. The bridge
reinitializes the modem with automatic selection and the session APN after
the scan. This restarts radio counters and may change the IP address.

Poll `lte cells` for the last scan. Entries are unique PLMN@EARFCN pairs.
A network ID of 000000 is unidentified. The row count includes duplicates.
Check `invalid` and `truncated` for skipped rows. Results are published
after the scan finishes. Confirm registration separately with `lte`.
The scan does not set a frequency preference or lock to an operator.

#### Manual registration test

With LTE monitoring active, `lte test` queues a single disruptive test of
Verizon (311480) followed by T-Mobile (310260). Use `lte test att` for
AT&T (310410) alone. The modem chooses the channel. Compare `cell` in
`lte results` with the PLMN and EARFCN in `lte cells` before attributing
an attempt to a specific frequency. Run only when an outage is
acceptable. Keep Walter powered until restoration finishes. USB and Pico
commands remain available. Use `lte results` to read progress and the
latest two results without restarting the test. During each attempt the
state displays the requested PLMN. Each attempt can take several minutes.

The reported command result, registration, rejection, IPv4 address and
operator readback are separate observations. An OK alone does not confirm
attachment. Compare the before and after extended error reports because
a previous cause may persist. The worker requests automatic selection at
the end, even after a manual error. Check for `restore=[+COPS: 0` and
`state=monitoring`. If interrupted or restoration fails, restart LTE with
`lte start` after reboot or from the failed state. Save results before
stopping LTE or restarting Walter.

### Pico status

You can also enter `status` and `usb` in a 115200 8N1 terminal on Walter USB-C.
Run the `check.py` tests on the PC.

| Status | Meaning |
| --- | --- |
| `pico=1 ms=...` | A checked reply from the Pico, with uptime in milliseconds |
| `uart bad overflow` | Valid requests, invalid frames and dropped UART ring bytes since boot |
| `w5500=4 ready=1` | SPI version register and an open MACRAW socket |
| `link speed duplex` | Physical Ethernet link, Mbps and negotiated duplex |
| `dhcp ip gw` | Lease, address and gateway. Wait for `dhcp=1` before testing UDP |
| `rx tx errors` | Ethernet frame counts and driver errors |
| `host=1 attach=1 hub=1` | Host enabled, root device electrically detected, hub configured |
| `devices serial` | Configured non-hub devices and mounted serial interfaces |
| `mounts removals` | Serial attachment and removal counts since boot |

Ethernet uses a stable locally administered MAC and DHCP hostname
`baudguard-pico`. Ping its current lease. For a data test the PC opens a
temporary UDP socket. Walter directs the Pico to accept one datagram from
that address and port. The PC sends 256 random bytes and compares them
against what Walter received. A different 256-byte reply travels back via
Walter and the Pico. This works across the two tested private VLANs when the
workstation sends first. No permanent network listener is required.

`usb` lists `hub:port:vid:pid`, `dev:port:vid:pid` and, after each supported
device, `serial:handle:baud:available`. Port zero is the root. The eight-digit
hex handle changes on reconnect. Always list again after reset or hotplug.
When the adapter supplies a readable USB serial string, the Pico adds
`id:handle:fingerprint:interface`. The fingerprint is 64-bit FNV-1a over
the UTF-16LE serial payload. It is only for label lookup. Serial commands
still require the current handle.
The [bench results](../../docs/validation.md#standalone-bench-results--2026-12-31) include physical FTDI enumeration and Ethernet traffic.
The host enables CDC ACM, FTDI, CP210x and CH34x through the pinned TinyUSB
drivers. Specific VID/PID support depends on those drivers. One hub and four
interfaces are configured. Concurrent throughput is unqualified. The bench
console polls bounded buffers and is intended for interactive use.

```sh
# Substitute the handle from the current usb listing.
python terminal.py -p "$PORT" 1234abcd --baud 115200
# Only for an isolated adapter with its own TX and RX looped together.
# Disconnect any attached equipment first. This sends arbitrary binary data.
python check.py -p "$PORT" --loopback 1234abcd
# Also stream 1 MiB, compare every byte and restore the initial baud rate.
python check.py -p "$PORT" --loopback 1234abcd --stream-bytes 1048576 --baud 230400
```

Exit the terminal with Ctrl-]. There is no local echo. Only use a trusted
device for interactive terminal output. The driver requests 115200 8N1 at
mount and does not request DTR or RTS assertion by default. Some CDC devices
require `lines HANDLE 1`. Line changes can reset equipment. A write confirms
queue acceptance, not delivery. A timeout after writing has uncertain status.
Do not automatically retry.

| Walter console command | Effect |
| --- | --- |
| `walter` | Identify the local application without contacting the Pico |
| `link stats` | Walter receive errors, invalid and stale replies, timeouts and last timeout byte count since boot |
| `status`, `usb` | Read the status or USB inventory |
| `read HANDLE` | Consume up to 256 bytes as lowercase hex |
| `write HANDLE HEX` | Queue 1–256 bytes and report the count |
| `baud HANDLE RATE` | Request a supported rate from 1200 to 230400 |
| `lines HANDLE MASK` | Set bit 0 for DTR and bit 1 for RTS |
| `udp IP PORT` | Select one RFC1918 peer, port 1024–65535, for five seconds. Returns the local port |
| `recv`, `send HEX` | Consume one received datagram or send one datagram of up to 256 bytes |

The inter-board link uses 2.5 Mbaud 8N1, one request at a time. Each line
carries `?` or `!`, eight hex sequence digits, a space, the payload, `*`,
four CRC-16/CCITT-FALSE hex digits and LF. Binary data stays hex encoded.
Walter checks direction, checksum and sequence and times out after 750 ms.
The UART receive interrupt runs from RAM and triggers at 32 of 128 bytes.
Compare Walter's `link stats` with Pico's `bad` and `overflow` in `status`
to distinguish lost replies from damaged requests.
Only its local USB parser recognizes SWD commands. This bench protocol is
separate from the A15 health-monitor payload.

Both boards must use the same LINK_BAUD. Update them together. After a
Pico-only update, Walter can still use SWD even if status requests time
out. With forwarding off, use `link test` to exchange 12 full-sized
synthetic hex payloads with the Pico. Its kbps result counts the decoded
payload in both directions over the entire round trip, including framing
and processing time. The test never sends packets to the network.

## Runtime network settings

Use `lte connect APN` to reconnect on the provider's APN with automatic
network selection, or `lte stop` to take the modem offline. Set the Pico
with `net dhcp` or `net static ADDRESS PREFIX GATEWAY` using a numeric
prefix and 0.0.0.0 for no gateway. Read `status` for mode, ip, mask and gw.
Stop forwarding before changing settings. Unpaired boot defaults are simbase and
DHCP. Enrolled boards load the saved APN and Ethernet settings from Walter NVS on boot.

## Single VLAN

The portal preserves existing VLAN and MTU values when saving other settings.
New devices default to untagged Ethernet at MTU 1500. For temporary console
tests use `net vlan 307 dhcp` or `net vlan 307 static 192.168.247.1 30 0.0.0.0`.
Optionally insert
`mtu BYTES` before the address mode, as in `net vlan 307 mtu 1496 dhcp`
or `net mtu 1400 static 192.168.247.1 30 0.0.0.0`. Walter uses the shorter
`vid` alias for `vlan` in saved profiles. Omission selects 1500.
Use the existing untagged commands to clear the tag. Check `status` for
`vlan=0` (untagged) or the configured ID (1–4094). The Pico waits for
Walter's profile before starting DHCP after reset.

The Pico inserts one 802.1Q tag on transmit and strips a matching tag
before lwIP or gateway capture. It rejects other VLAN IDs, stacked tags
and untagged data when tagging is enabled. Untagged mode rejects tagged
data. The discovery listener sees the original frames independently.

**IP MTU** defaults to 1500 bytes for both tagged and untagged Ethernet.
Choose 576–1500 bytes. The value includes the IPv4 header and excludes
Ethernet headers, the optional four-byte tag and the frame checksum.
Changing VLAN does not change a custom MTU. The active MTU comes from
the Pico. Changes restart addressing and may interrupt forwarding.
If full-size tagged packets fail, try 1496 on both ends. The LTE path
may have a smaller MTU. This setting does not change client devices.

## Passive Ethernet discovery

Walter persists **Listen for LLDP and CDP** separately from addressing and
forwarding. Run `status` on the USB console to check `discovery`, the actual
socket mode `mr` and the snapshot version `neighbors`. Run `neighbors`
to read decoded JSON. The Pico boots with MFEN enabled (0x84). Walter
applies the saved setting and restores it after Pico restarts. With
discovery enabled, socket 0 uses MACRAW without MFEN (0x04). Only local,
broadcast and discovery destination frames pass the early software check.
Discovery frames bypass lwIP and the gateway.

The Pico stores one bounded entry per protocol, handles up to two VLAN
tags, validates CDP checksums and expires neighbors on their advertised
hold time. MAC and IPv4 management addresses are decoded when present.
Opaque labels are limited to printable ASCII, with unsafe wire characters
replaced. Walter sends snapshots on advertisements, expiry and reconnect.
The dashboard refreshes their ages between reports.

## Isolated LTE gateway test

Use a direct cable between the W5500 and an unused Linux Ethernet adapter.
Use **Network → Ethernet port** to set the static address below and enable
the LTE gateway. The address is an example. Any usable static or DHCP
address remains in effect while forwarding. DHCP requires a separate server.
Keep the serial terminal trusted.
The laptop supplies test traffic, with no host IP forwarding or NAT required.

| Endpoint | Address |
| --- | --- |
| Pico W5500 example static address | 192.168.250.1/30 |
| Laptop wired adapter | 192.168.250.2/30 |
| Internet traffic | IPv4 unicast, ICMP echo and all TCP/UDP ports |

The Pico handles ARP and local echo. It queues eligible IPv4 packets for Walter
to collect over the framed UART link. Walter applies the same filter and uses
lwIP NAPT on a virtual LAN interface with PPP over the modem UART as its default
route. Replies traverse the reverse path. Both boards reject IP options and
fragments. The test route uses MTU 1280 to limit TCP segment size. Avoid shared
networks because any on-subnet client can use the gateway.

Set IFACE to the dedicated NIC and PORT to Walter. Confirm subnet, priority
and routing table are unused before adding these temporary Linux settings.
The policy route applies only to explicitly source-bound tests. Verify the
unbound lookup continues to use the normal uplink.

```sh
export IFACE=eth1 PORT=/dev/ttyACM0
ip -4 route show table all
ip rule show
sudo ip address add 192.168.250.2/30 dev "$IFACE"
sudo ip route add table 25250 192.168.250.0/30 dev "$IFACE" src 192.168.250.2
sudo ip route add table 25250 default via 192.168.250.1 dev "$IFACE" mtu 1280
sudo ip rule add pref 25249 from 192.168.250.2/32 lookup 25250
ip route get 1.1.1.1
ip route get 1.1.1.1 from 192.168.250.2
```

Both MCUs need the updated gateway firmware. For a USB-only test with
dashboard forwarding disabled, configure the port before starting.
Wait for home or roaming registration and an IPv4 address, then start a
single session. The test consumes cellular data.

```sh
python3 bridge.py -p "$PORT" lte
python3 bridge.py -p "$PORT" gateway start
python3 bridge.py -p "$PORT" gateway
# Once online
sh gateway-test.sh
# Additional IPv4 traffic through LTE
curl -4 --interface 192.168.250.2 --noproxy '*' https://example.com/
python3 bridge.py -p "$PORT" gateway stop
python3 bridge.py -p "$PORT" gateway
```

Run `python3 bridge.py -p "$PORT" lte baud` to read the detected boot
rate, verified active modem baud and fast-mode support. For PPP the modem
task requests 921600 baud with hardware flow control, then reads back the
speed over the new link. On failure it verifies the original 115200 rate
before dialing. A modem reset can retain the last rate, so initialization
probes both rates and attempts to restore 115200 for AT monitoring. These
settings are independent of the Walter USB console and Pico UART.

The dashboard saves **Enable LTE gateway** in Walter NVS. It remains
enabled until cleared. There is no server heartbeat timeout, volume cap or
port allowlist. Forwarding waits for a usable LAN address and PPP, then
uses the current LAN IP and subnet mask on both boards. On lease change
or link loss, queued packets are discarded and the NAT interface is rebuilt
when the link is ready. A local USB test started with `gateway start` is
runtime-only. Use `gateway stop` to end that test. For persistent settings
clear the dashboard checkbox and save. The `gateway` command reports `elapsed_s` since start
and 32-bit byte counters which wrap at 4 GiB. Serial bytes include framing and
exclude carrier overhead. Use the provider's numbers for billing. The
`up` and `down` counters measure IP bytes presented to the stack and queued
for return. Drops exclude packets filtered at the Pico. A two-second Pico
lease protects against a missing Walter. When supported, the modem UART uses
TS 27.010 basic mode with PPP on channel 1 and a CESQ query every 30 seconds
on channel 2. The local `signal` command includes measurement age and CMUX
state. `gateway` shows multiplexing stage (6 while polling) and framing
errors. Plain PPP retains the last pre-dial reading with its original age. Enrolled units keep PPP active for management after forwarding stops.
A new session requires another explicit start. This prototype lacks remote
authorization, production console scheduling and automatic WAN failover.

Remove only the entries created above when finished with the bench.

```sh
sudo ip rule del pref 25249 from 192.168.250.2/32 lookup 25250
sudo ip route del table 25250 default via 192.168.250.1 dev "$IFACE"
sudo ip route del table 25250 192.168.250.0/30 dev "$IFACE"
sudo ip address del 192.168.250.2/30 dev "$IFACE"
```

## Rebuild and service

Use ESP-IDF 5.5.5 for ESP32-S3, the Arm bare-metal GCC toolchain with
newlib, CMake and Ninja. Set `PICO_SDK_PATH` to Pico SDK 2.2.0 with its
`lib/lwip` submodule initialized. BaudGuard pins [TinyUSB 0.22.0](https://github.com/hathach/tinyusb/releases/tag/0.22.0)
at `f13b33e5` in its own submodule for the Pico build and the native USB tests.
From the BaudGuard repository root, run the following commands.

```sh
git submodule update --init firmware/bench/third_party/tinyusb
cd firmware/bench
(cd walter && idf.py build)
cmake -G Ninja -S pico -B pico/build
cmake --build pico/build
sh tests/usb_sim.sh
```

Check `python bridge.py -p "$PORT" status` for `tinyusb=0.22.0` after flashing.
For comparisons, export `PICO_TINYUSB_PATH` with an absolute checkout path
before configuring a fresh build directory and running the simulator.
Unset the override and use the default build directory for the pinned release.

Back up both boards before replacing an app. Store the backups privately.
The Walter on this bench already had the ESP-IDF 16 MiB configuration,
factory app at 0x10000 and matching partition table. The following Walter
write is **only** for that layout. Use esptool 5 for the commands shown.
The previous Walter diagnostic can be restored by writing its saved app at
the same offset. That diagnostic attempts cellular registration.

```sh
umask 077
mkdir -p ../../walter-backups
esptool --chip esp32s3 -p "$PORT" read-flash 0 0x110000 ../../walter-backups/before-walter.bin
esptool --chip esp32s3 -p "$PORT" write-flash 0x10000 walter/build/walter_bridge.bin
python pico_swd.py -p "$PORT" backup ../../walter-backups/before-pico.bin
python pico_swd.py -p "$PORT" loader
python pico_swd.py -p "$PORT" install pico/build/bridge.bin --backup ../../walter-backups/before-pico.bin
```

Choose a fresh backup filename on each run. The backup operation reads the
first 2 MiB of Pico flash. The loader test resets the Pico and runs from
SRAM only. The loader disables the application watchdog while staging and
programming because an SWD reset can leave it counting. The bridge arms
it again on boot. Install requires a matching backup of every sector to be changed.
It checks the target IDs, verifies the RAM loader and staged application,
then erases and writes only the first sector-aligned image span (maximum
256 KiB). It compares flash before and after reset. Do not interrupt power.
An interrupted write has no automatic rollback. Keep SWD connected for
recovery. To restore the original bench app, save the current flash first
and use the first 256 KiB of the original backup as the install image. Only
that range is writable by this loader. The original must have a valid
flash-linked vector table and belong to this board.

```sh
# Offline checks with pyserial and the project TinyUSB submodule
sh tests/run.sh
```

The native USB test compiles the bridge’s USB handlers and the project’s TinyUSB
host stack with a simulated hardware controller. It enumerates a four-port
hub with CDC ACM, CP210x, FTDI and CH340 interfaces. It checks per-port data,
control transfers, a stalled request, hub removal and stale-handle rejection.
It cannot qualify the physical USB connection or the RP2350 PHY.

### Pico recovery and diagnostics

The Pico feeds a six-second hardware watchdog after USB, UART and Ethernet
polling finish. An adapter that simply receives no data will not reset the
board. A watchdog reset interrupts all serial handles and restarts Ethernet.
The SDK pauses the watchdog during debug halts.

Use `python bridge.py -p "$PORT" diagnostics` for the watchdog count, last
interrupted stage, last loop uptime in ms, last command category, low 16
bits of the handle and write length. These breadcrumbs use watchdog scratch
registers 0–3. They survive watchdog resets, not power loss. The last
command may have finished before the stall. Each `port:` record contains
the current handle, queued and read bytes, TX completion and RX callback
counts, busy responses, failed controls, TX wait timeouts, CP210x pending
flag, free TX bytes and available RX bytes. FTDI status packets also cause
RX callbacks. TX completion only confirms a USB transfer.

Keep the CDC TX and RX FIFO sizes equal for compatibility. The TinyUSB
0.18.0 bundled with Pico SDK 2.2.0 allocates
both buffers using the TX size while initializing the RX FIFO with the RX
size. TinyUSB 0.22.0 corrects that allocation. The simulator exercises
more than two wraps on all four interfaces.
CP210x writes use transfers of at most 63 bytes to avoid a trailing USB
zero-length packet. The wait for prior completion is bounded to 120 ms
per command. A short write is never replayed automatically.

### Unattended serial loopback

Use `serial_soak.py` only with isolated TX/RX loopbacks. Keep the adapters
disconnected from real equipment throughout the run. The script needs
pyserial, pyotp, Playwright's Python request client and the operator JSON
file outside the repository. Use a private log directory.

```sh
umask 077
python serial_soak.py --site "$SITE" --device "$DEVICE" --credentials "$CREDENTIALS" \
  --port "$PORT" --summary "$LOGDIR/summary.json" --hours 8 --interval 30 \
  --loopback "$HANDLE1" "$HANDLE2" > "$LOGDIR/rounds.jsonl"
```

Each round checks management for open terminals, then uses Walter's local
debug link for distinct printable patterns cycling through 16, 63, 64,
65 and 256 bytes. The test skips busy or changed ports and by default keeps the original
handles. The optional `--resume-watchdog` mode checks for an increased
watchdog count, no recorded removals, all new handles and an exact match
of adapter fingerprints and hub locations with no open console or pending
input. It restores the original rates and waits until the next round to
resume. Results remain keyed to initial handles. The log records bindings,
USB counters before and after each probe, and cumulative Walter link errors. The check is a snapshot. Keep web consoles closed to
avoid racing a test already in progress. A dashboard failure skips a round.
The optional `--xfce` flag requires dbus-python and requests temporary
desktop idle inhibition. Keep the laptop powered and the lid open.
