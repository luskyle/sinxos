#!/usr/bin/env python3
"""Pulse a CH340 USB serial relay to power-cycle a Raspberry Pi 4B.

The relay protocol is the one documented in
docs/rpi4b-usb-serial-relay-manual.md: 9600 8N1, HEX commands starting with
0xA0, channel 0x01, and a trailing checksum of (d1 + d2 + d3) & 0xff.
"""

import argparse
import os
import select
import sys
import termios
import time


START = 0xA0
CHANNEL = 0x01
OP_CLOSE = 0x00
OP_OPEN = 0x01
OP_CLOSE_FEEDBACK = 0x02
OP_OPEN_FEEDBACK = 0x03
OP_TOGGLE_FEEDBACK = 0x04
OP_STATUS = 0x05


def frame(channel, op):
    data = bytes((START, channel, op))
    return data + bytes(((sum(data) & 0xFF),))


def configure(fd):
    attrs = termios.tcgetattr(fd)
    attrs[0] &= ~(termios.IGNBRK | termios.BRKINT | termios.PARMRK |
                  termios.ISTRIP | termios.INLCR | termios.IGNCR |
                  termios.ICRNL | termios.IXON)
    attrs[1] &= ~termios.OPOST
    attrs[2] &= ~(termios.CSIZE | termios.PARENB)
    attrs[2] |= termios.CS8 | termios.CREAD | termios.CLOCAL
    attrs[3] &= ~(termios.ECHO | termios.ECHONL | termios.ICANON |
                  termios.ISIG | termios.IEXTEN)
    attrs[6][termios.VMIN] = 0
    attrs[6][termios.VTIME] = 0
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    termios.tcflush(fd, termios.TCIOFLUSH)


def exchange(fd, data, timeout):
    os.write(fd, data)
    deadline = time.monotonic() + timeout
    received = b""
    while time.monotonic() < deadline:
        ready, _, _ = select.select([fd], [], [], 0.05)
        if not ready:
            continue
        chunk = os.read(fd, 32)
        if chunk:
            received += chunk
            if len(received) >= 4:
                break
    return received


def status(fd, timeout):
    reply = exchange(fd, frame(CHANNEL, OP_STATUS), timeout)
    if len(reply) < 4:
        raise RuntimeError(f"no status reply (got {reply.hex() or 'nothing'})")
    reply = reply[:4]
    if reply[0] != START or reply[1] != CHANNEL:
        raise RuntimeError(f"unexpected status frame {reply.hex()}")
    if (sum(reply[:3]) & 0xFF) != reply[3]:
        raise RuntimeError(f"bad status checksum {reply.hex()}")
    return reply[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="/dev/ttyUSB0")
    parser.add_argument("--channel", type=int, default=CHANNEL,
                        choices=range(1, 0xFF), metavar="1..254")
    parser.add_argument("--pulse-ms", type=int, default=1000,
                        help="time the relay stays closed (default 1000)")
    parser.add_argument("--settle-ms", type=int, default=5000,
                        help="wait after release before returning")
    parser.add_argument("--timeout", type=float, default=0.5,
                        help="serial reply timeout in seconds")
    parser.add_argument("--dry-run", action="store_true",
                        help="print the commands without sending them")
    args = parser.parse_args()

    if not 100 <= args.pulse_ms <= 2000:
        parser.error("--pulse-ms must be between 100 and 2000")

    open_frame = frame(args.channel, OP_OPEN)
    close_frame = frame(args.channel, OP_CLOSE)
    query = frame(args.channel, OP_STATUS)

    if args.dry_run:
        for label, value in (("query", query), ("open", open_frame),
                             ("close", close_frame)):
            print(f"{label}: {value.hex(' ').upper()}")
        return 0

    fd = os.open(args.port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        configure(fd)
        state = status(fd, args.timeout)
        print(f"initial state: {'closed' if state == 0 else 'open'}")

        os.write(fd, open_frame)
        time.sleep(args.pulse_ms / 1000.0)
        os.write(fd, close_frame)
        time.sleep(0.1)
        state = status(fd, args.timeout)
        if state != 0:
            raise RuntimeError(f"relay did not release (state={state})")
        print(f"pulsed {args.pulse_ms} ms; relay released")
        time.sleep(args.settle_ms / 1000.0)
        return 0
    finally:
        # Always leave the relay open, even if a step above failed.
        try:
            os.write(fd, close_frame)
        except OSError:
            pass
        os.close(fd)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except RuntimeError as error:
        print(f"error: {error}", file=sys.stderr)
        sys.exit(1)
