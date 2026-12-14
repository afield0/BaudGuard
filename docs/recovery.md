# Remote access and recovery

## Network boundary

Walter uses LTE for every network operation, including enrollment, time sync, DNS, relay sessions, telemetry and updates. Provision credentials over a physical service connection. No Ethernet, Wi-Fi association, setup access point, USB networking, packet forwarding or LAN fallback. The operator’s browser connects to the relay. BaudGuard exchanges serial bytes with the rack equipment and never routes IP traffic between the cellular connection and customer devices.

When LTE is down, indicate loss of connectivity, keep recording locally within the buffer budget and retry LTE with backoff. Resume remote access only after reauthentication. An interrupted console session must not replay input.

## Console sessions

1. Walter initiates an outbound connection over LTE using a unique device identity. No public listener or routable cellular address is required.
2. The dashboard authenticates an operator with MFA. Scope grants by organization, device and port. Use short-lived credentials, revocation and one active writer per port. Make read-only access explicit.
3. Establish an authenticated end-to-end encrypted session between client and device. Pin device identity during enrollment and bind operator authorization to the session. Use reviewed protocols. The relay should forward ciphertext and store only required routing and audit metadata.
4. Close idle sessions and release write leases on disconnect. Never replay queued keystrokes after reconnect. Audit access, break requests, updates and power actions without recording credentials or terminal contents.

The browser still handles sensitive data. A compromised service delivering browser JavaScript could capture it. Decide whether higher-trust installations require a signed standalone client or a customer-hosted UI. Resolve enrollment, ownership transfer and key recovery before a field trial.

Keep console history bounded in RAM, separate by port and readable only with authorization. Do not upload background logs by default. Network congestion must not block local capture. Show dropped data and gaps spanning restarts. Measure idle heartbeat costs and interactive latency with the real SIM.

## Update sequence

The ESP32 programs the AVR via its [dedicated UPDI pin](https://developerhelp.microchip.com/xwiki/bin/view/software-tools/programmers-and-debuggers/avr-updi-info/). The four external UARTs remain independent. The [A1 interface](../hardware/README.md#walter-and-the-power-boundary) routes the 3.3 V UART through U6. RX senses UPDI through the buffer and TX drives it through R19 at 4.7 kΩ. Verify echo handling, timing and line contention. Keep the remote programmer disabled when using the J4 reference, UPDI and ground header.

- Sign a release manifest binding each image hash to its processor, board revision, version and compatible peer versions. Keep signing keys outside the repository and relay. Reject incompatible updates before erase.
- Download locally over LTE and verify first. Reserve separate ESP application slots and storage for current, known-good and recovery AVR images. Verify partition sizes against actual builds.
- Update one processor at a time with an overlapping protocol version. Use [ESP-IDF OTA rollback](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/ota.html) and test connectivity and the peer handshake before accepting a new application.
- For an AVR update, warn users, drain active writers, check power and identify the chip. Program and verify flash, leave fuses and locks alone, then restart and check the protocol version. All four consoles lose capture during AVR programming. Record that gap.
- Journal the update phase across resets. Retry an interrupted AVR flash from a verified local copy even without LTE. Restore the known-good image on health-check failure. Bound retries and retain service access.
- Walter must boot and reach LTE with a blank, missing or hung AVR. Keep power enable and reset independent. Continue [progress-based watchdog servicing](watchdog.md#recovery-policy) during updates and bound each stage. Test factory programming from blank only after confirming the target signature.

No remote update path is proven yet. Validate the AVR DA flash controller protocol, readback and power-loss behavior on a socketed prototype before relying on unattended recovery.
