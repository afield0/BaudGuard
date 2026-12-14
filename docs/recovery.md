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

Walter programs the AVR via its [dedicated UPDI pin](https://developerhelp.microchip.com/xwiki/bin/view/software-tools/programmers-and-debuggers/avr-updi-info/). The four external UARTs remain independent. The [A4 interface](../hardware/README.md#walter-and-the-power-boundary) routes the 3.3 V UART through U6. RX senses UPDI through the buffer and TX drives it through R19 at 4.7 kΩ. Verify echo handling, timing and line contention. Keep the remote programmer disabled when using the J4 reference, UPDI and ground header.

- Sign a release manifest binding each image hash to its processor, board revision, version and compatible peer versions. Keep signing keys outside the repository and relay. Reject incompatible updates before erase.
- Download locally over LTE and verify first. Reserve separate ESP application slots and storage for current, known-good and recovery AVR images. Verify partition sizes against actual builds.
- Update one processor at a time with an overlapping protocol version. Use [ESP-IDF OTA rollback](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/ota.html) and check the updated processor’s own health and applicable peer handshake. Walter can accept its image and keep LTE and serial available with the optional USB host missing or failed.
- For an AVR update, warn users, drain active writers, check power and identify the chip. Program and verify flash, leave fuses and locks alone, then restart and check the protocol version. All four RS-232 consoles lose capture during AVR programming. Record that gap.
- Journal the update phase across resets. Retry an interrupted AVR flash from a verified local copy even without LTE. Restore the known-good image on health-check failure. Bound retries and retain service access.
- Walter must boot and reach LTE with a blank, missing or hung AVR. Keep power enable and reset independent. Continue [progress-based watchdog servicing](watchdog.md#recovery-policy) during updates and bound each stage. Test factory programming from blank only after confirming the target signature.

### USB controller recovery

Use [background USB discovery](../firmware/README.md) on every assembly. If P0 is low, leave UART disconnected and exclude the DevKit from updates. A powered but silent unit may need explicit recovery. Never enter the ROM downloader or reset the target solely because a probe timed out. Pass exclusive control to the updater during an authorized operation. Suspend probing and keep the AVR and LTE tasks running. Return control to the monitor after normal boot and require a fresh handshake before enabling hub VBUS.

The carrier provides a hardware path to the [ESP32-S3 ROM downloader](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/boot-mode-selection.html). Firmware still needs a Walter adapter for [ESP Serial Flasher](https://github.com/espressif/esp-serial-flasher) that drives the [I²C control bits](../hardware/README.md#usb-control-expander) for reset and boot. Verify the target’s download-mode policy and image compatibility before provisioning irreversible eFuses.

1. Verify and stage the signed USB image and recovery copy locally. Confirm space for the actual binaries. Stop USB writers and suspend normal UART frames. Leave AVR capture running.
2. Turn off P4, wait for TP10 to discharge and confirm the hub releases D+ and D−. Disable Walter UART0 logging, set TX idle high and drive Walter IO4 low to enable the link. Check the [DevKit bridge modification](../hardware/README.md#usb-host-and-recovery-link).
3. Set P3 high to hold EN low. Set P2 high to ground GPIO0. Release P3, keeping P2 asserted while the target samples its straps. Leave GPIO46 open. Release P2 after boot and synchronize at 115200 8N1. Check the detected target against the manifest before writing.
4. Program the specified offsets, verify the image and reset with P2 low for normal boot. Reject stray ROM log bytes. Require the application version and protocol handshake before restoring P4 and enumerating the hub.
5. On interruption, read back U12 and the update journal. Resolve any held reset or boot request and retry from verified local storage with a bounded retry count. Keep VBUS off if the application fails. Report USB downtime independently of the four AVR channels.

No remote update path is proven yet. Validate the AVR DA flash controller protocol, readback and power-loss behavior on a socketed prototype before relying on unattended recovery.
