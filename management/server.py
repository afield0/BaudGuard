"""Single-worker fleet dashboard. Authenticated serial console over the device connection."""
import asyncio
import hashlib
import json
import os
import re
import secrets
import sqlite3
import time
from collections import deque
from pathlib import Path

from network import DEFAULT, PORTAL, profile
import pyotp
from argon2 import PasswordHasher
from argon2.exceptions import VerifyMismatchError
from fastapi import FastAPI, HTTPException, Request, Response, WebSocket, WebSocketDisconnect
from fastapi.responses import FileResponse, RedirectResponse
from pydantic import BaseModel, ConfigDict, Field, ValidationError

ROOT = Path(__file__).parent
public_host = os.environ.get("BG_PUBLIC_HOST", "")
if public_host and not re.fullmatch(r"[a-zA-Z0-9-]+(?:\.[a-zA-Z0-9-]+)+", public_host):
    raise ValueError("BG_PUBLIC_HOST must be a DNS hostname")
conf = json.loads(Path(os.environ["BG_CONFIG"]).read_text())
db = sqlite3.connect(os.environ["BG_DB"], isolation_level=None)
db.execute("PRAGMA foreign_keys=ON")
db.executescript("""
CREATE TABLE IF NOT EXISTS auth(id INTEGER PRIMARY KEY, counter INTEGER NOT NULL);
CREATE TABLE IF NOT EXISTS adapter_names(identity TEXT PRIMARY KEY, name TEXT NOT NULL);
INSERT OR IGNORE INTO auth VALUES(1,0);
""")
# Seed the former single device exactly once, even if it is later revoked.
if db.execute("PRAGMA user_version").fetchone()[0] == 0:
    db.execute("BEGIN IMMEDIATE")
    try:
        db.execute("""CREATE TABLE devices(id TEXT PRIMARY KEY,token_hash TEXT,
            claim TEXT UNIQUE,expires INTEGER,settings TEXT NOT NULL,revision INTEGER DEFAULT 1)""")
        db.execute("CREATE UNIQUE INDEX device_names ON devices(lower(id))")
        legacy = bool(db.execute("PRAGMA table_info(samples)").fetchall())
        if legacy:
            db.execute("ALTER TABLE samples RENAME TO old_samples")
        db.execute("""CREATE TABLE samples(device TEXT REFERENCES devices(id) ON DELETE CASCADE,
            ts INTEGER,payload TEXT NOT NULL, PRIMARY KEY(device,ts))""")
        db.execute("CREATE INDEX samples_age ON samples(ts)")
        if conf.get("device"):
            db.execute("INSERT INTO devices(id,token_hash,settings) VALUES(?,?,?)",
                       (conf["device"],conf["token_hash"],json.dumps(DEFAULT)))
        if legacy:
            db.execute("INSERT INTO samples SELECT ?,ts,payload FROM old_samples",(conf["device"],))
            db.execute("DROP TABLE old_samples")
        db.execute("PRAGMA user_version=1")
        db.execute("COMMIT")
    except Exception:
        db.execute("ROLLBACK")
        raise

# Retire unredeemed codes. Existing device keys and telemetry stay intact.
if db.execute("PRAGMA user_version").fetchone()[0] == 1:
    db.executescript("""
        BEGIN IMMEDIATE;
        ALTER TABLE devices RENAME COLUMN claim TO pending_hash;
        ALTER TABLE devices ADD COLUMN setup_id TEXT;
        UPDATE devices SET pending_hash=NULL,expires=0 WHERE token_hash IS NULL;
        PRAGMA user_version=2;
        COMMIT;
    """)

# Only Ethernet configuration is remotely writable. Drop old cellular
# preferences and leave forwarding off until the operator opts in.
if db.execute("PRAGMA user_version").fetchone()[0] == 2:
    db.executescript("""
        BEGIN IMMEDIATE;
        UPDATE devices SET settings=json_object(
            'mode',json_extract(settings,'$.mode'),
            'address',json_extract(settings,'$.address'),
            'prefix',json_extract(settings,'$.prefix'),
            'router',json_extract(settings,'$.router'),
            'forward',json('false')), revision=revision+1;
        UPDATE samples SET payload=json_remove(payload,'$.apn','$.setup_apn','$.setup_id')
            WHERE json_type(payload,'$.apn') IS NOT NULL;
        PRAGMA user_version=3;
        COMMIT;
    """)

