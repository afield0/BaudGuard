# Walter LTE-M registration check

On 1 January 2027, the Walter bench bridge read back APN `simbase` on
IPv4 context 1. The SIM reported READY. Its four EF_FPLMN slots were
empty at initialization. No SIM file writes were requested.

The Sequans modem reported UE8.2.3.1, LTE-M mode 1, CFUN 1 and operator
profile `standard`. The active LTE-M band list was 1, 2, 3, 4, 5, 8, 12,
13, 17, 18, 19, 20, 25, 26, 28, 66 and 85. The bridge did not change
the modem firmware, profile or bands.

| UTC, bench clock | Observation |
| --- | --- |
| Before 18:55:59 | One completed search pass. No registration or denial notification. CGATT 0, CGACT 1,0. |
| 18:55:59–18:56:03 | Host requested AT+CGATT=1. Modem returned +CME ERROR: no network service. CEER reported no EMM or ESM cause. |
| Before manual selection | Searching again. Approximate RSRP −102 dBm and RSRQ −13.5 dB. No serving cell confirmed. |
| 18:56:48–18:56:53 | Requested Verizon 311480. Phone failure. CEER changed from no cause to PLMN_NOT_ALLOWED and EMM_NOT_ATTACHED. |
| By 18:56:58 | Requested T-Mobile 310260. Phone failure. CEER unchanged, so this may be the prior cause. Automatic selection restored and verified with +COPS: 0. |

Times bound the observations at the USB client. They are not network
timestamps. No carrier registration, packet attachment, active context
or IPv4 address was observed. The modem did not support CSCON reporting.
The host sent the requests. Only modem signaling logs or network-side
traces could establish how far they progressed over the air.

See the [bridge commands](../firmware/bench/README.md#radio-and-packet-attachment)
for the polling and one-shot diagnostics.

## Cross-device SIM swap, 1 January 2027

Both devices attached after swapping SIMs and matching each APN.

| Hardware | SIM and APN | Observed LTE-M network | Data session |
| --- | --- | --- | --- |
| Walter, Sequans | Hologram, `hologram` | T-Mobile 310260, band 12, EARFCN 5035 | Roaming, CGATT 1, CGACT 1,1, IPv4 assigned |
| ESPNetLink, Quectel BG95 | Simbase, `simbase` | AT&T 310410, band 12, EARFCN 5110 | Attached, PPP connected |

The earlier Walter scan with Simbase showed Verizon and T-Mobile as
forbidden and did not list AT&T. Both modems can attach and both SIMs
work in at least one device. This test does not establish the cause of the
original pairing's failure or verify end-to-end Internet access.

Walter uses `lte start hologram` for this session. For the original pairing
use `lte start` on Walter and restore `config set APN hologram` followed by
`reboot` on ESPNetLink. ESPNetLink's APN is persistent.

## Walter channel verification with Hologram

The operator scan returned AT&T 310410, Verizon 311480 and 313100 as
available and T-Mobile 310260 as current. A separate full cell scan
returned six rows with no invalid or truncated rows. There were three
distinct PLMN and EARFCN pairs.

| PLMN | EARFCN |
| --- | --- |
| T-Mobile 310260 | 5035 |
| AT&T 310410 | 5110 |
| Verizon 311480 | 5230 |

Walter received the same AT&T channel observed earlier on ESPNetLink.
ESPNetLink was absent from USB during this scan. The two measurements
do not establish the same physical cell or simultaneous conditions.
The prior Simbase test used an operator scan only. Repeat both scans on
Walter with Simbase to compare like for like before drawing conclusions
about SIM filtering. Visibility does not confirm registration permission.

## Walter retest with Simbase, 1 January 2027

After the SIM swap back, the same full cell scan found AT&T 310410 on
EARFCNs 5110 and 5780, T-Mobile 310260 on 5035 and an unidentified entry
on 5035. Four rows were parsed without truncation. The SIM reported READY
and the modem read back APN `simbase` with profile `standard`.

The AT&T-only request at 19:25:59 UTC returned a generic phone failure.
No extended rejection cause was reported. The modem reported AT&T on
band 17, EARFCN 5780. The bridge verified automatic selection (+COPS: 0)
by 19:26:02 UTC. Subsequent monitoring showed roaming registration on
310410 with CGATT 1, CGACT 1,1 and an assigned IPv4 address. No band lock
was applied. These observations do not establish which step enabled
registration. No end-to-end data transfer was tested.
