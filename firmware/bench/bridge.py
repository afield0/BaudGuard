"""Single-owner client for the Walter bench console. Requires pyserial."""
import argparse
import time

import serial


class Walter:
    def __init__(self, port):
        self.usb = serial.Serial(port=None, baudrate=115200, timeout=2, write_timeout=2,
                                 exclusive=True)
        # Keep pyserial defaults. Deasserting RTS on open resets Walter on Linux.
        self.usb.port = port
        self.usb.open()
        # Native Serial/JTAG can have boot messages queued until first open.
        try:
            self.usb.reset_input_buffer()
            if self.ask("walter") != "walter_bridge 1":
                raise RuntimeError("Wrong Walter firmware")
        except BaseException:
            self.usb.close()
            raise

    def ask(self, command):
        if not command or not command.isascii() or not command.isprintable() or len(command) >= 2100:
            raise ValueError("Invalid command")
        self.usb.write(command.encode() + b"\n")
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            reply = self.usb.read_until(b"\n", 2200)
            if not reply.endswith(b"\n"):
                break
            if reply.startswith(b"ERR "):
                raise RuntimeError(reply.decode().strip())
            if reply == b"OK\r\n" or reply.startswith(b"OK "):
                return reply[3:].decode("ascii").strip()
        raise TimeoutError("Walter did not answer")

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.usb.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-p", "--port", required=True)
    parser.add_argument("command", nargs="+")
    args = parser.parse_args()
    with Walter(args.port) as board:
        try:
            print(board.ask(" ".join(args.command)))
        except (RuntimeError, TimeoutError) as error:
            parser.exit(1, f"{error}\n")
