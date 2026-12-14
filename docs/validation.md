# Prototype and launch gates

## Spend in stages

Start with a standard Walter, LTE antenna, SIM, one 3.3 V logic RS-232 breakout and a known console cable. Use an available supply and borrow a display if possible. The [standard Walter listing](https://www.crowdsupply.com/dptechnics/walter/) showed $77 during planning. Check current pricing. Get the 8 MiB option’s price, minimum order and lead time from DPTechnics before budgeting a production run.

| Gate | Evidence to collect before moving on |
| --- | --- |
| One port | With the site WAN disconnected, use a browser over LTE to read a complete boot log and interact with a lab console. Measure session latency, idle bytes per day, reconnect time and peak input current. |
| Four ports | Inject numbered, simultaneous full-duplex streams at 9600 and 115200 8N1. Exercise screen redraws, TLS reconnects and flash writes. Count sequence gaps, duplicates, framing errors and queue high-water marks. Require zero unexplained loss. |
| Processor isolation | Stream numbered data to all ports. Stall Walter’s I²C bus and check that SPI draining continues. Reset Walter alone and verify uninterrupted AVR capture within measured buffer capacity, explicit gaps beyond it and fresh panel state after boot. Reset the AVR alone and verify that Walter still updates LEDs, display and temperature. |
| Recovery | Remove LTE, stall SPI beyond the buffer budget, disconnect the display, hold the I²C bus low and boot with a blank AVR. Verify explicit gap reporting, independent network recovery and no unintended console output. Interrupt each processor’s update during download, erase, write and first boot. |
| Cold restart | Run the [watchdog bring-up gates](watchdog.md#bring-up-gates) and measure real loss at each baud rate. |
| Enclosure | Compare signal and sensor readings with case open, closed and rack mounted. Verify locator visibility, cable clearance, supply margin and sustained operation in a warm rack. |
| Pilot readiness | Run a multi-day soak, exercise tenant isolation and revoked credentials, test rollback, document restore steps and confirm the applicable evaluation and sales rules. Validate interest with demos and nonbinding feedback before ordering inventory. |

## US compliance questions

Keep separate records for the radio module and the assembled product. The [Walter datasheet, sections 11–12](https://quickspot.io/datasheet/walter_datasheet.pdf#page=16) identifies P000000100 and P000000118 as covered variants. The external Wi-Fi antenna version P000000119 needs separate review. Confirm the exact [grant for 2BDGUWALTER](https://fccid.io/2BDGUWALTER), fixed installation, 20 cm separation, antenna gains including cable losses, other transmitters, labeling and user instructions with the manufacturer.

Ask a US EMC lab for a written classification of the populated carrier sold alone and the assembled appliance. Include schematics, photos, intended customers, enclosure, serial cable lengths, power adapter and actual marketing description. External serial interfaces raise the [peripheral definition](https://www.law.cornell.edu/cfr/text/47/15.3). Check [authorization and subassemblies](https://www.law.cornell.edu/cfr/text/47/15.101) and [import exclusions](https://www.law.cornell.edu/cfr/text/47/2.1202) separately. A kit label or shipping from abroad does not establish an exemption.

Request separate estimates for module integration review, Class B [conducted](https://www.law.cornell.edu/cfr/text/47/15.107) and [radiated](https://www.law.cornell.edu/cfr/text/47/15.109) testing, reporting and retests. Include the external adapter and exercise all ports. Confirm the appropriate authorization path, responsible party and required records before commercial distribution. No compliance determination or lab quote has been obtained.
