"""Bounded loopback test for idle, explicitly selected BaudGuard serial handles.

Only run with TX and RX physically looped. Leave the targets isolated for
the entire run. By default never adopt a new mount. With --resume-watchdog, only rebind
after an observed watchdog increment and an exact idle inventory match.
"""
import argparse
from collections import Counter
from datetime import datetime
from playwright.sync_api import sync_playwright, Error as ClientError
import json
from pathlib import Path
import re
import secrets
import time
import urllib.error
from urllib.parse import urlencode

import pyotp
from bridge import Walter

SIZES = (16, 63, 64, 65, 256)


def stamp():
    return datetime.now().astimezone().isoformat(timespec="seconds")


class Dashboard:
    def __init__(self, args):
        self.args = args
        self.driver = sync_playwright().start()
        self.client = self.driver.request.new_context(base_url=args.site,
            extra_http_headers={"X-BaudGuard":"1", "X-BG-Activity":"1"}, timeout=12000)
        self.renew = 0

    def call(self, path, data=None):
        response = self.client.fetch(path, method="POST" if data is not None else "GET",
                                     data=data, max_redirects=0)
        try:
            if not response.ok:
                raise urllib.error.HTTPError(path, response.status, "Dashboard error", {}, None)
            return response.json()
        finally:
            response.dispose()

    def inventory(self):
        if not self.renew:
            auth = json.loads(self.args.credentials.read_text())
            self.call("/login", dict(password=auth["password"], code=pyotp.TOTP(auth["totp"]).now()))
        if time.monotonic() >= self.renew:
            self.call("/api/devices")
            self.renew = time.monotonic() + 600
        return self.call("/api/action?" + urlencode(dict(device=self.args.device)), {"command":"ports"})


def diagnostics(board):
    fields = ("queued", "read", "tx_completions", "rx_callbacks", "busy", "control_errors",
              "tx_timeouts", "pending", "free", "available")
    response = board.ask("diagnostics")
    header, *ports = response.split(" port:")
    result = dict(item.split("=", 1) for item in header.split())
    result["ports"] = {}
    for entry in ports:
        handle, *values = entry.split(":")
        result["ports"][handle] = dict(zip(fields, map(int, values), strict=True))
    return result


def match_after_reset(initial, adapters):
    # A normal unplug, duplicate serial, replacement, or location change
    # must never cause the test to send data to a different target.
    if len(adapters) != len(initial):
        return None
    bindings = {}
    for old, expected in initial.items():
        matches = [h for h, port in adapters.items() if expected["identity"]
                   and port["identity"] == expected["identity"]
                   and port["location"] == expected["location"]]
        if len(matches) != 1 or matches[0] in bindings.values():
            return None
        bindings[old] = matches[0]
    return bindings


def probe(board, targets, size, event):
    results, sent = {}, {}
    event["received"] = {}
    inventory = board.ask("usb")
    for handle, baud in targets.items():
        match = re.search(rf"\bserial:{handle}:(\d+):(\d+)\b", inventory)
        if not match or int(match[1]) != baud or int(match[2]):
            results[handle] = "changed_or_busy"
            continue
        data = secrets.token_hex(size)[:size].encode()
        try:
            count = int(board.ask(f"write {handle} {data.hex()}"))
        except RuntimeError:
            results[handle] = "write_error"
            continue
        if count == size:
            sent[handle] = data
        else:
            results[handle] = "short_write"
    if sent:
        time.sleep(0.15 + size * 10 / min(targets[h] for h in sent))
    received = {h: b"" for h in sent}
    deadline = time.monotonic() + 1
    while time.monotonic() < deadline:
        for handle in sent:
            if handle in results or len(received[handle]) >= size:
                continue
            try:
                received[handle] += bytes.fromhex(board.ask("read " + handle))
            except RuntimeError:
                results[handle] = "read_error"
        if all(h in results or len(received[h]) >= size for h in sent):
            break
        time.sleep(.08)
    for handle, data in sent.items():
        got = received[handle]
        event["received"][handle] = len(got)
        results.setdefault(handle, "pass" if got == data else
                           "timeout" if not got else "short_read" if len(got) < size else "mismatch")
    return results


