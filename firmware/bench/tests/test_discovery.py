"""Exercise the actual Pico parser locally with synthetic switch advertisements."""
import ctypes
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

SOURCE=bytes.fromhex("020000000071")

def u16(n):
    return struct.pack("!H",n)

def lldp(ttl=30,port=b"Gi1/0/7",tag=False):
    def tlv(kind,value):
        return u16(kind<<9|len(value))+value
    return (bytes.fromhex("0180c200000e")+SOURCE+(bytes.fromhex("81000064") if tag else b"")+
            u16(0x88cc)+tlv(1,b"\x04"+SOURCE)+tlv(2,b"\x05"+port)+tlv(3,u16(ttl))+
            tlv(4,b"Bench uplink")+tlv(5,b"Lab switch")+tlv(6,b"LLDP fixture")+
            tlv(8,bytes.fromhex("0501c0000207020000000700"))+
            tlv(127,bytes.fromhex("0080c2010064"))+u16(0))

def cdp(ttl=35,port=b"Gi1/0/7"):
    def tlv(kind,value):
        return u16(kind)+u16(4+len(value))+value
    data=(bytes([2,ttl,0,0])+tlv(1,b"Lab switch")+tlv(3,port)+tlv(6,b"CDP fixture")+
          tlv(10,u16(100))+tlv(2,bytes.fromhex("000000010101cc0004c0000207")))
    total=sum(int.from_bytes(data[i:i+2].ljust(2,b"\0"),"big") for i in range(0,len(data),2))
    while total>>16:
        total=(total>>16)+(total&65535)
    body=bytes.fromhex("aaaa0300000c2000")+data[:2]+u16(65535-total)+data[4:]
    return bytes.fromhex("01000ccccccc")+SOURCE+u16(len(body))+body

class Discovery(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as d:
            so=Path(d)/"decode.so"
            src=Path(__file__).resolve().parents[1]/"pico"/"discovery.c"
            subprocess.run(["cc","-std=c11","-shared","-fPIC","-Wall","-Wextra","-Werror",src,"-o",so],check=True)
            cls.lib=ctypes.CDLL(str(so))
            cls.lib.discovery_frame.argtypes=[ctypes.c_char_p,ctypes.c_size_t,ctypes.c_uint32]
            cls.lib.discovery_report.argtypes=[ctypes.c_char_p,ctypes.c_size_t,ctypes.c_uint32]
    def setUp(self):
        self.lib.discovery_clear()
    def receive(self,data,ms=0):
        self.lib.discovery_frame(data,len(data),ms)
    def report(self,ms=0):
        buf=ctypes.create_string_buffer(2048)
        self.lib.discovery_report(buf,len(buf),ms)
        return json.loads(buf.value)
    def test_both(self):
        self.receive(lldp(tag=True))
        self.receive(cdp())
        entries=self.report()
        self.assertEqual([e["protocol"] for e in entries],["LLDP","CDP"])
        for e in entries:
            self.assertEqual((e["port"],e["vlan"],e["address"]),("Gi1/0/7",100,"192.0.2.7"))
        self.receive(lldp(port=b"Gi1/0/8"),1000)
        self.assertEqual(self.report(1000)[0]["changes"],1)
        self.assertEqual(len(self.report(31001)),1)
        self.assertFalse(self.report(35000))
    def test_truncated_and_checksum(self):
        for packet in [lldp(),cdp()]:
            for i in range(len(packet)):
                self.receive(packet[:i])
        self.receive(cdp()[:-1]+b"\0")
        self.assertFalse(self.report())
    def test_shutdown_and_wrap(self):
        self.receive(cdp())
        self.receive(cdp(0))
        self.assertFalse(self.report())
        self.receive(lldp(1,b'port*"\\\r\n'),0xffffff00)
        self.assertEqual(self.report(0)[0]["port"],"port?????")
        self.assertFalse(self.report(744))
