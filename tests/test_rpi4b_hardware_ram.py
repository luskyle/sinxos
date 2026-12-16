#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0

"""Boot a diagnostic image in Pi 4B RAM and restore the documented SD boot."""

import argparse
import ipaddress
import os
from pathlib import Path
import re
import tempfile
import zlib

from test_rpi4b_hardware_vfs import Guest, SHELL, UBOOT, require


def run(guest: Guest, filename: str, image: bytes, server: str, client: str,
        netmask: str, expected: list[str], restored: str, attempts: int,
        restore_marker: str | None = None) -> None:
    state = "unknown"
    before = None

    def command(text: str) -> str:
        nonlocal state
        state = "unknown"
        result = guest.command(text, UBOOT)
        state = "uboot"
        return result

    try:
        guest.ok("echo SINXOS_RAM_READY", "SINXOS_RAM_READY")
        guest.enter_uboot()
        state = "uboot"
        state = "unknown"
        guest.check_memory(len(image))
        state = "uboot"
        require("mmc0 is current device" in command("mmc dev 0"),
                "Unexpected MMC device")
        state = "unknown"
        before = guest.system_checksums()
        state = "uboot"
        print("Before MBR/system CRC32: %08x %08x" % before, flush=True)

        for setting in (f"setenv ipaddr {client}",
                        f"setenv serverip {server}",
                        f"setenv netmask {netmask}",
                        "setenv netretry no"):
            require(not command(setting),
                    f"U-Boot network setup failed: {setting}")

        for attempt in range(1, attempts + 1):
            output = command(f"ping {server}")
            if "is alive" in output:
                break
            print(f"Ping attempt {attempt} failed: {output}", flush=True)
        else:
            raise RuntimeError("TFTP server is unreachable")
        for attempt in range(1, attempts + 1):
            output = command(f"tftpboot 0x80000 {filename}")
            match = re.search(r"Bytes transferred = (\d+)", output)
            if match is not None and int(match.group(1)) == len(image):
                state = "unknown"
                actual_crc = guest.checksum(0x80000, len(image))
                state = "uboot"
                require(actual_crc == zlib.crc32(image),
                        "TFTP image checksum mismatch")
                break
            print(f"TFTP attempt {attempt} failed: {output}", flush=True)
        else:
            raise RuntimeError("TFTP transfer failed")

        require("Working FDT set to 2600000" in
                command("fdt move ${fdt_addr} 0x02600000 0x20000"),
                "FDT copy failed")
        require("0xd00dfeed" in command("fdt header"),
                "Invalid FDT header")
        state = "unknown"
        guest.send("booti 0x80000 - 0x02600000")
        output = guest.until(SHELL, 120, abort_on=b"\nU-Boot ").replace("\r", "")
        state = ("diagnostic" if restore_marker is None or
                 restore_marker in output else "diagnostic-unsafe")
        print(output, flush=True)
        require(state == "diagnostic",
                "Restore refused: diagnostic safety marker missing; leave board powered on")
        for marker in expected:
            require(marker in output, f"Missing diagnostic output: {marker}")
        guest.ok("echo SINXOS_RAM_OK", "SINXOS_RAM_OK")
    finally:
        if state == "diagnostic":
            state = "unknown"
            guest.enter_uboot()
            state = "uboot"
        if state == "uboot":
            require("mmc0 is current device" in guest.command("mmc dev 0",
                                                             UBOOT),
                    "Unexpected MMC device during recovery")
            if before is not None:
                require(guest.system_checksums() == before,
                        "MBR or system partition changed")
            guest.send("reset")
            output = guest.until(SHELL, 180).replace("\r", "")
            require(restored in output, "Original SD boot was not confirmed")
            guest.ok("echo SINXOS_SD_RESTORED", "SINXOS_SD_RESTORED")
            print("Original SD boot restored.", flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", required=True, type=Path)
    parser.add_argument("--tftp-dir", required=True, type=Path)
    parser.add_argument("--server", required=True, type=ipaddress.IPv4Address)
    parser.add_argument("--client", required=True, type=ipaddress.IPv4Address)
    parser.add_argument("--netmask", default="255.255.255.0")
    parser.add_argument("--port", default="/dev/ttyUSB0")
    parser.add_argument("--log", required=True, type=Path)
    parser.add_argument("--expect", action="append", required=True)
    parser.add_argument("--restored-expect", required=True)
    parser.add_argument("--attempts", type=int, default=3,
                        help="maximum attempts each for ping and TFTP (1-5)")
    parser.add_argument("--allow-reboot", action="store_true")
    parser.add_argument("--restore-only-after",
                        help="do not warm reboot the diagnostic unless this marker appears")
    args = parser.parse_args()

    if not args.allow_reboot:
        parser.error("--allow-reboot is required for the documented test card")
    if not 1 <= args.attempts <= 5:
        parser.error("--attempts must be between 1 and 5")
    if (not args.restored_expect or any(not marker for marker in args.expect) or
            args.restore_only_after == ""):
        parser.error("Expected output markers must not be empty")
    try:
        network = ipaddress.IPv4Network(f"{args.client}/{args.netmask}",
                                       strict=False)
    except ValueError as exc:
        parser.error(f"Invalid netmask: {exc}")
    if args.server not in network or args.server == args.client:
        parser.error("Server and client must be different addresses on one subnet")
    if not args.tftp_dir.is_dir():
        parser.error("--tftp-dir must be the existing client-specific TFTP directory")

    image = args.image.read_bytes()
    require(len(image) < 0x2580000 and image[56:60] == b"ARM\x64",
            "Invalid ARM64 image")
    with args.log.open("xb") as log:
        fd, name = tempfile.mkstemp(prefix="sinxos-ram-", suffix=".img",
                                    dir=args.tftp_dir)
        temporary = Path(name)
        try:
            with os.fdopen(fd, "wb") as stream:
                stream.write(image)
            temporary.chmod(0o644)
            guest = Guest(args.port, log)
            try:
                run(guest, temporary.name, image, str(args.server),
                    str(args.client), str(network.netmask), args.expect,
                    args.restored_expect, args.attempts, args.restore_only_after)
            finally:
                guest.close()
        finally:
            temporary.unlink()


if __name__ == "__main__":
    main()