if db.execute("PRAGMA user_version").fetchone()[0] == 3:
    db.executescript("""
        BEGIN IMMEDIATE;
        UPDATE devices SET settings=json_set(settings,'$.discovery',json('false')),revision=revision+1;
        PRAGMA user_version=4;
        COMMIT;
    """)

if db.execute("PRAGMA user_version").fetchone()[0] == 4:
    db.executescript("""
        BEGIN IMMEDIATE;
        UPDATE devices SET settings=json_set(settings,'$.vlan',0),revision=revision+1;
        PRAGMA user_version=5;
        COMMIT;
    """)

if db.execute("PRAGMA user_version").fetchone()[0] == 5:
    db.executescript("""
        BEGIN IMMEDIATE;
        UPDATE devices SET settings=json_set(settings,'$.mtu',1500),revision=revision+1;
        PRAGMA user_version=6;
        COMMIT;
    """)

app = FastAPI(docs_url=None, redoc_url=None, openapi_url=None)
# A modem reading can be repeated in thousands of reports during one PPP session.
db.executescript("""
CREATE TABLE IF NOT EXISTS radio_readings(
    device TEXT REFERENCES devices(id) ON DELETE CASCADE, boot TEXT, measured INTEGER,
    ts INTEGER, power INTEGER, PRIMARY KEY(device,boot,measured));
CREATE INDEX IF NOT EXISTS radio_age ON radio_readings(ts);
""")
SESSION_SECONDS = 3600
RENEW_INTERVAL = 60
db.execute("""CREATE TABLE IF NOT EXISTS operator_sessions(
    fingerprint TEXT PRIMARY KEY, expires REAL NOT NULL)""")
db.execute("DELETE FROM operator_sessions WHERE expires<=?",(time.time(),))
attempts = deque()
clients, last_report, pending, outcomes = {}, {}, {}, {}
cookie = "__Host-bg"
hasher = PasswordHasher()


class Neighbor(BaseModel):
    model_config = ConfigDict(extra="forbid",strict=True,str_max_length=64)
    protocol: str = Field(pattern="^(LLDP|CDP)$")
    mac: str = Field(max_length=17)
    chassis: str
    name: str
    port: str
    description: str
    platform: str
    address: str
    vlan: int = Field(ge=0,le=4094)
    age: int = Field(ge=0,le=65535)
    ttl: int = Field(ge=1,le=65535)
    changes: int = Field(ge=0)


class Sample(BaseModel):
    model_config = ConfigDict(extra="forbid", strict=True, str_max_length=48)
    boot: str
    uptime: int = Field(ge=0)
    pico: int | None = Field(ge=0)
    registration: str
    operator: str
    signal: int | None = Field(ge=-160, le=0)
    signal_uptime: int | None = Field(default=None,ge=0,le=0xffffffff)
    quality: float | None = Field(ge=-40, le=0)
    band: str
    channel: str
    data: bool
    link: bool
    speed: int
    dhcp: bool
    usb: int
    errors: int
    eth_ip: str | None = None
    eth_mask: str | None = None
    eth_router: str | None = None
    eth_mtu: int | None = Field(default=None,ge=576,le=1500)
    eth_vlan: int | None = Field(default=None,ge=0,le=4094)
    eth_mode: str | None = None
    lte_ip: str | None = None
    lte_state: str | None = None
    forward_enabled: bool | None = None
    discovery: bool | None = None
    mac_filter: bool | None = None
    neighbors: list[Neighbor] | None = Field(default=None,max_length=2)
    selection: str | None = None
    managed: bool = False
    gateway: str | None = None
    gateway_reason: str | None = None
    elapsed: int | None = Field(default=None,ge=0)
    rx: int | None = Field(default=None,ge=0,le=0xffffffff)
    tx: int | None = Field(default=None,ge=0,le=0xffffffff)
    lte_rx: int | None = Field(default=None,ge=0,le=0xffffffff)
    lte_tx: int | None = Field(default=None,ge=0,le=0xffffffff)
    lte_session: int | None = Field(default=None,ge=0,le=0xffffffff)
    drops: int | None = Field(default=None,ge=0)


