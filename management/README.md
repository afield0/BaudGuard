# BaudGuard management dashboard

One operator can manage multiple Walter/Pico pairs. Select a device to view
traffic and signal history, then open **Network** for addresses, settings and
gateway controls. **Theme** saves Light, Graphite, Paper or System in the
current browser. The **Console** tab opens a live USB serial terminal.

## Shared serial console

Select a device, open **Console**, choose a USB adapter and baud rate and
click **Connect**. Type in the terminal. Use **Enter sends** for CR, LF
or CR + LF. Backspace can send DEL (7F, default) or BS (08). The terminal shows
received bytes without local echo. Refresh ports after reconnecting a
USB adapter because a new mount receives a new handle.

Choose **Rename** beside the adapter to save a name or clear the field to
remove it. Names live in the dashboard database and follow the USB interface
across hub ports, reboots and managed devices. Renaming leaves the terminal
and baud rate alone. The lookup uses USB vendor and product IDs, a serial
fingerprint and the interface number. Adapters without a reported serial
remain usable by handle. Identical cloned serials cannot be distinguished
across devices. When two matching identities appear in one scan, naming is
disabled for both.

The shortcut row sends Ctrl+C, Escape, Tab, arrows and Enter. **More keys**
includes line editing, navigation, XON/XOFF and network console escapes.
Ctrl+Shift+6 sends 1E and the escape followed by x sends 1E 78. These
are serial bytes. A physical UART BREAK is a separate hardware operation.

**Send line / hex** lets you edit before sending over LTE. Line appends
the selected ending, Text sends UTF-8 without an ending, and Hex bytes
sends exact byte pairs such as `00 FF 0D 0A`. Drafts are visible, so use
the terminal for passwords. **Copy** or Ctrl+Shift+C copies the terminal
selection. **Save text** downloads the rendered screen and available
scrollback as plain text. **Clear** clears only your browser's display
and scrollback. It sends no keystrokes to the remote device.

Any signed-in browser can join the same port, see new output and type.
Input from multiple browsers can interleave. The first connection sets
the baud rate, which is shared by all browsers on that port. The adapter
keeps its speed after disconnect. Closing the last session stops reads.
Other adapters have independent sessions. Avoid simultaneous local USB
reads on a shared port because they consume data from the same FIFO.

Console traffic travels through the existing authenticated device WebSocket.
The browser opens a separate same-origin WebSocket using the operator session.
The server checks session expiry while connected and keeps bytes in bounded
memory queues. The browser sends keystrokes immediately and allows up to
four writes and 256 bytes awaiting acknowledgment per browser. This keeps
typing responsive without locally echoing passwords or other input.
The service stores no terminal history. Output may be lost on sustained
bursts above LTE throughput. TX counts bytes accepted by the adapter queue.
Check the target after an unconfirmed write. Reconnecting never replays it.
The browser has no route to Walter setup, raw modem commands or SWD.

Terminal rendering uses the bundled xterm.js 5.5.0 browser assets under
the MIT license in `xterm.LICENSE`.

## Enroll a device

1. Install the [bench firmware](../firmware/bench/README.md) on both
   boards. Connect the LTE antenna and insert a working LTE-M SIM.
2. In **Add device** choose a unique ID. Select DHCP or a static Ethernet
   address, prefix length and optional default gateway. Select **Generate
   management key**. The dashboard shows the device key once. Keep it private.
3. Open Walter’s USB serial console in a terminal at **115200, 8N1**, no
   flow control. Turn off local echo and session logging. The terminal needs
   no Internet access, project checkout or special software.
4. Type `setup` and press Enter. Answer each prompt on its own line.
   Enter retains a bracketed value. Use `/cancel` to discard the draft.
   Inactive setup expires after five minutes.

   | Prompt | Input |
   | --- | --- |
   | APN | Provider APN, such as `simbase` |
   | LTE operator | `auto` recommended, or a 5–6 digit MCC+MNC to lock to one LTE-M network |
   | Management hostname | DNS name only, such as `dashboard.example.com`. Walter uses WSS on port 443 |
   | Device ID | Exact ID from the dashboard |
   | Management key | Paste the private 43-character key. Walter never echoes it |

