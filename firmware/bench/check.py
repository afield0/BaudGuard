"""Exercise the bench data paths from the PC attached to Walter."""
import argparse
import ipaddress
import os
import socket
import time

from serial import SerialException

from bridge import Walter


def status(board):
    return dict(field.split("=", 1) for field in board.ask("status").split())


def read_until(board, command, count, seconds):
    data = bytearray()
    end = time.monotonic() + seconds
    while time.monotonic() < end and len(data) < count:
        data.extend(bytes.fromhex(board.ask(command)))
        if len(data) < count:
            time.sleep(0.01)
    return data


def ethernet(board):
    info = status(board)
    if info["dhcp"] != "1":
        raise RuntimeError("No DHCP lease")
    pico = info["ip"]
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as route:
        # Choose the local interface without sending a packet.
        route.connect((pico, 49152))
        host = route.getsockname()[0]
    if not ipaddress.ip_address(host).is_private:
        raise RuntimeError("Expected a private lab address")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as peer:
        peer.bind((host, 0))
        peer.settimeout(3)
        port = peer.getsockname()[1]
        payload = os.urandom(256)
        print(f"Testing {pico} to {host}:{port}", flush=True)
        target = (pico, int(board.ask(f"udp {host} {port}")))
        peer.sendto(payload, target)
        if read_until(board, "recv", len(payload), 2) != payload:
            raise RuntimeError("Ethernet to Walter mismatch or timeout")
        reply = os.urandom(256)
        if board.ask(f"send {reply.hex()}") != "queued":
            raise RuntimeError("UDP reply rejected")
        data, source = peer.recvfrom(512)
        if source != target or data != reply:
            raise RuntimeError("Walter to Ethernet mismatch")
        print("Ethernet passed, 256 bytes in each direction via Walter")


def loopback(board, handle):
    if len(handle) != 8 or any(c not in "0123456789abcdef" for c in handle):
        raise ValueError("Use the 8-digit serial handle shown by usb")
    if f"serial:{handle}:" not in board.ask("usb"):
        raise RuntimeError("Serial adapter missing")
    if board.ask(f"read {handle}"):
        raise RuntimeError("Unexpected input, check for an isolated TX/RX loopback")
    for size in (1, 63, 64, 65, 256):
        data = os.urandom(size)
        n = board.ask(f"write {handle} {data.hex()}")
        if int(n) != size or read_until(board, f"read {handle}", size, 3) != data:
            raise RuntimeError(f"USB loopback failed at {size} bytes")
    print("USB serial loopback passed at 1, 63, 64, 65 and 256 bytes")


def stream_loopback(board, handle, baud, count):
    """Exercise back-to-back serial requests. Never replay a timed-out write."""
    ports = {item.split(":")[1]: item.split(":")[2:] for item in board.ask("usb").split()
             if item.startswith("serial:")}
    if handle not in ports or ports[handle][1] != "0":
        raise RuntimeError("Need an idle, isolated loopback adapter")
    original = int(ports[handle][0])
    if not 1200 <= original <= 230400:
        raise RuntimeError("Cannot restore original baud rate")
    pending = bytearray()
    sent = received = 0
    try:
        board.ask(f"baud {handle} {baud}")
        time.sleep(0.08)
        if f"serial:{handle}:{baud}:0" not in board.ask("usb").split():
            raise RuntimeError("Baud change not confirmed or unexpected input")
        print("Before:", board.ask("link stats"), flush=True)
        start = progress = time.monotonic()
        while received < count:
            # Up to three chunks outstanding, below Pico's 1024-byte TX FIFO.
            if sent < count and len(pending) <= 512:
                chunk = os.urandom(min(256, count - sent))
                if int(board.ask(f"write {handle} {chunk.hex()}")) != len(chunk):
                    raise RuntimeError(f"Short write after {sent} bytes")
                pending.extend(chunk)
                sent += len(chunk)
            data = bytes.fromhex(board.ask(f"read {handle}"))
            if data:
                if pending[:len(data)] != data:
                    raise RuntimeError(f"Loopback mismatch after {received} verified bytes")
                del pending[:len(data)]
                received += len(data)
                progress = time.monotonic()
            elif time.monotonic() - progress > 3:
                raise TimeoutError(f"Loopback stalled after {received} verified bytes")
            elif len(pending) > 512 or sent == count:
                time.sleep(0.003)
        elapsed = time.monotonic() - start
        time.sleep(0.05)
        if board.ask(f"read {handle}"):
            raise RuntimeError("Unexpected trailing data")
        print(f"{baud} baud, {received} bytes verified in {elapsed:.3f}s ({received/elapsed:.0f} B/s)")
    finally:
        board.ask(f"baud {handle} {original}")
        print("After:", board.ask("link stats"), flush=True)


def wait_usb(port, seconds):
    """Watch status changes across power cycles without writing to adapters."""
    previous = None
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        try:
            with Walter(port) as board:
                info = status(board)
                state = tuple(info[key] for key in ("host", "attach", "hub", "devices", "serial",
                                                     "mounts", "removals", "link", "ip"))
                if state != previous:
                    print(" ".join(f"{k}={v}" for k, v in info.items()), flush=True)
                    print(board.ask("usb"), flush=True)
                if info["hub"] == "1" or int(info["devices"]):
                    return
        except (SerialException, TimeoutError, RuntimeError, OSError) as exc:
            state = str(exc)
            if state != previous:
                print(state, flush=True)
        previous = state
        time.sleep(2)
    raise TimeoutError("No configured USB hub or device before deadline")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("-p", "--port", required=True)
    parser.add_argument("--ethernet", action="store_true", help="UDP round trip to this computer")
    parser.add_argument("--loopback", metavar="HANDLE",
                        help="Sends binary test data. Use only an isolated TX-RX loopback adapter!")
    parser.add_argument("--stream-bytes", type=int, help="Also run a sustained loopback of this many bytes")
    parser.add_argument("--baud", type=int, default=230400, help="Sustained test baud rate")
    parser.add_argument("--count", type=int, default=1)
    parser.add_argument("--wait-usb", type=int, metavar="SECONDS",
                        help="Wait for enumeration, reconnecting to Walter after power changes")
    args = parser.parse_args()
    if args.stream_bytes is not None and (not args.loopback or args.stream_bytes < 1 or
                                          not 1200 <= args.baud <= 230400):
        parser.error("--stream-bytes needs --loopback, a positive size and baud 1200–230400")
    if args.count < 1:
        parser.error("count must be positive")
    if args.wait_usb is not None:
        if args.wait_usb < 1:
            parser.error("wait duration must be positive")
        try:
            wait_usb(args.port, args.wait_usb)
        except TimeoutError as error:
            parser.exit(1, f"{error}\n")
    with Walter(args.port) as board:
        print(board.ask("status"))
        print(board.ask("usb"))
        for _ in range(args.count):
            if args.ethernet:
                ethernet(board)
            if args.loopback:
                loopback(board, args.loopback)
                if args.stream_bytes:
                    stream_loopback(board, args.loopback, args.baud, args.stream_bytes)
        print(board.ask("status"))


if __name__ == "__main__":
    main()