class Result(BaseModel):
    model_config = ConfigDict(strict=True,extra="forbid",str_max_length=512)
    id: str = ""
    revision: int = 0
    ok: bool
    message: str


def traffic(rows):
    # Device time avoids rate spikes when successive reports arrive late.
    previous = None
    points = []
    for ts,boot,state,uptime,elapsed,rx,tx in rows:
        if state != "online" or None in (elapsed,rx,tx):
            previous = None
            continue
        down = up = None
        if previous:
            t,b,u,e,r,x = previous
            dt = elapsed-e
            if boot == b and 0 < dt <= 20 and ts-t <= 20 and abs(uptime-u-dt) <= 1:
                # The board has unsigned 32-bit session counters.
                dr,dx = (rx-r)%2**32,(tx-x)%2**32
                if max(dr,dx) <= dt*1_000_000:
                    down,up = round(dr*.008/dt,2),round(dx*.008/dt,2)
        points.append((ts,down,up))
        previous = ts,boot,uptime,elapsed,rx,tx
    return points


def digest(value):
    return hashlib.sha256(value.encode()).hexdigest()


@app.middleware("http")
async def protect(request: Request, next_handler):
    if request.headers.get("x-forwarded-proto") == "http":
        if request.method != "GET" or not public_host:
            return Response(status_code=403)
        return RedirectResponse(f"https://{public_host}/", status_code=301)
    if request.method == "POST":
        if request.headers.get("X-BaudGuard") != "1":
            return Response(status_code=403)
        length = request.headers.get("content-length", "")
        if not length.isdigit() or int(length) > 1024:
            return Response(status_code=413)
    r = await next_handler(request)
    r.headers.update({"Strict-Transport-Security":"max-age=86400", "Cache-Control":"no-store", "X-Content-Type-Options":"nosniff",
                      "Referrer-Policy":"no-referrer", "X-Frame-Options":"DENY",
                      "Content-Security-Policy":"default-src 'self'; style-src 'self' 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'"})
    return r


@app.get("/")
async def index():
    return FileResponse(ROOT / "index.html")


@app.get("/ui/{name}")
async def asset(name: str):
    if name not in ("app.js","style.css","console.js","xterm.js","xterm.css","xterm.LICENSE"):
        raise HTTPException(404)
    return FileResponse(ROOT / name)


def session_id(token):
    # Changing either operator credential invalidates previously issued cookies.
    return digest(conf["password_hash"] + "\0" + conf["totp"] + "\0" + token)


def require(request):
    token = request.cookies.get(cookie)
    if not token or not db.execute(
        "SELECT 1 FROM operator_sessions WHERE fingerprint=? AND expires>?",
        (session_id(token), time.time())
    ).fetchone():
        raise HTTPException(401)
    return token


def session_cookie(response, token):
    response.set_cookie(cookie,token,secure=True,httponly=True,samesite="strict",max_age=SESSION_SECONDS)


@app.post("/login")
async def login(request: Request, response: Response):
    now = time.time()
    while attempts and attempts[0] < now - 60:
        attempts.popleft()
    if len(attempts) >= 8:
        raise HTTPException(429)
    attempts.append(now)
    try:
        form = await request.json()
        password, code = form["password"], form["code"]
        if not isinstance(password, str) or not isinstance(code, str):
            raise HTTPException(401)
        await asyncio.to_thread(hasher.verify, conf["password_hash"], password)
    except (ValueError, TypeError, KeyError, VerifyMismatchError):
        raise HTTPException(401)
    otp = pyotp.TOTP(conf["totp"])
    step = int(time.time()) // 30
    match = next((i for i in (step,step-1,step+1) if secrets.compare_digest(otp.at(i*30).encode(), code.encode())), None)
    if match is None or not db.execute("UPDATE auth SET counter=? WHERE id=1 AND counter<?",(match,match)).rowcount:
        raise HTTPException(401)
    token = secrets.token_urlsafe(32)
    now = time.time()
    # Rotate this browser's cookie without affecting other browsers.
    db.execute("DELETE FROM operator_sessions WHERE expires<=? OR fingerprint=?",
               (now,session_id(request.cookies.get(cookie,""))))
    db.execute("INSERT INTO operator_sessions VALUES(?,?)",
               (session_id(token),now+SESSION_SECONDS))
    session_cookie(response,token)
    return {"ok":True}


