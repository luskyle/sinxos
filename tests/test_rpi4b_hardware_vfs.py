#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0

"""Opt-in VFS regression for the documented Pi 4B two-partition test card."""

import argparse
import fcntl
import hashlib
import os
from pathlib import Path
import re
import select
import termios
import time
from typing import BinaryIO
import zlib


SHELL = b"sinxos-rpi4b> "
UBOOT = b"U-Boot> "


def require(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


class Guest:
    def __init__(self, port: str, log: BinaryIO):
        self.log = log
        self.pending = bytearray()
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        try:
            fcntl.flock(self.fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            fcntl.ioctl(self.fd, termios.TIOCEXCL)
        except OSError:
            os.close(self.fd)
            raise

    def close(self) -> None:
        try:
            fcntl.ioctl(self.fd, termios.TIOCNXCL)
        finally:
            os.close(self.fd)

    def send(self, text: str, terminate: bool = True) -> None:
        data = (text + ("\r" if terminate else "")).encode("ascii")
        self.log.write(b"\n>>> " + data + b"\n")
        self.log.flush()
        deadline = time.monotonic() + 5
        while data:
            remaining = deadline - time.monotonic()
            require(remaining > 0, f"UART write timeout: {text}")
            require(bool(select.select([], [self.fd], [], remaining)[1]),
                    f"UART not writable: {text}")
            count = os.write(self.fd, data)
            require(count > 0, "UART closed during write")
            data = data[count:]

    def until(self, marker: bytes, timeout: float = 45,
              abort_on: bytes | None = None) -> str:
        deadline = time.monotonic() + timeout
        while True:
            index = self.pending.find(marker)
            abort_index = self.pending.find(abort_on) if abort_on else -1
            require(abort_index < 0 or (index >= 0 and index < abort_index),
                    f"Unexpected UART output {abort_on!r} while waiting for "
                    f"{marker!r}: "
                    f"{self.pending.decode('ascii', 'replace')[-2000:]}")
            if index >= 0:
                end = index + len(marker)
                result = bytes(self.pending[:end])
                del self.pending[:end]
                return result.decode("ascii", "replace")
            remaining = deadline - time.monotonic()
            require(remaining > 0,
                    f"UART timeout waiting for {marker!r}: "
                    f"{self.pending.decode('ascii', 'replace')[-2000:]}")
            if select.select([self.fd], [], [], min(0.2, remaining))[0]:
                data = os.read(self.fd, 8192)
                require(bool(data), "UART disconnected")
                self.pending.extend(data)
                self.log.write(data)
                self.log.flush()

    def command(self, text: str, marker: bytes = SHELL) -> str:
        self.send(text)
        response = self.until(marker).replace("\r", "")
        require(response.endswith(marker.decode()), "Missing command prompt")
        body = response[:-len(marker)].lstrip("\n")
        echo, separator, body = body.partition("\n")
        require(echo == text, f"Unexpected command response: {response}")
        require(bool(separator), f"Missing command response line: {response}")
        return body.strip("\n")

    def ok(self, text: str, expected: str = "") -> None:
        body = self.command(text)
        require(body == expected,
                f"{text}: expected {expected!r}, got {body!r}")

    def error(self, text: str, number: int) -> None:
        body = self.command(text)
        require(re.fullmatch(r"[^:\n]+: .+ \(" + str(number) + r"\)", body)
                is not None, f"{text}: expected errno {number}, got {body!r}")

    def enter_uboot(self) -> None:
        self.send("reboot")
        self.until(b"Hit any key", 45)
        self.send(" ", terminate=False)
        self.until(UBOOT, 20)

    def check_memory(self, image_size: int) -> None:
        body = self.command("bdinfo", UBOOT)
        memory = re.findall(
            r"memory\[\d+\]\s+\[(0x[0-9a-f]+)-(0x[0-9a-f]+)\]", body)
        reserved = re.findall(
            r"reserved\[\d+\]\s+\[(0x[0-9a-f]+)-(0x[0-9a-f]+)\]", body)
        require(bool(memory) and bool(reserved), "Missing U-Boot memory map")
        for start, size in ((0x80000, image_size), (0x2600000, 0x23000),
                            (0x3000000, 0x3000000)):
            end = start + size - 1
            require(any(int(a, 16) <= start and end <= int(b, 16)
                        for a, b in memory), "Scratch range outside DRAM")
            require(all(end < int(a, 16) or start > int(b, 16)
                        for a, b in reserved),
                    "Scratch range overlaps U-Boot reserved memory")

    def checksum(self, address: int, size: int) -> int:
        body = self.command(f"crc32 {address:x} {size:x}", UBOOT)
        match = re.search(r"==>\s*([0-9a-fA-F]{8})\b", body)
        if match is None:
            raise RuntimeError(f"Missing CRC32 result: {body}")
        return int(match.group(1), 16)

    def system_checksums(self) -> tuple[int, int]:
        result = []
        for start, sectors in ((0, 1), (2048, 98304)):
            body = self.command(
                f"mmc read 0x03000000 {start:x} {sectors:x}", UBOOT)
            require(f"{sectors} blocks read: OK" in body,
                    f"System read failed: {body}")
            result.append(self.checksum(0x3000000, sectors * 512))
        return result[0], result[1]

    def boot(self, filename: str, image: bytes) -> None:
        body = self.command(
            f"fatload mmc 0:1 0x00080000 {filename}", UBOOT)
        require(re.search(rf"\b{len(image)} bytes read\b", body) is not None,
                f"SD image length mismatch: {body}")
        require(self.checksum(0x80000, len(image)) == zlib.crc32(image),
                "SD image CRC32 mismatch")
        body = self.command(
            "fdt move ${fdt_addr} 0x02600000 0x20000", UBOOT)
        require("Working FDT set to 2600000" in body,
                f"FDT copy failed: {body}")
        body = self.command("fdt header", UBOOT)
        require("0xd00dfeed" in body, f"Invalid FDT header: {body}")
        self.send("booti 0x00080000 - 0x02600000")
        body = self.until(SHELL, 90)
        require("SinxOS Raspberry Pi 4B shell ready" in body and
                "SD: FAT root mounted read-write" in body,
                f"Hardware FAT startup failed: {body}")


def exercise(guest: Guest, root: str) -> None:
    guest.error(f"ls {root}", 2)
    guest.ok(f"mkdir {root}")
    guest.ok(f"mkdir {root}/D")
    guest.ok(f"touch {root}/D/LEAF.TXT")
    guest.ok(f"ls {root}/D/.", "LEAF.TXT")
    guest.ok(f"ls {root}/D/..", "D")
    guest.ok(f"ls /dev/..{root}/D", "LEAF.TXT")
    guest.ok(f"writefile {root}/D/../SRC.TXT hardware-vfs-20261215")
    guest.ok(f"writefile {root}/DST.TXT previous-target-must-be-truncated")
    guest.ok(f"cp {root}/D/../SRC.TXT {root}/DST.TXT")
    guest.ok(f"mkdir {root}/AFTER")
    guest.ok(f"cat {root}/DST.TXT", "hardware-vfs-20261215")
    guest.error(f"cp {root}/SRC.TXT {root}/D/../SRC.TXT", 22)
    guest.error(f"cp {root}/SRC.TXT {root.lower()}/src.txt", 22)
    guest.ok(f"cat {root}/SRC.TXT", "hardware-vfs-20261215")
    guest.ok(f"touch {root}/EMPTY1.TXT")
    guest.ok(f"touch {root}/EMPTY2.TXT")
    guest.ok(f"cp {root}/EMPTY1.TXT {root}/EMPTY2.TXT")
    guest.error(f"touch {root}/MISSING/../BAD.TXT", 2)
    guest.error(f"mkdir {root}/MISSING/../BADDIR", 2)
    guest.error(f"writefile {root}/SRC.TXT/../BAD.TXT forbidden", 20)
    guest.error(f"ls {root}/BAD.TXT", 2)
    guest.error(f"ls {root}/BADDIR", 2)
    guest.error(f"rmdir {root}/D/.", 22)
    guest.error(f"rmdir {root}/D/..", 39)
    guest.error(f"rm {root}/D/.", 21)
    guest.error(f"mv {root}/D/. {root}/MOVED", 22)
    guest.error(f"mv {root}/SRC.TXT {root}/D/.", 22)
    guest.ok(f"cat {root}/SRC.TXT", "hardware-vfs-20261215")
    guest.ok(f"ls {root}/D", "LEAF.TXT")
    guest.ok(f"mkdir {root}/D/../TEMP")
    guest.ok(f"rmdir {root}/D/../TEMP")
    guest.ok(f"touch {root}/D/../X.TXT")
    guest.ok(f"mv {root}/D/../X.TXT {root}/D/../Y.TXT")
    guest.ok(f"rm {root}/D/../Y.TXT")
    guest.error(f"ls {root}/Y.TXT", 2)
    guest.ok(f"mv {root}/D/../DST.TXT {root}/D/../KEEP.TXT")
    guest.ok(f"cd {root}/D")
    guest.ok("cat ../KEEP.TXT", "hardware-vfs-20261215")
    guest.ok("cd /")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="/dev/ttyUSB0")
    parser.add_argument("--image", required=True, type=Path)
    parser.add_argument("--log", required=True, type=Path)
    parser.add_argument("--scratch-dir", required=True)
    parser.add_argument("--allow-write", action="store_true")
    parser.add_argument("--at-uboot", action="store_true",
                        help="Start at an already interrupted U-Boot prompt")
    args = parser.parse_args()
    if not args.allow_write:
        parser.error("Requires explicit --allow-write on the backed-up test card")
    if (re.fullmatch(r"/[A-Z][A-Z0-9]{0,7}", args.scratch_dir) is None or
            args.scratch_dir == "/DEV"):
        parser.error("Scratch directory must be a new uppercase 8.3 root name")
    if re.fullmatch(r"[A-Za-z0-9_.-]+\.img", args.image.name) is None:
        parser.error("Image filename must be a safe SD .img filename")
    with args.image.open("rb") as stream:
        image = stream.read(0x2580001)
    require(64 <= len(image) <= 0x2580000 and image[56:60] == b"ARM\x64",
            "Invalid ARM64 image or image overlaps the DTB")
    print(f"Hardware UART log: {args.log}", flush=True)
    print(f"Host image SHA-256: {hashlib.sha256(image).hexdigest()}", flush=True)
    with args.log.open("xb") as log:
        guest = Guest(args.port, log)
        try:
            if args.at_uboot:
                require(guest.command("echo SINXOS_HW_SYNC", UBOOT) ==
                        "SINXOS_HW_SYNC", "Unexpected U-Boot prompt")
            else:
                guest.ok("echo SINXOS_HW_SYNC", "SINXOS_HW_SYNC")
                guest.enter_uboot()
            guest.check_memory(len(image))
            guest.command("mmc dev 0", UBOOT)
            layout = guest.command("mmc part", UBOOT)
            require(re.search(r"\b1\s+2048\s+98304\b", layout) is not None and
                    re.search(r"\b2\s+100352\s+62232576\b", layout) is not None,
                    "Not the documented two-partition test card")
            before = guest.system_checksums()
            print("Before MBR/system CRC32: %08x %08x" % before, flush=True)
            guest.boot(args.image.name, image)
            uptime = guest.command("uptime")
            first = re.fullmatch(r"Uptime: (\d+) ms", uptime)
            if first is None:
                raise RuntimeError(f"Invalid uptime: {uptime}")
            time.sleep(1.1)
            uptime = guest.command("uptime")
            second = re.fullmatch(r"Uptime: (\d+) ms", uptime)
            require(second is not None and int(second.group(1)) >
                    int(first.group(1)), "Hardware monotonic clock did not advance")
            exercise(guest, args.scratch_dir)
            guest.enter_uboot()
            guest.command("mmc dev 0", UBOOT)
            require(guest.system_checksums() == before,
                    "MBR or system partition changed after VFS tests")
            guest.boot(args.image.name, image)
            root = args.scratch_dir
            guest.ok(f"cat {root}/SRC.TXT", "hardware-vfs-20261215")
            guest.ok(f"cat {root}/KEEP.TXT", "hardware-vfs-20261215")
            guest.ok(f"cat {root}/D/LEAF.TXT")
            guest.ok(f"ls {root}/AFTER")
            for filename in ("SRC.TXT", "KEEP.TXT", "EMPTY1.TXT",
                             "EMPTY2.TXT", "D/LEAF.TXT"):
                guest.ok(f"rm {root}/{filename}")
            for directory in ("D", "AFTER"):
                guest.ok(f"rmdir {root}/{directory}")
            guest.ok(f"rmdir {root}")
            guest.error(f"ls {root}", 2)
            guest.enter_uboot()
            guest.command("mmc dev 0", UBOOT)
            require(guest.system_checksums() == before,
                    "MBR or system partition changed during scratch cleanup")
            guest.boot(args.image.name, image)
            guest.error(f"ls {root}", 2)
            print("HARDWARE VFS PASS: dot paths, mutation guards, copy "
                  "identity/truncate, reboot persistence, MBR/system CRC32 "
                  "and scratch cleanup; new FAT CLI left running.", flush=True)
        finally:
            guest.close()


if __name__ == "__main__":
    main()
