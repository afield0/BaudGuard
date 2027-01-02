"""RP2350 bench programmer via the Walter USB console and IO17/18."""
import argparse
import hashlib
import os
from pathlib import Path
import struct
import time

from bridge import Walter

FLASH = 0x10000000
RAM = 0x20000000
DHCSR = 0xe000edf0
DEMCR = 0xe000edfc
AIRCR = 0xe000ed0c
MAILBOX = RAM + 0x1ff00
STAGE = RAM + 0x20000
LIMIT = 256 * 1024
BUILD = Path(__file__).resolve().parent / "pico" / "build"


def ram_image(path):
    # ELF32 e_entry is the SDK's debugger entry, distinct from the reset vector.
    elf = path.with_suffix(".elf").read_bytes()
    data = path.read_bytes()
    entry, = struct.unpack_from("<I", elf, 24)
    if (elf[:6] != b"\x7fELF\x01\x01" or not RAM <= entry < RAM + len(data)
            or len(data) > MAILBOX - RAM or not entry & 1):
        raise ValueError("Expected an RP2350 SRAM image")
    return entry, data + b"\0" * (-len(data) % 4)


def blocks(address, length):
    if address < 0 or length < 0 or address + length > 2**32 or address % 4 or length % 4:
        raise ValueError("SWD needs word alignment")
    while length:
        n = min(length, 1024 - address % 1024)
        yield address, n
        length -= n
        address += n


class Pico:
    def __init__(self, board):
        self.ask = board.ask
        if self.ask("swd on") != "4c013477":
            raise RuntimeError("Unexpected debug port")
        if self.word(0x40000000) & 0x0fffffff != 0x4927:
            raise RuntimeError("Expected an RP2350")

    def read(self, address, length):
        data = bytearray()
        for addr, n in blocks(address, length):
            part = bytes.fromhex(self.ask(f"swd r {addr:08x} {n//4}"))
            if len(part) != n:
                raise RuntimeError(f"Short read at {addr:#x}")
            data.extend(part)
        return data

    def write(self, address, data):
        for addr, n in blocks(address, len(data)):
            part = data[addr-address:addr-address+n]
            self.ask(f"swd w {addr:08x} {n//4} {part.hex()}")

    def word(self, address):
        return int.from_bytes(self.read(address, 4), "little")

    def put(self, address, value):
        self.write(address, struct.pack("<I", value))

    def backup(self, dest):
        digest = hashlib.sha256()
        with os.fdopen(os.open(dest, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600), "wb") as f:
            for offset in range(0, 2 * 1024 * 1024, 65536):
                data = self.read(FLASH + offset, 65536)
                f.write(data)
                digest.update(data)
                print(f"Saved {f.tell()//1024} KiB", flush=True)
        print("SHA256", digest.hexdigest())

    def wait_bits(self, addr, mask, expected, timeout=2):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            value = self.word(addr)
            if value & mask == expected:
                return
            time.sleep(.01)
        raise TimeoutError(f"{addr:#x} returned {value:#x}, expected {expected:#x}")

    def register(self, reg, value):
        self.put(DHCSR + 8, value)
        self.put(DHCSR + 4, 0x10000 | reg)
        self.wait_bits(DHCSR, 0x10000, 0x10000)

    def reset(self, halt=False):
        self.put(DHCSR, 0xa05f0003)
        self.wait_bits(DHCSR, 0x20000, 0x20000)
        self.put(DEMCR, int(halt))  # catch first instruction after reset
        self.put(AIRCR, 0x05fa0004)
        time.sleep(.05)
        self.ask("swd on")
        if halt:
            self.wait_bits(DHCSR, 0x20000, 0x20000)
            self.put(DEMCR, 0)
        else:
            self.put(DHCSR, 0xa05f0000)

    def checked_write(self, addr, data):
        self.write(addr, data)
        if self.read(addr, len(data)) != data:
            raise RuntimeError(f"SRAM readback mismatch at {addr:#x}")

    def start(self, path):
        entry, data = ram_image(path)
        self.reset(halt=True)
        self.put(MAILBOX, 0)
        self.checked_write(RAM, data)
        self.register(16, 1 << 24)  # Thumb xPSR
        self.register(15, entry & ~1)
        self.put(DHCSR, 0xa05f0001)
        print(f"Started {path.name} in RAM at {entry:#x}", flush=True)

    def install(self, image, backup):
        data = image.read_bytes()
        if len(data) < 512 or len(data) > LIMIT:
            raise ValueError("Invalid image length")
        sp, pc = struct.unpack_from("<II", data)
        if not (RAM < sp <= RAM + 0x82000 and FLASH <= pc < FLASH + len(data) and pc & 1):
            raise ValueError("Expected a flash-linked Pico application")
        data += b"\xff" * (-len(data) % 4096)
        saved = backup.read_bytes()
        if len(saved) < len(data) or saved[:len(data)] != self.read(FLASH, len(data)):
            raise RuntimeError("Back up the current Pico flash first")
        if data == saved[:len(data)]:
            print("Already installed and verified")
            return
        try:
            self.start(BUILD / "loader.bin")
            self.wait_bits(MAILBOX, 0xffffffff, 0x52454144)
            if self.read(FLASH, len(data)) != saved[:len(data)]:
                raise RuntimeError("Backup disagrees with loader XIP read")
            self.checked_write(STAGE, data)
            self.put(MAILBOX + 8, len(data))
        except BaseException:
            # Before the commit command, flash is intact. Resume the old app.
            self.reset()
            raise
        print(f"Verified {len(data)} staged bytes. Programming...", flush=True)
        self.put(MAILBOX + 12, 0x42475052)
        self.wait_bits(MAILBOX, 0xffffffff, 3, timeout=40)
        if self.read(FLASH, len(data)) != data:
            raise RuntimeError("Flash verify failed")
        print("Verified flash", hashlib.sha256(data).hexdigest())
        self.reset()
        time.sleep(.5)
        if self.read(FLASH, len(data)) != data:
            raise RuntimeError("Post-reset flash verify failed")
        print("Post-reset verification passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-p", "--port", required=True)
    parser.add_argument("action", choices=["backup", "install", "loader", "reset"])
    parser.add_argument("path", nargs="?", type=Path)
    parser.add_argument("--backup", type=Path)
    args = parser.parse_args()
    if args.action in ("backup", "install") and not args.path:
        parser.error("path required")
    if args.action == "install" and not args.backup:
        parser.error("current --backup required")
    with Walter(args.port) as board:
        try:
            pico = Pico(board)
            if args.action == "backup":
                pico.backup(args.path)
            elif args.action == "loader":
                try:
                    pico.start(BUILD / "loader.bin")
                    pico.wait_bits(MAILBOX, 0xffffffff, 0x52454144)
                    print("Loader ready, flash unchanged")
                finally:
                    pico.reset()
            elif args.action == "reset":
                pico.reset()
            else:
                pico.install(args.path, args.backup)
        finally:
            board.ask("swd off")


if __name__ == "__main__":
    main()