@app.post("/logout")
async def logout(request: Request, response: Response):
    db.execute("DELETE FROM operator_sessions WHERE fingerprint=?",
               (session_id(request.cookies.get(cookie,"")),))
    response.delete_cookie(cookie,secure=True,httponly=True,samesite="strict")
    return {"ok":True}


def device_row(device):
    row = db.execute("SELECT id,token_hash,settings,revision,expires FROM devices WHERE id=?", (device,)).fetchone()
    if not row:
        raise HTTPException(404,"Device not found")
    return row


def live(device):
    ws = clients.get(device)
    if not ws or time.monotonic()-last_report.get(device,0)>45 or device not in last_report:
        raise HTTPException(409,"Device offline")
    return ws


@app.get("/api/devices")
async def devices(request: Request, response: Response):
    token=require(request)
    # Keep the same fingerprint for active terminal sockets and other tabs.
    # Ordinary telemetry polling must not keep an idle browser signed in.
    if request.headers.get("x-bg-activity")=="1":
        stamp=time.time()
        changed=db.execute("""UPDATE operator_sessions SET expires=?
            WHERE fingerprint=? AND expires>? AND expires<=?""",
            (stamp+SESSION_SECONDS,session_id(token),stamp,stamp+SESSION_SECONDS-RENEW_INTERVAL))
        if changed.rowcount:
            session_cookie(response,token)
    now = time.monotonic()
    return [dict(id=name,paired=bool(token),expires=expires,
                 online=name in clients and name in last_report and now-last_report[name]<45)
            for name,token,expires in db.execute(
                "SELECT id,token_hash,expires FROM devices ORDER BY lower(id)")]


def validate_network(values):
    try:
        return profile(values)
    except ValueError as exc:
        raise HTTPException(422,str(exc))


@app.post("/api/enroll")
async def enroll(request: Request, data: dict):
    require(request)
    name = data.get("device")
    if not isinstance(name,str) or not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_-]{0,31}",name):
        raise HTTPException(422,"Use 1–32 letters, numbers, underscores or hyphens")
    values = {**DEFAULT, **validate_network(data.get("settings"))}
    key = secrets.token_urlsafe(32)
    expires = int(time.time())+86400
    try:
        db.execute("INSERT INTO devices(id,settings,pending_hash,expires) VALUES(?,?,?,?)",
                   (name,json.dumps(values),digest(key),expires))
    except sqlite3.IntegrityError:
        raise HTTPException(409,"Device name already in use")
    return {"key":key,"expires":expires}


@app.post("/api/key")
async def replace_key(request: Request, device: str):
    require(request)
    device_row(device)
    key = secrets.token_urlsafe(32)
    expires = int(time.time())+86400
    db.execute("UPDATE devices SET pending_hash=?,expires=? WHERE id=?",(digest(key),expires,device))
    return {"key":key,"expires":expires}


@app.post("/api/remove")
async def remove(request: Request, device: str, data: dict):
    require(request)
    device_row(device)
    if data.get("confirm") != device:
        raise HTTPException(422,"Type the device ID to confirm removal")
    db.execute("DELETE FROM devices WHERE id=?",(device,))
    ws = clients.pop(device,None)
    last_report.pop(device,None)
    outcomes.pop(device,None)
    if ws:
        try:
            await ws.close(code=1008)
        except (RuntimeError,OSError):
            pass
    return {"ok":True}