5. Check the summary and type `save`. Walter persists the settings and restarts.
   It authenticates directly over LTE. Activate a new key within 24 hours.
   Check **Direct LTE online** and the Ethernet addresses under **Network**.
   The serial terminal can be disconnected if the boards have separate power.

Use `cloud` for connection diagnostics and `cloud show` for non-secret
settings. If an operator lock prevents registration, run `setup` again
and select `auto`. The APN and carrier are set locally over USB. The management
API rejects remote changes to these settings. Keeping the same hostname and ID allows the key
prompt to be left blank. Changing either requires a new key.

Use **Network → Replace management key** if a key expires or needs rotation.
This invalidates any unused key. The current active key remains valid until
the replacement signs in. For immediate revocation, **Remove device** also
deletes settings and history from the live database. Add the ID again
to start fresh. Removal does not wipe the board. The local command
`cloud clear` clears the saved profile and restarts in unpaired mode.
Protect physical access. This bench build uses NVS without flash encryption.

## Ethernet port

Open **Network → Ethernet port**. Choose either DHCP or static IPv4. The
optional upstream router belongs to the Ethernet configuration. The modem
remains the management uplink.

**Enable LTE gateway** is independent of address assignment. Select or
clear the checkbox and click **Save settings**. Check the reported state
after the device acknowledges the change. An offline device continues
using the last settings it received until it reconnects.

Walter saves forwarding and Ethernet settings in flash. The default is off.
Once enabled, forwarding resumes after reboot, LTE or link recovery, or
DHCP lease changes. Closing the dashboard or losing contact with the
management server does not disable it. Disable forwarding and verify the
device reports it off before removing a device from the dashboard.

