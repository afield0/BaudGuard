# Walter LTE-M diagnostic

Standalone ESP-IDF 5.5.5 application for a DPTechnics Walter ESP32-S3.
Connect the LTE antenna and insert the SIM before powering the board.
No GPS antenna is needed. The app leaves GNSS off, starts no Wi-Fi or
application sockets, and sends no position or test payload. The modem
does attempt cellular registration and an IPv4 data context on APN
`simbase`. The modem may retain the context after power loss.

## Build and run

In an ESP-IDF shell, from this directory, run the following commands.
Replace the port if necessary. Flashing replaces the installed ESP32
application, bootloader and partition table. Save the old flash first
if you need to restore it.

```sh
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

The console uses native USB Serial/JTAG at 115200 baud. Exit the
monitor with Ctrl-]. Reset the board to repeat setup after a failure.
The modem wiring and radio mode follow the
[QuickSpot driver](https://github.com/QuickSpot/walter-arduino/blob/v1.6.1/src/WalterModem.cpp).
The diagnostic checks for LTE-M (mode 1) and leaves the preferred
radio technology unchanged.

## Reading the status

After automatic operator selection, the app polls every 15 seconds.
Operator selection itself can take up to three minutes.

- `+CPIN: READY` means the modem can use the SIM locally. Check activation
  separately in the Simbase dashboard.
- `+CEREG` reports network registration. Home and roaming both count as
  registered. Searching and denied do not. The raw response preserves
  any reject cause supplied by the network.
- `+CESQ` gives approximate LTE reference signal power and quality.
  Unknown readings are common before registration.
- `+COPS` reports the operator name or numeric network identifier
  when available. A lone 0 indicates automatic selection.
- `+CGPADDR` shows the address for context 1. An empty address or
  0.0.0.0 means there is no usable IPv4 address. An assigned address
  alone does not establish end-to-end internet connectivity.

The app does not request the ICCID, IMSI or IMEI. Treat operator,
cell identifiers and IP addresses in console captures as private.