@app.post("/api/settings")
async def settings(request: Request, device: str, data: dict):
    require(request)
    row = device_row(device)
    values = validate_network(data.get("settings"))
    if row[3]!=data.get("revision"):
        raise HTTPException(409,"Settings changed. Reload before editing.")
    # Preserve firmware settings outside the portal form.
    values = {**json.loads(row[2]), **values}
    db.execute("UPDATE devices SET settings=?,revision=revision+1 WHERE id=?",
               (json.dumps(values),device))
    outcomes.pop(device,None)
    return {"revision":row[3]+1}


def adapters(message):
    """Pair transient handles with persistent per-interface USB identities."""
    ports = {}
    device = None
    for token in message.split():
        if token.startswith(("dev:", "hub:")):
            device = re.fullmatch(r"dev:([0-9]+):([0-9a-f]{4}):([0-9a-f]{4})", token)
        elif device and (serial := re.fullmatch(r"serial:([0-9a-f]{8}):([0-9]+):[0-9]+", token)):
            location, vid, pid = device.groups()
            ports[serial[1]] = dict(location=location, vid=vid, pid=pid, baud=int(serial[2]),
                                    identity="", name="", reason="No USB serial number reported")
        elif match := re.fullmatch(r"id:([0-9a-f]{8}):([0-9a-f]{16}):([0-9]+)", token):
            if port := ports.get(match[1]):
                port["identity"] = ":".join((port["vid"], port["pid"], match[2], match[3]))
    keys = [p["identity"] for p in ports.values()]
    for port in ports.values():
        key = port["identity"]
        if not key:
            continue
        if keys.count(key) > 1:
            port.update(identity="", reason="Duplicate USB serial number")
            continue
        row = db.execute("SELECT name FROM adapter_names WHERE identity=?", (key,)).fetchone()
        port.update(name=row[0] if row else "", reason="")
    return ports


@app.post("/api/action")
async def action(request: Request, device: str, data: dict):
    require(request)
    row = device_row(device)
    cmd = data.get("command")
    if cmd not in ("reconnect","ports"):
        raise HTTPException(422,"Unknown action")
    ws = live(device)
    if device in pending:
        raise HTTPException(409,"Another action is pending")
    nonce = secrets.token_hex(12)
    fut = asyncio.get_running_loop().create_future()
    pending[device]=(nonce,fut)
    try:
        await ws.send_json(dict(command=cmd,id=nonce))
        result = await asyncio.wait_for(fut,8)
        if not result["ok"]:
            raise HTTPException(409,result["message"])
        if cmd=="ports":
            result["adapters"]=adapters(result["message"])
            result["active"]={h:c.baud for (d,h),c in consoles.items() if d==device and c.link is ws}
        return result
    except (asyncio.TimeoutError,RuntimeError,OSError):
        raise HTTPException(504,"No confirmation. Refresh before retrying.")
    finally:
        pending.pop(device,None)


@app.post("/api/adapter")
async def rename_adapter(request: Request, device: str, data: dict):
    require(request)
    name, handle = data.get("name"), data.get("handle")
    if not isinstance(name, str) or len(name) > 48 or not name.isprintable():
        raise HTTPException(422, "Use up to 48 printable characters")
    if not isinstance(handle, str):
        raise HTTPException(422, "Select an adapter")
    # Recheck the attachment after the user has finished editing.
    inventory = await action(request, device, {"command": "ports"})
    key = inventory["adapters"].get(handle, {}).get("identity")
    if not key or key != data.get("identity"):
        raise HTTPException(409, "Adapter changed or unavailable. Refresh ports and retry.")
    name = name.strip()
    if name:
        db.execute("""INSERT INTO adapter_names VALUES(?,?)
                      ON CONFLICT(identity) DO UPDATE SET name=excluded.name""", (key, name))
    else:
        db.execute("DELETE FROM adapter_names WHERE identity=?", (key,))
    return {"name": name}


