"""Local Linux terminal for one serial adapter on the Pico's USB host."""
import argparse
import os
import select
import sys
import termios
import time
import tty

from bridge import Walter


def interact(board, handle, baud):
    if len(handle) != 8 or any(c not in "0123456789abcdef" for c in handle):
        raise ValueError("Expected an eight-digit serial handle")
    if f"serial:{handle}:" not in board.ask("usb"):
        raise RuntimeError("Adapter missing. List USB devices for a fresh handle.")
    fd = sys.stdin.fileno()
    previous = termios.tcgetattr(fd)
    if baud:
        board.ask(f"baud {handle} {baud}")
    print("Connected. Ctrl-] exits.", file=sys.stderr)
    try:
        tty.setraw(fd)
        while True:
            data = bytes.fromhex(board.ask(f"read {handle}"))
            if data:
                sys.stdout.buffer.write(data)
                sys.stdout.buffer.flush()
            if select.select([fd], [], [], 0 if data else .005)[0]:
                chunk = os.read(fd, 128)
                if not chunk:
                    break
                chunk, end, _ = chunk.partition(b"\x1d")
                if chunk:
                    deadline = time.monotonic() + 2
                    while True:
                        try:
                            accepted = int(board.ask(f"write {handle} {chunk.hex()}"))
                            break
                        except RuntimeError as exc:
                            # Only retry explicit zero-acceptance backpressure.
                            if str(exc) != "ERR busy" or time.monotonic() >= deadline:
                                raise
                            time.sleep(.01)
                    if accepted != len(chunk):
                        raise RuntimeError(f"Short write, {accepted} bytes queued")
                if end:
                    break
    finally:
        termios.tcsetattr(fd, termios.TCSADRAIN, previous)
        print(file=sys.stderr)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-p", "--port", required=True)
    parser.add_argument("handle")
    parser.add_argument("--baud", type=int)
    args = parser.parse_args()
    with Walter(args.port) as walter:
        interact(walter, args.handle, args.baud)
