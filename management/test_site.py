"""Isolated end-to-end test. Requires playwright, Chromium and the server dependencies."""
import hashlib
import json
import os
import socket
import sqlite3
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from urllib.request import urlopen

import pyotp
from argon2 import PasswordHasher
from playwright.sync_api import sync_playwright
from websockets.sync.client import connect
from websockets.exceptions import InvalidStatus


def test():
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        otp = pyotp.random_base32()
        config = root/"test.json"
        config.write_text(json.dumps(dict(device="Test-01",token_hash=hashlib.sha256(b"test-token").hexdigest(),
                                         password_hash=PasswordHasher().hash("test-password"),totp=otp)))
        with socket.socket() as sock:
            sock.bind(("127.0.0.1",0))
            port = sock.getsockname()[1]
        url = f"http://127.0.0.1:{port}"
        endpoint = f"ws://127.0.0.1:{port}/v1/heartbeat/Test-01"
        env = dict(os.environ,BG_PUBLIC_HOST="dashboard.example.com",BG_CONFIG=str(config),BG_DB=str(root/"db"))
        # Load the same API with a temporary database for counter edge cases.
        code = """
import os,sqlite3
legacy=sqlite3.connect(os.environ["BG_DB"])
legacy.execute("CREATE TABLE samples(ts INTEGER PRIMARY KEY,payload TEXT NOT NULL)")
legacy.execute("INSERT INTO samples VALUES(1,'{}')")
legacy.commit()
legacy.close()
from server import traffic,db
assert db.execute("SELECT device,ts FROM samples").fetchall()==[("Test-01",1)]
db.execute("DELETE FROM samples")
a = (1,"a","online",100,10,2**32-1000,0)
b = (6,"a","online",105,15,4000,500)
assert traffic([a,b])[-1] == (6,8.0,0.8)
for bad in [(6,"b","online",105,15,4000,500),
            (6,"a","online",105,1,4000,500),
            (27,"a","online",126,36,4000,500),
            (6,"a","online",105,15,0,0)]:
    assert traffic([(1,"a","online",100,10,500,500),bad])[-1][1:] == (None,None)
assert traffic([a,(2,"a","off",101,0,0,0),b])[-1] == (6,None,None)
assert not traffic([(1,"a",None,101,None,None,None)])
"""
        subprocess.run([sys.executable,"-c",code],check=True,cwd=Path(__file__).parent,env=env)
        with subprocess.Popen([sys.executable,"-m","uvicorn","server:app","--host","127.0.0.1",
                               "--port",str(port),"--log-level","warning","--ws","websockets"],
                              cwd=Path(__file__).parent,env=env) as server:
            try:
                for _ in range(60):
                    try:
                        urlopen(url, timeout=1).close()
                        break
                    except OSError:
                        time.sleep(.1)
                try:
                    with connect(endpoint,proxy=None):
                        raise AssertionError("anonymous device accepted")
                except InvalidStatus as exc:
                    assert exc.response.status_code == 403
                with sync_playwright() as pw:
                    browser = pw.chromium.launch(executable_path="/usr/bin/chromium")
                    page = browser.new_page()
                    errors = []
                    page.on("pageerror",lambda e: errors.append(str(e)))
                    page.on("pageerror",lambda e: print(e.stack,flush=True))
                    page.set_default_timeout(7000)
                    redirect = page.request.get(url, headers={"X-Forwarded-Proto":"http","X-Forwarded-Host":"untrusted.example.com"}, max_redirects=0)
                    assert redirect.status == 301 and redirect.headers["location"] == "https://dashboard.example.com/"
                    page.goto(url)
                    page.fill("#password","test-password")
                    first_step = int(time.time())//30
                    page.fill("#code",pyotp.TOTP(otp).at(first_step*30))
                    page.click("#login button")
                    page.wait_for_selector("#dash:visible")
                    assert not page.locator("#refresh").is_enabled()
                    other_browser = browser.new_context()
                    headers = {"X-BaudGuard":"1"}
                    creds = dict(password="test-password", code=pyotp.TOTP(otp).at(first_step*30))
                    assert other_browser.request.post(url+"/login",data=creds,headers=headers).status==401
                    creds["code"]=pyotp.TOTP(otp).at((first_step+1)*30)
                    assert other_browser.request.post(url+"/login",data=creds,headers=headers).ok
                    assert page.request.get(url+"/api/devices").ok
                    assert other_browser.request.get(url+"/api/devices").ok
                    # Load a new service instance against the same test database.
                    check = """
import sys
from types import SimpleNamespace
from server import require, cookie
require(SimpleNamespace(cookies={cookie:sys.stdin.read()}))
"""
                    token=next(c["value"] for c in page.context.cookies() if c["name"]=="__Host-bg")
                    subprocess.run([sys.executable,"-c",check],input=token,text=True,check=True,
                                   cwd=Path(__file__).parent,env=env)
                    assert other_browser.request.post(url+"/logout",data={},headers=headers).ok
                    assert other_browser.request.get(url+"/api/devices").status==401
                    assert page.request.get(url+"/api/devices").ok
                    other_browser.close()
                    print("PASS simultaneous sessions, OTP replay rejection, restart and independent logout")
                    with connect(endpoint,additional_headers={"Authorization":"Bearer test-token"},proxy=None) as ws:
                        report = dict(boot="deadbeef",uptime=480,pico=456,registration="roaming",
                                      operator="310410",apn="test",signal=-103,quality=-12.5,
                                      band="17",channel="5780",data=True,link=True,speed=100,
                                      dhcp=False,usb=0,errors=0)
                        ws.send(json.dumps(report))
                        assert json.loads(ws.recv(3))["ack"]
                        page.reload()
                        page.wait_for_selector("#refresh:enabled")
                        console=url.replace("http:","ws:")+"/api/console/Test-01"
                        auth={"Cookie":"__Host-bg="+token}
                        for origin,head in [(url,{}),("https://wrong.example",auth)]:
                            try:
                                with connect(console,origin=origin,additional_headers=head,proxy=None):
                                    raise AssertionError("unauthorized console")
                            except InvalidStatus as exc:
                                assert exc.response.status_code==403
                        page.click("#consoleTab")
                        inventory="dev:1:0403:6001 serial:1234abcd:115200:0 id:1234abcd:123456789abcdef0:0 hub:0:1a40:0101"
                        def respond_ports(message=inventory):
                            probe=json.loads(ws.recv(3))
                            assert probe["command"]=="ports"
                            ws.send(json.dumps(dict(result=dict(id=probe["id"],ok=True,message=message))))
                        respond_ports()
                        page.click("#renameAdapter")
                        page.fill("#adapterName","Lab lead")
                        page.click("#saveAdapter")
                        moved=inventory.replace("dev:1","dev:3").replace("1234abcd","acbd4321")
                        respond_ports(moved)
                        page.wait_for_selector("#adapterError:not(:empty)")
                        page.click("#saveAdapter")
                        respond_ports()
                        page.wait_for_selector("#adapterDialog",state="hidden")
                        for listing,named in [(moved,True),(moved.replace("abcdef0","abcd111"),False),
                                              (inventory.split(" id:")[0],False),(inventory,True)]:
                            page.click("#scanPorts")
                            respond_ports(listing)
                            page.wait_for_selector("#connectPort:enabled")
                            assert page.inner_text("#adapter").startswith("Lab lead") == named
                            assert page.is_enabled("#renameAdapter") == (" id:" in listing)
                        assert page.input_value("#serialRate")=="115200"
                        page.select_option("#serialRate","9600")
                        page.click("#connectPort")
                        cmd=json.loads(ws.recv(3))
                        assert cmd["op"]=="open" and cmd["handle"]=="1234abcd" and cmd["baud"]==9600
                        def event(name,data=""):
                            ws.send(json.dumps(dict(serial=cmd["id"],event=name,data=data)))
                        event("open")
                        page.wait_for_selector("#ctrlC:enabled")
                        with connect(console,origin=url,additional_headers=auth,proxy=None) as second_console:
                            second_console.send(json.dumps(dict(handle="1234abcd",baud=115200)))
                            assert json.loads(second_console.recv(2))==dict(event="open",data="9600")
                            second_console.send("41")
                            assert json.loads(ws.recv(3))==dict(id=cmd["id"],command="serial",op="write",data="41")
                            event("sent")
                            event("rx","41")
                            assert json.loads(second_console.recv(2))["event"]=="sent"
                            assert json.loads(second_console.recv(2))==dict(event="rx",data="41")
                            page.locator("#screen .xterm-rows").filter(has_text="A").wait_for()
                            assert page.inner_text("#serialBytes")=="RX 1 B · TX 0 B"
                            with connect(console,origin=url,additional_headers=auth,proxy=None) as third:
                                third.send(json.dumps(dict(handle="1234abce",baud=19200)))
                                another=json.loads(ws.recv(3))
                                assert another["op"]=="open" and another["handle"]=="1234abce"
                                ws.send(json.dumps(dict(serial=another["id"],event="open",data="")))
                                assert json.loads(third.recv(3))["data"]=="19200"
                            assert json.loads(ws.recv(3))==dict(command="serial",op="close",id=another["id"])
                        # Accelerate expiry with an active terminal. Background
                        # telemetry alone cannot renew the login.
                        with sqlite3.connect(env["BG_DB"]) as db:
                            db.execute("UPDATE operator_sessions SET expires=?", (time.time()+90,))
                        page.evaluate("lastInput=0;load()")
                        with sqlite3.connect(env["BG_DB"]) as db:
                            assert db.execute("SELECT expires FROM operator_sessions").fetchone()[0]<time.time()+100
                        page.keyboard.insert_text("Hello")
                        with page.expect_response("**/api/devices") as activity:
                            page.evaluate("load()")
                        response=activity.value
                        assert response.request.headers.get("x-bg-activity")=="1"
                        assert "max-age=3600" in response.header_value("set-cookie").lower()
                        with sqlite3.connect(env["BG_DB"]) as db:
                            assert db.execute("SELECT expires FROM operator_sessions").fetchone()[0]>time.time()+3590
                        assert next(c["value"] for c in page.context.cookies() if c["name"]=="__Host-bg")==token
                        print("PASS activity renews cookie and database with the terminal still open")
                        sent=json.loads(ws.recv(3))
                        assert sent==dict(id=cmd["id"],command="serial",op="write",data="48656c6c6f"),sent
                        event("sent")
                        event("rx",sent["data"])
                        page.locator("#screen .xterm-rows").filter(has_text="Hello").wait_for()
                        # Hold acknowledgments to mimic LTE delay. The next two
                        # keys must queue in order once the four slots fill.
                        page.keyboard.type("abcdef")
                        for char in "abcd":
                            assert json.loads(ws.recv(2))["data"]==char.encode().hex()
                        try:
                            ws.recv(.1)
                            raise AssertionError("unbounded writes")
                        except TimeoutError:
                            pass
                        event("sent")
                        assert json.loads(ws.recv(2))["data"]=="6566"
                        for _ in range(4):
                            event("sent")
                        page.locator("#serialBytes").filter(has_text="TX 11 B").wait_for()
                        page.keyboard.insert_text("g"*300)
                        assert json.loads(ws.recv(2))["data"]=="67"*256
                        event("sent")
                        assert json.loads(ws.recv(2))["data"]=="67"*44
                        event("sent")
                        page.locator("#serialBytes").filter(has_text="TX 311 B").wait_for()
                        print("PASS bounded pipelined typing, ordered acknowledgments and paste")
                        page.click("#ctrlC")
                        assert json.loads(ws.recv(3))["data"]=="03"
                        event("sent")
                        page.select_option("#lineEnd","crlf")
                        page.click("#sendEnter")
                        assert json.loads(ws.recv(3))["data"]=="0d0a"
                        event("sent")
                        def expect_bytes(value):
                            item=json.loads(ws.recv(3))
                            if item["op"]=="keep":
                                event("alive")
                                item=json.loads(ws.recv(3))
                            assert item["op"]=="write" and item["data"]==value,item
                            event("sent")
                        page.keyboard.press("Enter")
                        expect_bytes("0d0a")
                        page.keyboard.press("Backspace")
                        expect_bytes("7f")
                        page.select_option("#backspace","08")
                        page.click("#moreKeys")
                        for key,value in [("backspace","08"),("1e78","1e78"),("1b5b41","1b5b41"),("04","04")]:
                            page.click(f"[data-key='{key}']")
                            expect_bytes(value)
                        page.keyboard.press("Backspace")
                        expect_bytes("08")
                        page.keyboard.press("Control+Shift+6")
                        expect_bytes("1e")
                        page.click("#compose")
                        page.fill("#draft","status")
                        page.press("#draft","Enter")
                        expect_bytes("7374617475730d0a")
                        assert not page.input_value("#draft")
                        page.select_option("#sendMode","text")
                        page.fill("#draft","é")
                        page.click("#sendDraft")
                        expect_bytes("c3a9")
                        page.select_option("#sendMode","hex")
                        page.fill("#draft","0 ff")
                        page.click("#sendDraft")
                        assert "complete hex" in page.inner_text("#toolMessage")
                        page.fill("#draft","00 FF 7f")
                        page.click("#sendDraft")
                        expect_bytes("00ff7f")
                        with page.expect_download() as download:
                            page.click("#saveText")
                        assert "AHello" in download.value.path().read_text()
                        print("PASS control keys, backspace, CRLF, text, hex and local scrollback download")
                        for width in (375,1280):
                            page.set_viewport_size({"width":width,"height":900})
                            page.wait_for_timeout(120)
                            assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
                            if os.environ.get("BG_TEST_IMAGES"):
                                page.screenshot(path=f"/tmp/bg-serial-{width}.png",full_page=True)
                        page.context.grant_permissions(["clipboard-write","clipboard-read"],origin=url)
                        page.locator("#screen .xterm-screen").click()
                        page.keyboard.press("Control+Shift+c")
                        assert "Select terminal text" in page.inner_text("#toolMessage")
                        page.locator("#screen .xterm-screen").dblclick(position={"x":12,"y":7})
                        page.click("#copySelection")
                        page.locator("#toolMessage").filter(has_text="Selection copied").wait_for()
                        assert "Hello" in page.evaluate("navigator.clipboard.readText()")
                        page.click("#clearScreen")
                        page.locator("#screen .xterm-rows").filter(has_text="Hello").wait_for(state="hidden")
                        page.click("#overviewTab")
                        assert json.loads(ws.recv(3))["op"]=="close"
                        assert "Hello" not in page.locator("#screen").text_content()
                        print("PASS shared consoles, separate ports, serial echo, control keys and disconnect")
                        page.click("#refresh")
                        assert json.loads(ws.recv(3))=={"command":"refresh"}
                        assert page.inner_text("#down")=="—"
                        for elapsed in (5,10):
                            time.sleep(1.05)
                            report.update(gateway="online",gateway_reason="active",elapsed=elapsed,uptime=480+elapsed,rx=elapsed*8000,tx=elapsed*500,drops=0,
                                          lte_rx=elapsed*9000,lte_tx=elapsed*750,lte_session=1)
                            ws.send(json.dumps(report))
                            assert json.loads(ws.recv(3))["ack"]
                        page.reload()
                        page.wait_for_selector("#dash:visible")
                        assert page.inner_text("#down")=="64.0 kb/s"
                        assert page.inner_text("#up")=="4.0 kb/s"
                        assert page.inner_text("#lteDown")=="72.0 kb/s"
                        assert page.inner_text("#lteUp")=="6.0 kb/s"
                        with page.expect_response("**/api/status?*minutes=360") as selected:
                            page.select_option("#window","360")
                        assert selected.value.json()["minutes"]==360
                        for width in [1280,375]:
                            page.set_viewport_size({"width":width,"height":880})
                            assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
                            assert page.inner_text("#power")=="-103 dBm"
                            if os.environ.get("BG_TEST_IMAGES"):
                                page.screenshot(path=f"/tmp/bg-page-{width}.png",full_page=True)
                        page.select_option("#theme","dark")
                        page.reload()
                        page.wait_for_selector("#dash:visible")
                        assert page.input_value("#theme")=="dark"
                        page.click("#add")
                        page.fill("#create [name=device]","Test-02")
                        assert not page.is_visible("#create [name=apn]")
                        page.select_option("#create [name=mode]","static")
                        page.fill("#create [name=address]","192.168.1.20")
                        page.fill("#create [name=router]","192.168.2.1")
                        page.click("#create .primary")
                        page.wait_for_selector("#createError:not(:empty)")
                        page.fill("#create [name=router]","192.168.1.1")
                        page.click("#create .primary")
                        page.wait_for_selector("#secret:not(:empty)")
                        code=page.inner_text("#secret")
                        page.click("#pair button")
                        def post(path,**values):
                            return page.request.post(url+"/api/"+path,data=values,headers={"X-BaudGuard":"1"})
                        token=code
                        assert len(token)==43
                        assert post("claim",code=code,token=token).status==404
                        second=endpoint[:-1]+"2"
                        headers={"Authorization":"Bearer "+token}
                        with connect(second,additional_headers=headers,proxy=None) as other:
                            direct=dict(report,signal=-88,signal_uptime=450,gateway="off",lte_state="direct",
                                        eth_mode="static",eth_ip="192.168.1.20",eth_mask="255.255.255.0",eth_router="192.168.1.1",
                                        setup_id="0123456789abcdef",setup_apn="example.apn",selection="auto")
                            other.send(json.dumps(direct))
                            ack=json.loads(other.recv(3))
                            assert "apn" not in ack["settings"] and not ack["settings"]["forward"]
                            assert "apn" not in page.request.get(url+"/api/status?device=Test-02").json()["last"]
                            time.sleep(1.05)
                            direct.update(uptime=495,lte_rx=95000,lte_tx=10000)
                            other.send(json.dumps(direct))
                            assert json.loads(other.recv(3))["ack"]
                            snapshot=page.request.get(url+"/api/status?device=Test-02").json()
                            assert len(snapshot["history"])==1 and snapshot["history"][0][1]==-88
                            assert snapshot["history"][0][0] <= snapshot["seen"]-40
                            assert snapshot["lte_traffic"][-1][1:]==[8.0,4.0] and not snapshot["traffic"]
                            time.sleep(1.05)
                            direct.update(uptime=500,lte_session=2)
                            other.send(json.dumps(direct))
                            assert json.loads(other.recv(3))["ack"]
                            assert page.request.get(url+"/api/status?device=Test-02").json()["lte_traffic"][-1][1:]==[None,None]
                            print("PASS LTE traffic with gateway off, redial gaps, and deduplicated signal history")
                            portal=snapshot["settings"]
                            assert portal=={k:v for k,v in ack["settings"].items() if k not in ("vlan","mtu")}
                            assert not page.locator("[name=mtu],[name=vlan],[name=tagged]").count()
                            for bad in [dict(apn="wrong"),dict(cellular=False),dict(forward="yes"),dict(vlan=307),dict(mtu=1496)]:
                                assert post("settings?device=Test-02",revision=1,settings=dict(portal,**bad)).status==422
                                assert post("enroll",device="Invalid",settings=dict(portal,**bad)).status==422
                            assert post("action?device=Test-02",command="gateway_start").status==422
                            assert page.request.get(url+"/api/status?device=Test-01").json()["last"]["signal"]==-103
                            page.select_option("#picker","Test-01")
                            page.wait_for_selector("#content:visible")
                            page.select_option("#picker","Test-02")
                            page.wait_for_selector("#content:visible")
                            page.click("#networkTab")
                            assert page.input_value("#edit [name=router]")=="192.168.1.1"
                            assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
                            if os.environ.get("BG_TEST_IMAGES"):
                                page.screenshot(path="/tmp/bg-network.png",full_page=True)
                            port="#edit [name=mode]"
                            page.fill("#edit [name=address]","192.168.1.33")
                            page.evaluate("load()")
                            assert page.input_value("#edit [name=address]")=="192.168.1.33"
                            page.click("#discard")
                            assert page.locator(port+" option").count()==2
                            assert not page.locator("#edit [name=apn]").count()
                            page.check("#edit [name=forward]")
                            assert page.input_value(port)=="static"
                            assert "192.168.1.20" in page.inner_text("#edit .routeHint")
                            for width in (375,1280):
                                page.set_viewport_size({"width":width,"height":920})
                                assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
                                if os.environ.get("BG_TEST_IMAGES"):
                                    page.screenshot(path=f"/tmp/bg-persistent-{width}.png",full_page=True)
                            def save_profile(expected):
                                with page.expect_response("**/api/settings?device=Test-02") as saved:
                                    page.click("#save")
                                assert saved.value.ok
                                other.send(json.dumps(direct))
                                msg=json.loads(other.recv(3))
                                assert msg["settings"]==expected, msg
                                page.evaluate("load()")
                            page.check("#edit [name=discovery]")
                            assert ack["settings"]["vlan"]==0 and ack["settings"]["mtu"]==1500
                            # Simulate a pre-existing device with custom firmware values.
                            with sqlite3.connect(env["BG_DB"]) as db:
                                db.execute("UPDATE devices SET settings=? WHERE id='Test-02'",
                                           (json.dumps(dict(portal,vlan=4094,mtu=1496)),))
                            direct.update(eth_vlan=4094,eth_mtu=1496)
                            save_profile(dict(portal,forward=True,discovery=True,vlan=4094,mtu=1496))
                            other.send(json.dumps({k:v for k,v in direct.items() if k!="eth_vlan"}))
                            assert set(json.loads(other.recv(3)))=={"ack"}
                            other.send(json.dumps({k:v for k,v in direct.items() if k!="eth_mtu"}))
                            assert set(json.loads(other.recv(3)))=={"ack"}
                            direct.update(eth_vlan=4094)
                            time.sleep(1.05)
                            neighbor=dict(mac="02:00:00:00:00:71",port="Gi1/0/7",name="Lab switch",
                                          changes=1,ttl=60,age=0,vlan=100,chassis="fixture",description="Uplink",
                                          platform="Lab",address="192.0.2.7")
                            direct.update(discovery=True,mac_filter=False)
                            other.send(json.dumps(dict(direct,neighbors=[dict(neighbor,protocol=k) for k in ("LLDP","CDP")])))
                            assert json.loads(other.recv(3))["ack"]
                            page.evaluate("load()")
                            page.click("#overviewTab")
                            assert "Gi1/0/7" in page.inner_text("#neighbors") and "CDP" in page.inner_text("#neighbors")
                            assert "filter off" in page.inner_text("#filterState")
                            for w in (375,1280):
                                page.set_viewport_size({"width":w,"height":880})
                                assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
                            page.click("#networkTab")
                            page.select_option(port,"dhcp")
                            assert page.is_checked("#edit [name=forward]")
                            save_profile(dict(mode="dhcp",mtu=1496,vlan=4094,forward=True,discovery=True,router="",address="",prefix=24))
                            page.uncheck("#edit [name=forward]")
                            save_profile(dict(mode="dhcp",mtu=1496,vlan=4094,forward=False,discovery=True,router="",address="",prefix=24))
                            last=page.request.get(url+"/api/status?device=Test-02").json()["last"]
                            assert "eth_mtu" not in last and "eth_vlan" not in last
                            assert post("settings?device=Test-02",revision=1,settings=portal).status==409
                            print("PASS firmware-only settings preserved, gateway and discovery editable")
                            assert post("remove?device=Test-02",confirm="wrong").status==422
                            page.click("#remove")
                            page.fill("#drop input","Test-02")
                            with page.expect_response("**/api/remove?device=Test-02") as removed:
                                page.click("#drop .danger")
                            assert removed.value.ok
                        new=post("enroll",device="Test-02",settings=portal).json()
                        assert page.request.get(url+"/api/status?device=Test-02").json()["last"] is None
                        with connect(second,additional_headers={"Authorization":"Bearer "+new["key"]},proxy=None) as fresh:
                            replacement=post("key?device=Test-02").json()["key"]
                            fresh.send(json.dumps(direct))
                            assert json.loads(fresh.recv(3))["settings"]==ack["settings"]
                        with connect(second,additional_headers={"Authorization":"Bearer "+replacement},proxy=None) as replaced:
                            replaced.send(json.dumps(direct))
                            assert json.loads(replaced.recv(3))["revision"]==1
                        try:
                            with connect(second,additional_headers={"Authorization":"Bearer "+new["key"]},proxy=None):
                                raise AssertionError("old key accepted after rotation")
                        except InvalidStatus as exc:
                            assert exc.response.status_code==403
                        try:
                            with connect(second,additional_headers=headers,proxy=None):
                                raise AssertionError("revoked token accepted")
                        except InvalidStatus as exc:
                            assert exc.response.status_code==403
                        expired=post("enroll",device="Expired",settings=portal).json()
                        with sqlite3.connect(env["BG_DB"]) as db:
                            db.execute("UPDATE devices SET expires=1 WHERE id='Expired'")
                        try:
                            with connect(endpoint.replace("Test-01","Expired"),additional_headers={"Authorization":"Bearer "+expired["key"]},proxy=None):
                                raise AssertionError("expired key accepted")
                        except InvalidStatus as exc:
                            assert exc.response.status_code==403
                        print("PASS theme, enrollment, profile validation, isolated devices, settings, removal and re-enrollment")
                    with sqlite3.connect(env["BG_DB"]) as db:
                        assert db.execute("SELECT count(*) FROM operator_sessions").fetchone()==(1,)
                        db.execute("UPDATE operator_sessions SET expires=0")
                    assert page.request.get(url+"/api/devices",headers={"X-BG-Activity":"1"}).status==401
                    page.click("#logout")
                    page.wait_for_selector("#login:visible")
                    assert not errors,errors
                    browser.close()
                    print("PASS traffic rates and range, auth, WebSocket admission and refresh, mobile and desktop layout, logout")
            finally:
                server.terminate()


if __name__=="__main__":
    test()