@app.get("/api/status")
async def status(request: Request, device: str, minutes: int = 10):
    require(request)
    meta = device_row(device)
    now = int(time.time())
    row = db.execute("SELECT ts,payload FROM samples WHERE device=? ORDER BY ts DESC LIMIT 1",(device,)).fetchone()
    last=json.loads(row[1]) if row else None
    if minutes not in (10,60,360):
        raise HTTPException(400)
    since = now - minutes*60
    snapshots = bool(last and last.get("signal_uptime") is not None)
    if snapshots:
        history = db.execute("SELECT ts,power FROM radio_readings WHERE device=? AND ts>=? ORDER BY ts",
                             (device,since)).fetchall()
    else:
        history = db.execute("SELECT ts,json_extract(payload,'$.signal') FROM samples WHERE device=? AND ts>=? ORDER BY ts",
                             (device,since)).fetchall()
    samples = db.execute("""
        SELECT ts,json_extract(payload,'$.boot'),json_extract(payload,'$.gateway'),
               json_extract(payload,'$.uptime'),json_extract(payload,'$.elapsed'),
               json_extract(payload,'$.rx'),json_extract(payload,'$.tx'),
               json_extract(payload,'$.lte_session'),json_extract(payload,'$.data'),
               json_extract(payload,'$.lte_rx'),json_extract(payload,'$.lte_tx')
        FROM samples WHERE device=? AND ts>=? ORDER BY ts""",(device,since)).fetchall()
    points = traffic(r[:7] for r in samples)
    # PPP spans gateway enable/disable. A new dial resets its counters.
    lte_points = traffic(
        (ts,(boot,session),"online" if data and session is not None else None,uptime,uptime,rx,tx)
        for ts,boot,_,uptime,_,_,_,session,data,rx,tx in samples
    )
    stored=json.loads(meta[2])
    if last:
        last.pop("eth_vlan",None)
        last.pop("eth_mtu",None)
    return {"traffic":points,"lte_traffic":lte_points,"snapshots":snapshots,"minutes":minutes,"device":device,"now":now,"seen":row[0] if row else None,
            "online":bool(device in clients and device in last_report and row and now-row[0]<45),
            "settings":{k:stored[k] for k in PORTAL},"revision":meta[3],"paired":bool(meta[1]),
            "outcome":outcomes.get(device),"last":last,"history":history}


@app.post("/api/refresh")
async def refresh(request: Request, device: str):
    require(request)
    await live(device).send_json({"command":"refresh"})
    return {"ok":True}


# Fan out each physical port's received bytes to its connected browsers.
# The device acknowledges writes in order, only to the browser that sent them.
# A slow browser must never block telemetry or other terminals.
consoles = {}


class SerialStream:
    def __init__(self, link, baud):
        self.link=link
        self.ident=secrets.token_hex(12)
        self.baud=baud
        self.peers=set()
        self.writers=deque()
        self.lock=asyncio.Lock()
        self.opened=False
        self.keep=time.monotonic()+9
        self.deadline=time.monotonic()+12

    async def command(self, op, **args):
        async with self.lock:
            await asyncio.wait_for(self.link.send_json(dict(command="serial",id=self.ident,op=op,**args)),5)

    def deliver(self,event,data):
        if event=="open":
            self.opened=True
            data=str(self.baud)
        if event in ("open","alive"):
            self.deadline=time.monotonic()+24
        if event=="alive":
            return
        if event=="sent":
            if not self.writers:
                return
            peers=self.peers.intersection([self.writers.popleft()])
        else:
            peers=self.peers
        for queue in peers:
            if queue.full():
                while not queue.empty():
                    queue.get_nowait()
                queue.put_nowait(("error","Console buffer full. Output incomplete"))
            else:
                queue.put_nowait((event,data))


