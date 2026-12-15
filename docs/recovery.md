# Remote access and recovery

## Network boundary

LTE is the only uplink for enrollment, time sync, DNS, relay sessions, telemetry and updates. Provision credentials over a physical service connection. Leave Wi-Fi and USB networking disabled. The serial console must work without the Ethernet option.

The [rear ETH port](../hardware/README.md#management-ethernet) starts powered down on a cold boot. The proposed use is an authorized session to an explicitly configured management target, such as a switch SSH service. Keep the interface inactive until commissioned. Scope access by operator, target and port, verify the target host key and keep credentials out of relay storage. Bind these connections to Ethernet. Reject unsolicited inbound connections. No default route on ETH, packet forwarding, NAT, bridging, general-purpose proxy or site LAN fallback. This is a firmware design constraint. The hardware provides no such filtering by itself.

When LTE is down, terminate remote management sessions, indicate loss of connectivity, keep recording locally within the buffer budget and retry LTE with backoff. Resume remote access only after reauthentication. An interrupted console session must not replay input.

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