Set the client's default gateway to BaudGuard's Ethernet IP. DHCP mode
requires an existing DHCP server. Reserve BaudGuard's IP to keep it stable.
BaudGuard does not assign addresses or DNS settings to clients. See the
[isolated cable example](../firmware/bench/README.md#isolated-lte-gateway-test).
Hosts on the attached subnet can route through the SIM while enabled.
Use a trusted network and account for SIM data usage. No volume cap applies.

## Connected switch

Under **Network → Ethernet port**, check **Listen for LLDP and CDP** and
save. The setting is off by default and persists on Walter. **Overview →
Connected switch** shows the last valid advertisement for each protocol
and the MAC filter state reported by the W5500. No DHCP lease, static
address or LTE forwarding is required to listen. Management still uses LTE.

The listener sends no discovery requests or advertisements. Enabling it
disables the W5500 MAC filter to receive multicast frames. The Pico
discards unrelated frames in software. Disabling it restores hardware
filtering and clears live neighbors. Switching modes reopens the MACRAW
socket and can briefly drop frames. Busy Ethernet segments can increase
SPI and CPU load.

The two reports may describe the same switch. Only advertised fields are
shown. Port and chassis changes increment a counter per protocol while
the entry is live. TTL expiry, a shutdown advertisement, link loss and
disabling the listener remove the affected entries. Advertisements are
unverified network data. Their details are included in the server’s
24-hour telemetry history.

## Sign in

On the bench laptop open `~/.config/baudguard/operator.json` privately.
Save `password` in a password manager. Add `totp` to an authenticator as a
manual time-based setup key (six digits, 30 seconds). After confirming the
login, secure the recovery copy separately and remove the combined file
from the laptop. Never paste the login file in a
ticket, terminal transcript or repository.

Each browser has an independent session that expires after about an hour
of inactivity. Interacting with the visible dashboard or typing in a
terminal renews the browser cookie and the matching SQLite session at most
once per minute. Background polling and serial output alone do not renew it.
Signing out affects only that browser. SQLite stores session fingerprints and expiry times across
service restarts. Changing the operator password hash or authenticator secret
invalidates existing sessions. A used authenticator code cannot be reused.
The server rejects unauthenticated status and device access. Cloudflare
terminates TLS and can see console traffic. Use trusted bench equipment
and avoid entering secrets on a shared terminal.

## Data path

Pico → Walter ESP32-S3 → PPP over LTE-M → authenticated WSS on port 443 →
Cloudflare → IPv6 HTTP/2 tunnel → server loopback port 8000 → FastAPI and SQLite.

Walter gets DNS through PPP, synchronizes time with SNTP and validates
the server certificate and hostname using the ESP-IDF CA bundle. It sends
reports about every five seconds. A closed connection or a 45-second gap
marks the device offline. The database retains 24 hours of readings.
Walter uses separate CMUX channels for PPP and radio queries when supported.
It requests RSRP and RSRQ every 30 seconds. A boot ID and measurement uptime
identify each reading, so replaying a cached reading never extends the graph.
Plain PPP can only report the last pre-dial measurement and its age.
Carrier and registration are from the last pre-dial reading. LTE IPv4 is
from PPP. The gateway counters exclude device management traffic.

## LTE and gateway traffic

The two rate charts and signal history share a 10-minute, one-hour or
six-hour window. LTE counts PPP bytes in both directions, including framing,
device management, serial consoles and forwarded traffic. CMUX headers and
radio overhead are excluded. These totals reset on redial. The gateway is
a subset of LTE usage, so do not add the two charts together.

The gateway chart measures forwarded IP traffic. Download
and upload are from the wired peer's perspective. A point is the change
in Walter's forwarded IP byte counters divided by elapsed gateway seconds,
in decimal kb/s. The MB totals are session counters, including IP headers.
They can differ from file sizes and SIM billing. Each counter wraps at 4 GiB.
Missing samples, disconnects, resets and gaps longer than 20 seconds break
the line. Old reports without gateway fields still support signal history.

## Deployment

Keep deployment files outside Git. The example hostname and all-zero tunnel
ID are placeholders. Use a separate private copy of each configuration file.


### Server

The supplied systemd units target Debian 13 with python3-fastapi,
python3-uvicorn, python3-websockets, python3-pyotp, python3-argon2 and
cloudflared. Use one worker because device connections
are held in memory.

1. Install `server.py`, `network.py`, `index.html`, `app.js`, `style.css`,
   `console.js`, `xterm.js`, `xterm.css` and `xterm.LICENSE` in
   `/opt/baudguard`. Install the two service units in `/etc/systemd/system`.
2. Create a root-only `/etc/baudguard` directory. Set
   `BG_PUBLIC_HOST=dashboard.example.com` in `/etc/baudguard/site.env`
   with your public DNS name only. HTTP redirects use this fixed value.
3. For a **new server only**, run `provision.py` on a trusted laptop
   with pyotp and argon2-cffi installed. It creates a new
   `~/.config/baudguard` directory and writes sensitive server JSON to
   stdout. Redirect stdout to a new private file outside the checkout
   with umask 077. Transfer it securely to `/etc/baudguard/operator.json`
   on the server, mode 0600. Keep the login file private. Existing installations should retain their credentials
   and device ID.
4. Copy `tunnel.example.yml` to `/opt/baudguard/tunnel.yml`. Replace
   the UUID and hostname with your tunnel ID and the same public DNS name.
   The example uses IPv6. Change edge-ip-version to "4" for IPv4.
   Install the matching tunnel credential as `/etc/baudguard/tunnel.json`
   with mode 0600. Route your hostname to that tunnel in Cloudflare.
5. Run `systemctl daemon-reload` and
   `systemctl enable --now baudguard baudguard-tunnel`. Check
   `curl -fsS http://127.0.0.1:20841/ready` and verify the HTTPS login page.

### Upgrading

Back up SQLite before upgrading.
The first server startup migrates a legacy device and its samples once.
Keep the database across upgrades. Restoring a pre-removal backup can
restore access. For a fresh identity use the removal and enrollment
steps above. New servers start with an empty inventory.

## Testing

Run `python3 management/test_site.py` with the Python server dependencies,
websockets 15, Playwright and Chromium at /usr/bin/chromium. This uses
temporary credentials, synthetic data and a private database.