@app.websocket("/api/console/{device}")
async def console(ws: WebSocket, device: str):
    origin = ws.headers.get("origin","")
    host = ws.headers.get("host","")
    local = host.startswith(("127.0.0.1:", "localhost:")) and origin=="http://"+host
    if (not local and (origin!="https://"+(public_host or host) or
                       ws.headers.get("x-forwarded-proto")=="http")):
        await ws.close(code=1008)
        return
    try:
        require(ws)
        link=live(device)
    except HTTPException:
        await ws.close(code=1008)
        return
    await ws.accept()
    stream=None
    inbox=asyncio.Queue(maxsize=32)
    async def receive():
        while True:
            data=await ws.receive_text()
            if not re.fullmatch(r"(?:[a-f0-9]{2}){1,256}",data):
                raise ValueError()
            inbox.put_nowait(("write",data))

    reader=None
    reason="Console disconnected"
    try:
        settings=await asyncio.wait_for(ws.receive_json(),8)
        if not isinstance(settings,dict) or set(settings)!={"handle","baud"}:
            raise ValueError()
        handle,baud=settings["handle"],settings["baud"]
        if not isinstance(handle,str) or not re.fullmatch("[0-9a-f]{8}",handle) or (
                type(baud) is not int or not 1200<=baud<=230400):
            raise ValueError()
        require(ws)
        if live(device) is not link:
            return
        key=(device,handle)
        stream=consoles.get(key)
        if stream is None or stream.link is not link:
            stream=consoles[key]=SerialStream(link,baud)
            stream.peers.add(inbox)
            await stream.command("open",handle=handle,baud=baud)
        else:
            stream.peers.add(inbox)
            if stream.opened:
                inbox.put_nowait(("open",str(stream.baud)))
        reader=asyncio.create_task(receive())
        reader.add_done_callback(lambda task: inbox.put_nowait(("closed","")) if not inbox.full() else None)
        opened=False
        writes=deque()
        while not reader.done():
            require(ws)
            if live(device) is not link:
                break
            now=time.monotonic()
            if now>=stream.deadline or (writes and now>=writes[0][0]):
                reason="Write unconfirmed. Check target before retrying" if writes else "Console timed out"
                break
            if opened and now>=stream.keep:
                stream.keep=now+9
                await stream.command("keep")
            try:
                event,data=await asyncio.wait_for(inbox.get(),1)
            except asyncio.TimeoutError:
                continue
            if event=="closed":
                break
            if event=="write":
                size=len(data)//2
                if not opened or len(writes)>=4 or sum(n for _,n in writes)+size>256:
                    raise ValueError()
                writes.append((time.monotonic()+12,size))
                if len(stream.writers)>=32:
                    reason="Serial write queue full"
                    break
                stream.writers.append(inbox)
                await stream.command("write",data=data)
                continue
            if event=="error":
                reason=data[:100]
                break
            if event=="open":
                opened=True
            elif event=="sent":
                if not writes: break
                writes.popleft()
            elif event!="rx" or not opened or not re.fullmatch(r"(?:[a-f0-9]{2}){1,256}",data):
                break
            await asyncio.wait_for(ws.send_json(dict(event=event,data=data)),4)
    except (HTTPException,WebSocketDisconnect,RuntimeError,OSError,ValueError,asyncio.TimeoutError):
        pass
    finally:
        if reader:
            reader.cancel()
            await asyncio.gather(reader,return_exceptions=True)
        if stream:
            stream.peers.discard(inbox)
            if not stream.peers and consoles.get(key) is stream:
                consoles.pop(key)
                if clients.get(device) is link:
                    try:
                        await stream.command("close")
                    except (RuntimeError,OSError,asyncio.TimeoutError):
                        pass
        try:
            await ws.close(code=1000,reason=reason.encode()[:120].decode(errors="ignore"))
        except (RuntimeError,OSError):
            pass


