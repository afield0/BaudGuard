"""Summarize a coldboot.py JSONL log offline. No device or serial access."""
import argparse
from datetime import datetime
import json
import re
from pathlib import Path


def check_case(begin, samples, result, ping, disconnect, restored):
    name = begin["name"]
    failures = []
    if not samples or not result.get("final"):
        return ["no readings"]
    first, last = samples[0], samples[-1]
    times = result["times"]
    if name == "modem":
        if first["boot"] != begin["boot"] or first["ms"] <= begin["ms"]:
            failures.append("unexpected ESP restart")
    elif first["boot"] == begin["boot"] or first["ms"] > (first["elapsed"]+1)*1000:
        failures.append("ESP restart unverified")
    if name in ("modem", "esp32"):
        if first["pico_ms"] <= begin["pico_ms"]:
            failures.append("unexpected Pico restart")
    else:
        if first["pico_ms"] > (first["elapsed"]+1)*1000 or first["reset"] != "1":
            failures.append("cold start unverified")
        expected = 300 if name == "off300" else 30
        if disconnect is None or restored is None or (restored-disconnect).total_seconds() < expected:
            failures.append("power interval unverified")
    if any(a["boot"] != b["boot"] or a["pico_ms"] >= b["pico_ms"]
           for a, b in zip(samples, samples[1:])):
        failures.append("unexpected reboot")
    if any(s["host"] != "1" or not s["usb_ok"] or s["uart_bad"] != "0" or
           s["overflow"] != "0" for s in samples):
        failures.append("bridge error")
    if last["link"] != "1" or last["dhcp"] != "1":
        failures.append("Ethernet not ready at last sample")
    if not all(k in times for k in ("sim_s","registration_s","ip_s")):
        failures.append("incomplete LTE session")
    if not ping or "ping_s" not in times:
        failures.append("no ICMP reply")
    return failures


def table(records):
    yield "| Test | SIM ready (s) | Registered (s) | IPv4 (s) | Ping reply (s) | RTT (ms) | Result |"
    yield "|---|---:|---:|---:|---:|---:|---|"
    begin = None
    for row in records:
        event = row["event"]
        if event == "begin":
            begin = row
            samples = []
            disconnect = restored = ping = None
        if not begin:
            continue
        if event == "disconnected":
            disconnect = datetime.fromisoformat(row["utc"])
        elif event == "power" and row["action"] == "on" and row["code"] == 0:
            restored = datetime.fromisoformat(row["utc"])
        elif event == "sample":
            samples.append(row)
        elif event == "ping":
            ping = re.search(r"\+PING:\s*\d+,1\.1\.1\.1,(\d+),\d+",row["result"])
        elif event == "summary":
            errors = check_case(begin, samples, row, ping, disconnect, restored)
            values = [str(row["times"].get(k,"—")) for k in ("sim_s","registration_s","ip_s","ping_s")]
            yield "| " + " | ".join([row["name"], *values, ping[1] if ping else "—",
                                     ", ".join(errors) or "Pass"]) + " |"
            begin = None
    if begin:
        yield f'| {begin["name"]} | — | — | — | — | — | Incomplete |'


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log",type=Path)
    with parser.parse_args().log.open(encoding="utf8") as log:
        for line in table(json.loads(entry) for entry in log):
            print(line)