def run(args):
    monitor = Dashboard(args)
    end = time.time() + args.hours * 3600
    counts = {h: Counter() for h in args.handles}
    initial = {}
    summary = dict(start=stamp(), end=datetime.fromtimestamp(end).astimezone().isoformat(),
                   counts=counts, adapters=initial, skipped_rounds=0)
    sequence = 0
    bindings = {h:h for h in counts}
    reset_count = None
    while time.time() < end:
        started = time.time()
        size = SIZES[sequence % len(SIZES)]
        event = dict(time=stamp(), size=size)
        try:
            state = monitor.inventory()
            ready, outcomes = {}, {}
            adapters = state["adapters"]
            with Walter(args.port) as board:
                event["link"] = board.ask("link stats")
                try:
                    before = diagnostics(board)
                except RuntimeError:
                    if args.resume_watchdog:
                        raise
                    before = {}
                event["before"] = before
                status = board.ask("status")
                event["health"] = dict(re.findall(r"\b(ms|bad|overflow|mounts|removals|vsys_mv|watchdog)=(\d+)", status))
                resets = int(before.get("resets", 0))
                if reset_count is None:
                    reset_count = resets
                    summary["baseline_resets"] = resets
                if resets != reset_count:
                    event["watchdog_change"] = [reset_count, resets]
                    if (args.resume_watchdog and resets > reset_count and not state["active"]
                            and len(initial) == len(counts) and event["health"].get("removals") == "0"
                            and set(adapters) == set(before["ports"])
                            and all(p["available"] == 0 for p in before["ports"].values())):
                        matched = match_after_reset(initial, adapters)
                        if matched and not set(matched.values()).intersection(bindings.values()):
                            for old, new in matched.items():
                                baud = initial[old]["baud"]
                                if adapters[new]["baud"] != baud:
                                    board.ask(f"baud {new} {baud}")
                            bindings = matched
                            reset_count = resets
                            event["recovered"] = True
                event["bindings"] = bindings
                for old, h in bindings.items():
                    port = adapters.get(h)
                    if not port:
                        outcomes[old] = "detached"
                        continue
                    info = {k:port[k] for k in ("identity","location","baud")}
                    if initial.setdefault(old, info) != info or event.get("recovered"):
                        outcomes[old] = "changed"
                    elif h in state["active"]:
                        outcomes[old] = "console_open"
                    else:
                        ready[h] = info["baud"]
                if ready:
                    result = probe(board, ready, size, event)
                    outcomes.update({old:result[h] for old,h in bindings.items() if h in result})
                if before:
                    event["after"] = diagnostics(board)
            for h, outcome in outcomes.items():
                counts[h][outcome] += 1
            event["ports"] = outcomes
            sequence += 1
        except (ClientError, OSError, RuntimeError, ValueError, KeyError) as exc:
            summary["skipped_rounds"] += 1
            event["error"] = type(exc).__name__
            if isinstance(exc, RuntimeError) and str(exc).startswith("ERR "):
                event["bridge_error"] = str(exc)[:64]
            if isinstance(exc, urllib.error.HTTPError):
                event["http"] = exc.code
                if exc.code == 401:
                    monitor.renew = 0
        print(json.dumps(event), flush=True)
        summary["latest"] = event
        tmp = args.summary.with_suffix(".tmp")
        tmp.write_text(json.dumps(summary, indent=2) + "\n")
        tmp.replace(args.summary)
        time.sleep(max(0, min(end, started + args.interval) - time.time()))
    print(json.dumps(dict(finished=stamp(), counts=counts)), flush=True)
    if monitor.renew:
        monitor.call("/logout", {})
    monitor.driver.stop()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--site", required=True)
    parser.add_argument("--device", required=True)
    parser.add_argument("--credentials", type=Path, required=True)
    parser.add_argument("--summary", type=Path, required=True)
    parser.add_argument("--port", required=True)
    parser.add_argument("--hours", type=float, default=8)
    parser.add_argument("--interval", type=int, default=30)
    parser.add_argument("--resume-watchdog", action="store_true")
    parser.add_argument("--xfce", action="store_true")
    parser.add_argument("--loopback", dest="handles", nargs="+", required=True)
    args = parser.parse_args()
    if not re.fullmatch(r"https://[a-zA-Z0-9.-]+", args.site) or not all(
            re.fullmatch("[0-9a-f]{8}", h) for h in args.handles):
        parser.error("Use an HTTPS dashboard origin and explicit eight-digit hex handles")
    if not 0 < args.hours <= 24 or args.interval < 5:
        parser.error("Use at most 24 hours and at least five seconds between rounds")
    if args.xfce:
        import dbus
        service = "org.freedesktop.PowerManagement"
        power = dbus.Interface(dbus.SessionBus().get_object(service,
            "/org/freedesktop/PowerManagement/Inhibit"), service + ".Inhibit")
        cookie = power.Inhibit("BaudGuard", "Serial loopback test")
    try:
        run(args)
    finally:
        if args.xfce:
            power.UnInhibit(cookie)
