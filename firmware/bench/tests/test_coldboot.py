"""Offline validation. Never operate devpower in host tests."""
from datetime import datetime, timedelta
import unittest
from unittest.mock import Mock
from coldboot_report import check_case
from coldboot import snapshot


class RecoveryTests(unittest.TestCase):
    def setUp(self):
        self.before = dict(name="off30", boot="a", ms=44000, pico_ms=45000)
        self.after = dict(boot="b", reset="1", ms=1400, elapsed=1.6, pico_ms=1500,
                          host="1", link="1", dhcp="1", usb_ok=True, uart_bad="0", overflow="0")
        self.result = dict(final=self.after, times=dict(sim_s=6, registration_s=24,
                                                       ip_s=24, ping_s=25))
        self.down = datetime.fromisoformat("2027-01-01T12:00:00+00:00")
        self.up = self.down + timedelta(seconds=30)

    def verify(self):
        return check_case(self.before, [self.after], self.result, True, self.down, self.up)

    def test_cold(self):
        self.assertEqual(self.verify(), [])
        self.before["name"] = "off300"
        self.assertIn("power interval unverified", self.verify())

    def test_no_power_loss(self):
        self.after["pico_ms"] = 78000
        self.assertIn("cold start unverified", self.verify())

    def test_esp_only(self):
        self.before["name"] = "esp32"
        self.assertIn("unexpected Pico restart", self.verify())
        self.after.update(reset="3", pico_ms=46500)
        self.assertEqual(self.verify(), [])

    def test_no_ping(self):
        del self.result["times"]["ping_s"]
        self.assertIn("no ICMP reply", self.verify())

    def test_snapshot(self):
        board = Mock()
        board.ask.side_effect = {"uptime":"boot=ec ms=1400 reset=1",
                                 "lte":"registration=roaming ipv4=192.0.2.18 apn=simbase",
                                 "lte radio":"state=monitoring",
                                 "status":"pico=1 ms=1500 host=1", "usb":"empty",
                                 "signal":"rsrp_dbm=-100"}.__getitem__
        s = snapshot(board)
        self.assertEqual(s["pico_ms"],1500)
        self.assertEqual(s["status"], "registration=roaming ipv4=assigned apn=simbase")
