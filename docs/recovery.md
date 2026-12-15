# Remote access and recovery

## Network boundary

LTE is the only uplink for enrollment, time sync, DNS, relay sessions, telemetry and updates. Provision credentials over a physical service connection. Leave Wi-Fi and USB networking disabled. The serial console must work without the Ethernet option.

The [rear ETH port](../hardware/README.md#management-ethernet) has three mutually exclusive roles. Walter enforces these rules in firmware. Keep the default route and BaudGuard’s DNS on LTE in every role. Never bridge interfaces, run a general proxy or fall back to the site LAN.

| ETH role | Permitted traffic |
| --- | --- |
| Off (default) | Keep ETH powered down. Block forwarding before initializing any interface, even if U12 retained Ethernet power through a restart. |
| Management | After commissioning, allow only authorized sessions to configured targets such as a switch SSH service. Bind connections to ETH, scope access by operator, target and port, verify host keys and keep credentials out of relay storage. Reject unsolicited inbound traffic. No forwarding or NAT. |
| Emergency gateway | Allow limited outbound IPv4 traffic from the site firewall through LTE and matching replies under the temporary grant below. No management sessions over ETH. |

When LTE is down, terminate remote management sessions, indicate loss of connectivity, keep recording locally within the buffer budget and retry LTE with backoff. Resume remote access only after reauthentication. An interrupted console session must not replay input.

### Emergency Internet gateway

**Disabled by default.** This proposed mode uses the optional WIZ850io and Walter’s modem. The serial console must remain reachable over LTE even when the site firewall is down.

```text
Selected site traffic → firewall WAN2 → BaudGuard ETH → Walter IPv4 NAT → LTE-M → Internet
Remote console        ↔ cloud relay  ↔ LTE-M         ↔ Walter         ↔ AVR or Pico
```

1. **Commission the link.** Confirm the SIM plan permits sharing. Connect ETH directly to a dedicated firewall WAN port. Configure a private static subnet with Walter as the next hop and one firewall peer. The firewall translates selected clients to its WAN address and controls site failover, DNS and traffic selection. BaudGuard supplies no DHCP or DNS service.
2. **Start explicitly.** Require a separate, authenticated operator grant for this device with a finite duration and traffic limits. Check LTE, relay health and console readiness first. Close any ETH management sessions and clear their routes before enabling forwarding. A cable, a site WAN failure or a stored configuration alone can never enable it.
3. **Restrict traffic.** Admit only the commissioned peer’s outbound flows to permitted Internet destinations and ports. Translate them on Walter and accept only matching replies. Block access to BaudGuard services, unsolicited inbound connections, port forwards and IPv6 transit. Keep the console relay independent of the forwarding rules.
4. **Return to off.** On operator stop, expiry, loss of authorization, relay or link loss, update or restart, block transit first. Discard queued transit packets, clear NAT state and temporary routes, then [shut down ETH](../hardware/README.md#management-ethernet). Use a local monotonic deadline. Never restore a grant on reboot or reconnect. Record the operator, start, stop reason, byte counts and drops without payloads.

### Console priority

**Console work always wins.** Service capture, live RS-232 and USB input and output, and the control traffic that keeps sessions reachable before history replay. All of these take precedence over gateway traffic. Reserve CPU time, buffers and queue space for the console even when no operator is connected.

Use the [Walter scheduling rules](../firmware/README.md#gateway-scheduling) to admit transit only from spare capacity. Report active or suspended status, reason and remaining time to the operator. If the console needs the whole link, gateway throughput may fall to zero.

Walter cannot preempt a packet already in the modem or reorder traffic at the carrier. Restrict downloads at the source where possible. If inbound traffic degrades console service, stop forwarding and clear the mappings. Require a fresh grant after shutdown. Verify [both directions under load](validation.md#emergency-gateway-tests) before offering this mode.

## Console sessions

1. Walter initiates an outbound connection over LTE using a unique device identity. No public listener or routable cellular address is required.
2. The dashboard authenticates an operator with MFA. Scope grants by organization, device and port. Use short-lived credentials, revocation and one active writer per port. Make read-only access explicit.
3. Establish an authenticated end-to-end encrypted session between client and device. Pin device identity during enrollment and bind operator authorization to the session. Use reviewed protocols. The relay should forward ciphertext and store only required routing and audit metadata.
4. Close idle sessions and release write leases on disconnect. Never replay queued keystrokes after reconnect. Audit access, break requests, updates and power actions without recording credentials or terminal contents.

The browser still handles sensitive data. A compromised service delivering browser JavaScript could capture it. Decide whether higher-trust installations require a signed standalone client or a customer-hosted UI. Resolve enrollment, ownership transfer and key recovery before a field trial.

Keep console history bounded in RAM, separate by port and readable only with authorization. Do not upload background logs by default. Network congestion must not block local capture. Show dropped data and gaps spanning restarts. Measure idle heartbeat costs and interactive latency with the real SIM.

## Update sequence

Walter programs the AVR via its [dedicated UPDI pin](https://developerhelp.microchip.com/xwiki/bin/view/software-tools/programmers-and-debuggers/avr-updi-info/). The four external UARTs remain independent. The [A12 interface](../hardware/README.md#walter-and-the-power-boundary) routes the 3.3 V UART through U6. RX senses UPDI through the buffer and TX drives it through R19 at 4.7 kΩ. Before enabling U6 group 2 verify U12 P2 low and release SWD. Verify echo handling, timing and line contention. Keep the remote programmer disabled when using the J4 reference, UPDI and ground header.

- Sign a release manifest binding each image hash to its processor, board revision, version and compatible peer versions. Keep signing keys outside the repository and relay. Reject incompatible updates before erase.
- Download locally over LTE and verify first. Reserve Walter application slots and storage for current, known-good and recovery peer images. Verify partition sizes against actual builds.
- Update one processor at a time with an overlapping protocol version. Use [ESP-IDF OTA rollback](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/ota.html) and check the updated processor’s own health and applicable peer handshake. Walter can accept its image and keep LTE and serial available with the optional USB host missing or failed.
- For an AVR update, warn users, drain active writers, check power and identify the chip. Program and verify flash, leave fuses and locks alone, then restart and check the protocol version. All four RS-232 consoles lose capture during AVR programming. Record that gap.
- Journal the update phase across resets. Retry an interrupted AVR flash from a verified local copy even without LTE. Restore the known-good image on health-check failure. Bound retries and retain service access.
- Walter must boot and reach LTE with a blank, missing or hung AVR. Keep power enable and reset independent. Continue [progress-based watchdog servicing](watchdog.md#recovery-policy) during updates and bound each stage. Test factory programming from blank only after confirming the target signature.

### USB controller recovery

Run [background discovery](../firmware/README.md) on every build. A low P0 before P4 rises is normal. If P0 stays low after requesting power, isolate the link, switch the USB branch off and report the inventory mismatch when applicable. Report hub and console health separately. Never erase a silent controller on a missed probe.

**Reset choices.** Stop USB writers and drop queued input first. Hold IO4 high and P2 low. Pulse P3 high to pull Pico RUN low without removing hub DC. For a shared cold restart use `bg_usb_request_cycle` with the monitor in control. P4 drops both branches. Check [the physical discharge tests](validation.md) before relying on the planned delay. Require a fresh application handshake and new hub enumeration after a restart.

**Remote reprogramming design.** The [Pico 2 DEBUG pads](https://datasheets.raspberrypi.com/pico/pico-2-datasheet.pdf#page=19) reach Walter through J14 and U13. The RP2350 flash algorithm, Walter SWD driver, staging, transport and rollback still need implementation. UART is for the application protocol. The hub cable stays in place during SWD.

1. Authorize a Pico update and verify board identity, signed manifest, local image and rollback copy. Check storage against the actual binaries. Journal the stage. Lock out AVR programming and ordinary USB access. Use `BG_CONTROL_UPDATER` and take exclusive ownership of the [control expander](../hardware/README.md#control-expander), UART, IO4, IO16, IO17 and IO18. Keep LTE, WDI and AVR SPI service running.
2. Hold IO4 high, IO16 high (UPDI disabled), P2 low and P3 low. Keep P4 high, verify both P5 and P7 high and wait for stable P0. Abort on control or power fault. While the monitor is suspended, the updater must sample P5 and P7, persist the affected branch, isolate UART and SWD, clear P4 and enforce service lockout on either fault.
3. Suspend UART frames, disable ROM/application log forwarding and park Walter TX high. Configure IO17 as SWCLK and IO18 for bidirectional SWDIO, initially released. Assert P2 then pull IO4 low. U13 passes both UART and SWD. Confirm debug target and flash geometry before erasing. Respect debug restrictions. Leave OTP untouched.
4. Program and verify by readback. Release IO18, isolate with IO4 high and clear P2. Verify the latch before reassigning those pins or enabling UPDI. Pulse P3 high then release it. Hand back to the monitor with P4 high. Require the new version and protocol handshake. Verify re-enumeration before reopening USB access.
5. On interruption, boot Walter with IO4 and IO16 high. Reconcile U12 and the journal before changing power. Bound retries from a verified local copy. Restore the previous image on failed health checks and flag unresolved USB downtime. Leave the serial path available. For local repair power down the carrier before removing the Pico.

Validate both programmers on socketed hardware before relying on unattended recovery.
