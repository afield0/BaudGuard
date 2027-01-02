"""No hardware, network or firmware build required."""
import contextlib
import io
import os
from pathlib import Path
import pty
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest.mock import Mock, patch

from bridge import Walter
from check import stream_loopback, wait_usb
from pico_swd import FLASH, MAILBOX, Pico, RAM, STAGE, blocks


class ProgrammerTests(unittest.TestCase):
    def test_boundary(self):
        self.assertEqual(list(blocks(1020, 1032)), [(1020, 4), (1024, 1024), (2048, 4)])
        for addr, n in [(1, 4), (0, -4), (0, 5), (0xfffffffc, 8)]:
            with self.assertRaises(ValueError):
                list(blocks(addr, n))

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.old = Path(tmp.name) / "old.bin"
        self.old.write_bytes(b"X" * 4096)
        self.image = Path(tmp.name) / "app.bin"
        self.image.write_bytes(struct.pack("<II", RAM + 0x82000, FLASH + 0x15d) + bytes(504))
        self.pico = Mock(spec=Pico)
        self.pico.read.return_value = self.old.read_bytes()

    def install(self):
        with contextlib.redirect_stdout(io.StringIO()):
            Pico.install(self.pico, self.image, self.old)

    def test_wrong_backup_never_starts_loader(self):
        self.old.write_bytes(b"Y" * 4096)
        with self.assertRaisesRegex(RuntimeError, "Back up"):
            self.install()
        self.pico.start.assert_not_called()
        self.pico.put.assert_not_called()

    def test_staging_failure_resumes_original(self):
        self.pico.checked_write.side_effect = RuntimeError("SRAM")
        with self.assertRaisesRegex(RuntimeError, "SRAM"):
            self.install()
        self.pico.reset.assert_called_once()
        self.pico.put.assert_not_called()

    def test_commit_and_verify(self):
        staged = self.image.read_bytes().ljust(4096, b"\xff")
        self.pico.read.side_effect = [self.old.read_bytes()] * 2 + [staged, staged]
        self.install()
        self.pico.checked_write.assert_called_once_with(STAGE, staged)
        self.assertEqual(self.pico.put.call_args_list, [
            unittest.mock.call(MAILBOX + 8, 4096), unittest.mock.call(MAILBOX + 12, 0x42475052)])
        self.pico.reset.assert_called_once()

    def test_bad_readback_does_not_boot(self):
        with self.assertRaisesRegex(RuntimeError, "Flash verify"):
            self.install()
        self.pico.reset.assert_not_called()


class ConsoleTests(unittest.TestCase):
    def test_reject_control_bytes(self):
        board = Walter.__new__(Walter)
        for cmd in ["", "usb\nswd on", "x\x00", "y" * 2100]:
            with self.assertRaises(ValueError):
                board.ask(cmd)

    def test_watch_reconnects_and_does_not_write_to_device(self):
        with patch("check.Walter") as link, patch("check.time.sleep"), contextlib.redirect_stdout(io.StringIO()):
            board = link.return_value.__enter__.return_value
            board.ask.side_effect = [
                OSError("power disconnected"),
                "host=1 attach=0 hub=0 devices=0 serial=0 mounts=0 removals=0 link=0 ip=0.0.0.0",
                "empty",
                "host=1 attach=1 hub=1 devices=0 serial=0 mounts=0 removals=0 link=1 ip=0.0.0.0",
                "hub:0:1234:5678",
            ]
            wait_usb("test-port", 1)
            self.assertEqual(link.call_count, 3)
            self.assertEqual([c.args[0] for c in board.ask.call_args_list],
                             ["status", "status", "usb", "status", "usb"])

    def test_stream_partial_reads_and_restore(self):
        board = Mock()
        pending = bytearray()
        def ask(cmd):
            if cmd == "usb":
                return "serial:1234abcd:115200:0" if board.ask.call_count == 1 else "serial:1234abcd:230400:0"
            if cmd.startswith("write "):
                chunk = bytes.fromhex(cmd.split()[2])
                pending.extend(chunk)
                return str(len(chunk))
            if cmd.startswith("read "):
                data = pending[:61]
                del pending[:61]
                return data.hex()
            return ""
        board.ask.side_effect = ask
        with patch("check.time.sleep"), contextlib.redirect_stdout(io.StringIO()):
            stream_loopback(board, "1234abcd", 230400, 2049)
        self.assertFalse(pending)
        self.assertEqual(board.ask.call_args_list[-2].args[0], "baud 1234abcd 115200")

    def test_stream_never_replays_uncertain_write(self):
        board = Mock()
        board.ask.side_effect = ["serial:1234abcd:115200:0", "", "serial:1234abcd:230400:0",
                                 "", RuntimeError("ERR pico timeout"), "", ""]
        with patch("check.time.sleep"), contextlib.redirect_stdout(io.StringIO()):
            with self.assertRaisesRegex(RuntimeError, "pico timeout"):
                stream_loopback(board, "1234abcd", 230400, 512)
        commands = [call.args[0] for call in board.ask.call_args_list]
        self.assertEqual(sum(c.startswith("write ") for c in commands), 1)
        self.assertEqual(commands[-2], "baud 1234abcd 115200")

    def test_terminal_round_trip(self):
        # Pseudo terminals on both sides of the client exercise raw mode, the
        # serial handshake, binary data, an explicit busy reply and local exit.
        master, slave = pty.openpty()
        term, stdin = pty.openpty()
        for fd in (master, slave, term, stdin):
            self.addCleanup(os.close, fd)
        handle = "1234abcd"
        payload = b"\x00\x7f\x01\xfftest"
        writes = []
        errors = []
        done = threading.Event()

        def serve():
            try:
                with os.fdopen(os.dup(master), "r+b", buffering=0) as uart:
                    for _ in range(100):
                        cmd = uart.readline().decode().strip()
                        if cmd == "walter":
                            uart.write(b"boot message\r\nOK walter_bridge 1\r\n")
                        elif cmd == "usb":
                            uart.write(f"OK serial:{handle}:115200:0\r\n".encode())
                        elif cmd == "read " + handle:
                            if len(writes) == 2:
                                uart.write(b"OK " + payload.hex().encode() + b"\r\n")
                                os.write(term, b"\x1d")
                                done.set()
                                return
                            uart.write(b"OK \r\n")
                            if not writes:
                                os.write(term, payload)
                        elif cmd.startswith("write " + handle):
                            writes.append(bytes.fromhex(cmd.split()[2]))
                            uart.write(b"ERR busy\r\n" if len(writes) == 1 else b"OK 8\r\n")
                        else:
                            raise AssertionError(cmd)
            except Exception as exc:
                errors.append(exc)

        threading.Thread(target=serve, daemon=True).start()
        result = subprocess.run([sys.executable, "terminal.py", "-p", os.ttyname(slave), handle],
                                stdin=stdin, capture_output=True, timeout=5)
        self.assertFalse(errors)
        self.assertTrue(done.is_set())
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, payload)
        self.assertEqual(writes, [payload, payload])


if __name__ == "__main__":
    unittest.main()
