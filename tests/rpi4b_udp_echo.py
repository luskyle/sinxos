#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Run a bounded GENET UDP echo peer while executing a RAM hardware test.

Example:
  python3 tests/rpi4b_udp_echo.py -- python3 tests/test_rpi4b_hardware_ram.py ...

Only the configured Pi address/port and diagnostic payload pattern are echoed.
The socket is closed when the child test finishes, including on failure.
"""

import argparse
from pathlib import Path
import socket
import subprocess
import threading


SIZES = (12, 64, 256, 512, 1400)


def valid_payload(data: bytes) -> bool:
    if len(data) < 12 or data[:4] != b"SXGN":
        return False
    sequence = int.from_bytes(data[4:8], "big")
    return (len(data) == SIZES[sequence % len(SIZES)] and
            all(value == (sequence * 17 + index * 31) & 255
                for index, value in enumerate(data[8:], 8)))


class EchoPeer:
    def __init__(self, bind: str, client: str, port: int, counters=None):
        self.client = (client, port)
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            self.socket.bind((bind, port))
            self.socket.settimeout(0.1)
        except BaseException:
            self.socket.close()
            raise
        self.stop = threading.Event()
        self.packets = 0
        self.bytes = 0
        self.rejected = 0
        self.error = None
        self.last_sequence = None
        self.counters = counters
        self.first_counters = None
        self.thread = threading.Thread(target=self._serve, daemon=True)

    def _serve(self):
        try:
            while not self.stop.is_set():
                try:
                    data, address = self.socket.recvfrom(2048)
                except socket.timeout:
                    continue
                if address != self.client or not valid_payload(data):
                    self.rejected += 1
                    continue
                if self.first_counters is None and self.counters is not None:
                    self.first_counters = self.counters()
                if self.socket.sendto(data, address) != len(data):
                    raise OSError("Incomplete UDP echo")
                self.packets += 1
                self.bytes += len(data)
                self.last_sequence = int.from_bytes(data[4:8], "big")
        except OSError as error:
            self.error = error

    def __enter__(self):
        self.thread.start()
        return self

    def __exit__(self, *exc):
        self.stop.set()
        self.thread.join(timeout=1)
        self.socket.close()
        if self.thread.is_alive():
            raise RuntimeError("UDP echo peer did not stop")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="192.168.1.2")
    parser.add_argument("--client", default="192.168.1.3")
    parser.add_argument("--port", type=int, default=55557)
    parser.add_argument("--interface", help="report Linux peer link error counter deltas")
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    command = args.command
    if command[:1] == ["--"]:
        command = command[1:]
    if not command:
        parser.error("Pass the hardware test command after --")
    counters = ("rx_errors", "rx_crc_errors", "rx_frame_errors",
                "rx_length_errors", "rx_fifo_errors", "rx_missed_errors")

    def link_counters():
        if not args.interface:
            return {}
        root = Path("/sys/class/net") / args.interface / "statistics"
        return {name: int((root / name).read_text()) for name in counters}

    before = link_counters()
    if before:
        print(f"Peer link counters before: {before}", flush=True)
    diagnostic_end = None
    with EchoPeer(args.bind, args.client, args.port, link_counters) as peer:
        print(f"UDP echo ready at {args.bind}:{args.port}", flush=True)
        with subprocess.Popen(command, stdout=subprocess.PIPE,
                              text=True, bufsize=1) as process:
            try:
                for line in process.stdout:
                    if diagnostic_end is None and line.startswith("GENETNETTEST "):
                        diagnostic_end = link_counters()
                    print(line, end="", flush=True)
                returncode = process.wait()
            except BaseException:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
                raise
    print(f"UDP echo stopped packets={peer.packets} bytes={peer.bytes} "
          f"last_sequence={peer.last_sequence} rejected={peer.rejected} "
          f"error={peer.error}", flush=True)
    after = link_counters()
    if before:
        print(f"Peer link counter deltas: "
              f"{ {name: after[name] - before[name] for name in counters} }",
              flush=True)
        if peer.first_counters and diagnostic_end:
            print(f"Peer link deltas from first UDP to diagnostic result: "
                  f"{ {name: diagnostic_end[name] - peer.first_counters[name] for name in counters} }",
                  flush=True)
            print(f"Peer link deltas before first UDP: "
                  f"{ {name: peer.first_counters[name] - before[name] for name in counters} }",
                  flush=True)
    return returncode or (1 if peer.error else 0)


if __name__ == "__main__":
    raise SystemExit(main())
