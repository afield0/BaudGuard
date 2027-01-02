"""Walter bench test. Cycles the shared devpower supply, leaving it on."""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import subprocess
import time

import serial
from bridge import Walter

clock = time.monotonic


def log(event, **fields):
    row = dict(utc=datetime.now(timezone.utc).isoformat(timespec="milliseconds"),
               event=event, **fields)
    with args.log.open("a", encoding="utf8") as f:
        f.write(json.dumps(row) + "\n")
    if event != "sample":
        print(json.dumps(row), flush=True)


def power(action):
    p = subprocess.run(["devpower", action], text=True, capture_output=True, timeout=20)
    log("power", action=action, result=p.stdout.strip(), code=p.returncode)
    if action != "watts":
        p.check_returncode()


def field(s, key):
    match = re.search(r"(?:^| )" + key + r"=([^ ]+)", s)
    return match.group(1) if match else ""


def snapshot(board):
    up = board.ask("uptime")
    s = board.ask("lte")
    radio = board.ask("lte radio")
    pico = board.ask("status")
    usb = board.ask("usb")
    return dict(boot=field(up, "boot"), ms=int(field(up, "ms")), reset=field(up, "reset"),
                pico_ms=int(field(pico, "ms")), uart_bad=field(pico, "bad"),
                overflow=field(pico, "overflow"), usb_ok=bool(usb), host=field(pico,"host"),
                link=field(pico,"link"), dhcp=field(pico,"dhcp"), vsys_mv=field(pico,"vsys_mv"),
                status=re.sub(r"ipv4=(?:\d+\.){3}\d+", "ipv4=assigned", s),
                radio=radio, signal=board.ask("signal"))


def ping(board):
    previous = field(board.ask("lte ping result"), "id")
    board.ask("lte ping")
    for _ in range(45):
        time.sleep(0.6)
        result = board.ask("lte ping result")
        if field(result, "id") != previous:
            return result
    return "timeout"


def observe(name, start, before, kind):
    times = {}
    previous = ""
    last = None
    attempt = 0
    issues = 0
    while clock()-start < 900:
        try:
            with Walter(args.port) as w:
                row = snapshot(w)
                t = round(clock()-start, 2)
                log("sample", name=name, elapsed=t, **row)
                if kind != "modem" and before and row["boot"] == before["boot"]:
                    time.sleep(0.5)
                    continue
                last = row
                s = row["status"]
                reg = field(s,"registration")
                state = field(s,"state")
                change = (state, reg, field(s,"ipv4"),field(row["radio"],"passes"))
                if change != previous:
                    log("transition", name=name, elapsed=t, status=s, passes=change[-1])
                    previous = change
                if kind == "modem" and state == "offline":
                    time.sleep(.5)
                    continue
                if field(s,"sim") == "READY":
                    times.setdefault("sim_s",t)
                if reg in ("home","roaming"):
                    times.setdefault("registration_s",t)
                    if field(s,"ipv4") == "assigned" and "+CGATT: 1]" in row["radio"] and "+CGACT: 1,1]" in row["radio"]:
                        times.setdefault("ip_s",t)
                        answer = ping(w)
                        log("ping",name=name,result=answer)
                        if re.search(r"\+PING:\s*\d+,1\.1\.1\.1,\d+,\d+",answer):
                            times["ping_s"] = round(clock()-start,2)
                            break
                        attempt += 1
                        if attempt >= 2:
                            break
                if state == "failed":
                    break
        except (OSError, serial.SerialException, TimeoutError, RuntimeError) as exc:
            issues += 1
            if issues < 4 or issues % 30 == 0:
                log("usb_retry",name=name,reason=str(exc))
        time.sleep(1 if "sim_s" not in times else 2)
    power("watts")
    log("summary",name=name,times=times,usb_retries=issues,final=last)
    if last is None:
        raise RuntimeError("Walter unavailable, stopping power tests")
    return last


def cold(seconds):
    try:
        power("off")
        deadline = clock()+20
        while Path(args.port).exists():
            if clock() >= deadline:
                raise RuntimeError("Walter did not disappear")
            time.sleep(.1)
        down = clock()
        log("disconnected",seconds=seconds)
        time.sleep(7)
        power("watts")
        time.sleep(max(0,seconds-(clock()-down)))
        if Path(args.port).exists():
            raise RuntimeError("Unexpected USB reappearance")
    finally:
        start = clock()
        power("on")
    return start


def run():
    with Walter(args.port) as w:
        before = snapshot(w)
    log("baseline", **before)
    power("watts")
    if field(before["status"],"ipv4") != "assigned":
        before = observe("baseline",clock(),None,"initial")
    cases = [("modem","modem",0), ("esp32","esp",0),
             ("off30","cold",30), ("off300","cold",300)]
    cases += [(f"repeat{i}","cold",30) for i in range(1,6)]
    for name, kind, seconds in cases:
        with Walter(args.port) as w:
            before = snapshot(w)
            log("begin",name=name,boot=before["boot"],ms=before["ms"],pico_ms=before["pico_ms"])
            if kind == "modem":
                w.ask("lte stop")
                for _ in range(60):
                    if field(w.ask("lte"),"state") == "offline":
                        break
                    time.sleep(1)
                else:
                    raise RuntimeError("Modem did not stop")
                start = clock()
                w.ask("lte start")
            elif kind == "esp":
                start = clock()
                w.ask("walter restart")
        if kind == "cold":
            start = cold(seconds)
        time.sleep(1.5)
        observe(name,start,before,kind)
    log("done")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port",required=True)
    parser.add_argument("--log",required=True,type=Path)
    parser.add_argument("--cycle-devpower",action="store_true",required=True)
    args = parser.parse_args()
    args.log.touch(mode=0o600,exist_ok=False)
    run()
