# Walter and Pico restart tests · 1 January 2027

All nine attempts reached 1.1.1.1 through Walter's LTE-M modem on the first
ICMP request. The Simbase SIM registered as roaming on AT&T (310410)
using band 17, EARFCN 5780, with automatic selection and the simbase APN.
There were no manual carrier selections or recovery interventions.

| Test | SIM ready (s) | Registered (s) | IPv4 (s) | Ping reply (s) | RTT (ms) | Result |
|---|---:|---:|---:|---:|---:|---|
| modem | 5.79 | 22.27 | 22.27 | 22.87 | 330 | Pass |
| esp32 | 6.84 | 23.33 | 23.33 | 24.53 | 520 | Pass |
| off30 | 6.85 | 23.33 | 23.33 | 23.93 | 460 | Pass |
| off300 | 6.85 | 23.32 | 23.32 | 23.93 | 350 | Pass |
| repeat1 | 6.86 | 23.35 | 23.35 | 23.95 | 230 | Pass |
| repeat2 | 5.79 | 22.27 | 22.27 | 22.87 | 340 | Pass |
| repeat3 | 6.86 | 23.33 | 23.33 | 23.93 | 350 | Pass |
| repeat4 | 6.85 | 23.32 | 23.32 | 24.53 | 510 | Pass |
| repeat5 | 5.79 | 22.26 | 22.26 | 23.46 | 520 | Pass |

The modem-only test used airplane mode followed by the bridge's modem
reset sequence. Both microcontrollers stayed up. The ESP32 software
restart left the Pico running. Each cold boot reset both boards. Walter
reported power-on reset, the Pico uptime restarted, the USB port
disappeared during each outage and the power meter reported 0.0 W.
The two initial outages lasted 30 and 300 seconds. Each of the five
repeat tests used 30 seconds off.

Timing starts at the restart or power-on request and excludes time off.
The measurements show when the host first saw a result. The modem
status is refreshed about every 15 seconds, so the actual registration
and address assignment may have occurred earlier. RTT is the modem's
reported round-trip time. The ping reply column includes boot time.

Pico status and USB inventory responded without retries, UART errors or
overflows. Ethernet link and DHCP were ready by the last sample of each
test. No downstream USB serial traffic or multi-hour stability was tested.
The modem retained its existing nonvolatile configuration. These results
cover repeat starts on this bench, not initial discovery at a new site.

[Run the tests again](../firmware/bench/README.md#automated-power-tests)