@app.websocket("/v1/heartbeat/{device}")
async def heartbeat(ws: WebSocket, device: str):
    auth = ws.headers.get("authorization","")
    if (ws.headers.get("x-forwarded-proto") == "http" or ws.headers.get("origin")
            or not auth.startswith("Bearer ")):
        await ws.close(code=1008)
        return
    key_hash=digest(auth[7:])
    def authorized():
        row=db.execute("SELECT token_hash,pending_hash,expires FROM devices WHERE id=?",(device,)).fetchone()
        return row and ((row[0] and secrets.compare_digest(key_hash,row[0])) or
                        (row[1] and row[2]>time.time() and secrets.compare_digest(key_hash,row[1])))
    if not authorized():
        await ws.close(code=1008)
        return
    await ws.accept()
    if not authorized():
        await ws.close(code=1008)
        return
    # Promote the new key on first direct sign-in. The prior key is revoked
    # in the same transaction, with no gap in coverage during setup.
    db.execute("""UPDATE devices SET token_hash=pending_hash,pending_hash=NULL,expires=NULL
                  WHERE id=? AND pending_hash=?""",(device,key_hash))
    old = clients.get(device)
    clients[device] = ws
    last_report.pop(device,None)
    outcomes.pop(device,None)
    if old:
        try:
            await old.close()
        except (RuntimeError,OSError):
            pass
    previous = 0
    neighbors = []
    try:
        while clients.get(device) is ws:
            msg = json.loads(await asyncio.wait_for(ws.receive_text(),timeout=45))
            if clients.get(device) is not ws:
                break
            if isinstance(msg,dict) and "serial" in msg:
                stream=next((c for c in consoles.values() if c.link is ws and c.ident==msg["serial"]),None)
                if stream:
                    event,data=msg.get("event"),msg.get("data")
                    if event not in ("open","alive","sent","rx","error") or type(data)!=str or len(data)>512:
                        raise ValueError()
                    stream.deliver(event,data)
                continue
            if isinstance(msg,dict) and "result" in msg:
                result = Result.model_validate(msg["result"])
                if result.id:
                    entry = pending.get(device)
                    if entry and entry[0]==result.id and not entry[1].done():
                        entry[1].set_result(result.model_dump())
                elif result.revision == device_row(device)[3]:
                    outcomes[device]=result.model_dump()
                continue
            # Discard legacy radio fields before storing any telemetry.
            if isinstance(msg,dict):
                for name in ("apn","setup_id","setup_apn"):
                    msg.pop(name,None)
            sample = Sample.model_validate(msg)
            now = int(time.time())
            # Neighbor snapshots are sparse on LTE. Refresh their age for
            # each stored sample and discard records on disconnect or expiry.
            if not sample.discovery or not sample.link:
                neighbors=[]
            elif sample.neighbors is not None:
                neighbors=[(entry,now-entry.age) for entry in sample.neighbors]
            sample.neighbors=[entry.model_copy(update={"age":max(0,now-seen)})
                              for entry,seen in neighbors if now-seen<entry.ttl]
            if now > previous:
                db.execute("INSERT OR REPLACE INTO samples VALUES (?,?,?)",(device,now,sample.model_dump_json()))
                db.execute("DELETE FROM samples WHERE ts<?",(now-86400,))
                if sample.signal is not None and sample.signal_uptime is not None:
                    age = sample.uptime - sample.signal_uptime
                    if 0 <= age < 86400:
                        db.execute("INSERT OR IGNORE INTO radio_readings VALUES (?,?,?,?,?)",
                                   (device,sample.boot,sample.signal_uptime,now-age,sample.signal))
                db.execute("DELETE FROM radio_readings WHERE ts<?",(now-86400,))
                previous = now
            last_report[device]=time.monotonic()
            meta = device_row(device)
            settings=json.loads(meta[2])
            # Older firmware silently ignores extra fields. Never send a
            # tagged profile until both boards report VLAN support.
            if ((sample.eth_mtu is None and (settings["mtu"]!=1500 or settings["vlan"])) or
                    (settings["vlan"] and sample.eth_vlan is None)):
                outcomes[device]=dict(ok=False,message="Waiting for compatible Ethernet firmware.")
                await ws.send_json({"ack":now})
            else:
                await ws.send_json({"ack":now,"settings":settings,"revision":meta[3]})
    except (WebSocketDisconnect,OSError,RuntimeError):
        pass
    except (ValidationError,asyncio.TimeoutError,KeyError,ValueError):
        await ws.close(code=1008)
    finally:
        if clients.get(device) is ws:
            clients.pop(device,None)
            last_report.pop(device,None)
