# Prototype and launch gates

## Spend in stages

Start with a standard Walter, LTE antenna, SIM, one 3.3 V logic RS-232 breakout and a known console cable. Use an available supply and borrow a display if possible. The [standard Walter listing](https://www.crowdsupply.com/dptechnics/walter/) showed $77 during planning. Check current pricing. Get the 8 MiB option’s price, minimum order and lead time from DPTechnics before budgeting a production run.

| Gate | Evidence to collect before moving on |
| --- | --- |
| One port | With the site WAN disconnected, use a browser over LTE to read a complete boot log and interact with a lab console. Measure session latency, idle bytes per day, reconnect time and peak input current. |
| LTE-only boundary | Verify provisioning, boot, operation, recovery and update paths with no site network. Inspect interfaces and routes for LTE-only uplink, confirm Wi-Fi remains off and USB never enumerates as a NIC. Drop LTE during a session. Verify local capture continues, no fallback or watchdog loop occurs and reconnect requires authentication. |
| Live session | At 9600 and 115200 8N1, measure keystroke-to-echo latency during background output on other ports, display refresh and history replay. Check for duplicated input, unexpected breaks and cross-port leakage. |
| Reboot capture | Record representative switch and firewall boot transcripts locally from first byte through login prompt. Replay sanitized captures at original timing with Walter running and the browser disconnected. Reconnect and compare bytes, ordering and first and last lines. Require complete playback for supported traces. Record total bytes, peak queue use and longest drain gap. |
| Overload only | Saturate four ports at 115200 with numbered streams. Verify fair service, accurate gap indicators and recovery when traffic subsides. Lossless continuous capture at this rate is outside scope. |
| Processor isolation | Stream numbered data to all ports. Stall Walter’s I²C bus and check that SPI draining continues. Reset Walter alone and verify uninterrupted AVR capture within measured buffer capacity, explicit gaps beyond it and fresh panel state after boot. Reset the AVR alone and verify that Walter still updates LEDs, display and temperature. |
| Recovery | Remove LTE, stall SPI beyond the buffer budget, disconnect the display, hold the I²C bus low and boot with a blank AVR. Verify explicit gap reporting, independent network recovery and no unintended console output. Interrupt each processor’s update during download, erase, write and first boot. |
| USB host | Measure J12 with hub-only, carrier-only and both supplies. Check reverse current, attach inrush, fault detection and discharge. Identify each device by physical port and descriptor. Record endpoint and channel use as each console is connected, opened, disconnected and replugged. Reject unsupported classes. |
| Relay controls | Verify the four K1/K2 combinations by continuity before attaching equipment. Scope both drivers during cold start, profile changes, loss of 12 V, short dips and a Walter restart. Check for contact bounce, output contention, false breaks and unintended relay release. |
| USB recovery | Boot with a blank DevKit. Use Walter to program and verify a known image. Interrupt the flash and recover again. Verify UART isolation, no boot text on customer ports and unchanged relay state. |
| Cold restart | Run the [watchdog bring-up gates](watchdog.md#bring-up-gates) and measure real loss at each baud rate. |
| Enclosure | Compare signal and sensor readings with case open, closed and rack mounted. Verify locator visibility, cable clearance, supply margin and sustained operation in a warm rack. |
| Pilot readiness | Run a multi-day soak, exercise tenant isolation and revoked credentials, test rollback, document restore steps and confirm the applicable evaluation and sales rules. Validate interest with demos and nonbinding feedback before ordering inventory. |

## US compliance questions

Keep separate records for the radio module and the assembled product. The [Walter datasheet, sections 11–12](https://quickspot.io/datasheet/walter_datasheet.pdf#page=16) identifies P000000100 and P000000118 as covered variants. The external Wi-Fi antenna version P000000119 needs separate review. Confirm the exact [grant for 2BDGUWALTER](https://fccid.io/2BDGUWALTER), fixed installation, 20 cm separation, antenna gains including cable losses, other transmitters, labeling and user instructions with the manufacturer.

Ask a US EMC lab for a written classification of the populated carrier sold alone and the assembled appliance. Include schematics, photos, intended customers, enclosure, serial cable lengths, power adapter and actual marketing description. External serial interfaces raise the [peripheral definition](https://www.law.cornell.edu/cfr/text/47/15.3). Check [authorization and subassemblies](https://www.law.cornell.edu/cfr/text/47/15.101) and [import exclusions](https://www.law.cornell.edu/cfr/text/47/2.1202) separately. A kit label or shipping from abroad does not establish an exemption.

Request separate estimates for module integration review, Class B [conducted](https://www.law.cornell.edu/cfr/text/47/15.107) and [radiated](https://www.law.cornell.edu/cfr/text/47/15.109) testing, reporting and retests. Include the external adapter and exercise all ports. Confirm the appropriate authorization path, responsible party and required records before commercial distribution. No compliance determination or lab quote has been obtained.
