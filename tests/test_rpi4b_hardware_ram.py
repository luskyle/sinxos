#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0

"""Boot a diagnostic image in Pi 4B RAM and restore the documented SD boot."""

import argparse
import ipaddress
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
import zlib

from test_rpi4b_hardware_vfs import Guest, SHELL, UBOOT, require


def uart_irq_challenge(guest: Guest) -> str:
    output = guest.until(b"UARTIRQTEST READY\n", 30,
                         abort_on=b"\nU-Boot ").replace("\r", "")
    digits = "0123456789abcdef"
    for block in range(32):
        guest.send("".join(digits[(block + i) % 16] for i in range(128)),
                   terminate=False)
        output += guest.until(f"UARTIRQTEST BLOCK {block}\n".encode(), 30,
                              abort_on=b"\nU-Boot ").replace("\r", "")
    return output


def load_xmodem(guest: Guest, image: Path) -> tuple[int, int]:
    """Return only after seeing U-Boot again; never infer a safe prompt."""
    guest.send("loadx 0x80000")
    was_blocking = os.get_blocking(guest.fd)
    os.set_blocking(guest.fd, True)
    try:
        try:
            result = subprocess.run(
                ["sx", "-k", "-b", str(image)], stdin=guest.fd,
                stdout=guest.fd, stderr=guest.log,
                timeout=serial_load_timeout(image.stat().st_size))
            code = result.returncode
        except subprocess.TimeoutExpired:
            # CAN is an XMODEM cancellation, issued only in the known loader.
            os.write(guest.fd, b"\x18\x18\x18")
            code = -1
    finally:
        os.set_blocking(guest.fd, was_blocking)

    output = guest.until(UBOOT, 20).replace("\r", "")
    match = re.search(r"Total Size\s*=\s*0x([0-9a-fA-F]+)", output)
    print(output, flush=True)
    return code, int(match.group(1), 16) if match is not None else -1


def serial_load_timeout(size: int) -> int:
    """Bound the loader using a conservative 2 KiB/s plus startup margin."""
    require(size > 0, "Empty serial image")
    return min(900, max(300, (size + 2047) // 2048 + 60))


def run(guest: Guest, filename: str, image: bytes, server: str, client: str,
        netmask: str, expected: list[str], restored: str, attempts: int,
        restore_marker: str | None = None,
        reset_marker: str | None = None,
        recover_unexpected_reset: bool = False,
        uart_irq_test: bool = False, tftp_port: int = 69,
        serial_image: Path | None = None,
        shell_commands: list[str] | None = None) -> None:
    require(1 <= tftp_port <= 65535, "TFTP port must be between 1 and 65535")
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

        if serial_image is not None:
            require("xmodem" in command("help loadx").lower(),
                    "U-Boot does not advertise an XMODEM loader")
            state = "unknown"
            print("Loading RAM image through XMODEM-1K.", flush=True)
            code, size = load_xmodem(guest, serial_image)
            state = "uboot"
            require(code == 0 and size == len(image),
                    "XMODEM image load failed or size mismatch")
            state = "unknown"
            actual_crc = guest.checksum(0x80000, len(image))
            state = "uboot"
            require(actual_crc == zlib.crc32(image),
                    "XMODEM image checksum mismatch")
        else:
            for setting in (f"setenv ipaddr {client}",
                            f"setenv serverip {server}",
                            f"setenv netmask {netmask}",
                            f"setenv tftpdstp {tftp_port}",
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
        if reset_marker is not None:
            output = guest.until(reset_marker.encode(), 120,
                                 abort_on=b"\nU-Boot ").replace("\r", "")
            armed_at = time.monotonic()
            output += guest.until(b"\nU-Boot ", 15,
                                  abort_on=SHELL).replace("\r", "")
            reset_elapsed = time.monotonic() - armed_at
            output += guest.until(b"Hit any key", 45).replace("\r", "")
            guest.send(" ", terminate=False)
            output += guest.until(UBOOT, 20).replace("\r", "")
            state = "uboot"
            print(output, flush=True)
            require(2.0 <= reset_elapsed <= 15.0,
                    f"Unexpected watchdog reset timing: {reset_elapsed:.3f}s")
            for marker in expected:
                require(marker in output, f"Missing diagnostic output: {marker}")
            print(f"Watchdog reset confirmed after {reset_elapsed:.3f}s.",
                  flush=True)
            return

        try:
            output = uart_irq_challenge(guest) if uart_irq_test else ""
            output += guest.until(SHELL, 120,
                                  abort_on=b"\nU-Boot ").replace("\r", "")
        except RuntimeError:
            if (recover_unexpected_reset and
                    b"\nU-Boot " in getattr(guest, "pending", b"")):
                output = guest.until(b"Hit any key", 45).replace("\r", "")
                guest.send(" ", terminate=False)
                output += guest.until(UBOOT, 20).replace("\r", "")
                state = "uboot"
                print(output, flush=True)
            raise
        state = ("diagnostic" if restore_marker is None or
                 restore_marker in output else "diagnostic-unsafe")
        print(output, flush=True)
        require(state == "diagnostic",
                "Restore refused: diagnostic safety marker missing; leave board powered on")
        for marker in expected:
            require(marker in output, f"Missing diagnostic output: {marker}")
        for shell_command in shell_commands or []:
            guest.command(shell_command)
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
    parser.add_argument("--tftp-dir", type=Path)
    parser.add_argument("--serial-load", action="store_true",
                        help="load RAM image with U-Boot loadx and sx, bypassing network")
    parser.add_argument("--server", required=True, type=ipaddress.IPv4Address)
    parser.add_argument("--client", required=True, type=ipaddress.IPv4Address)
    parser.add_argument("--netmask", default="255.255.255.0")
    parser.add_argument("--port", default="/dev/ttyUSB0")
    parser.add_argument("--tftp-port", type=int, default=69,
                        help="temporary U-Boot TFTP destination port (default 69)")
    parser.add_argument("--log", required=True, type=Path)
    parser.add_argument("--expect", action="append", required=True)
    parser.add_argument("--restored-expect", required=True)
    parser.add_argument("--attempts", type=int, default=3,
                        help="maximum attempts each for ping and TFTP (1-5)")
    parser.add_argument("--allow-reboot", action="store_true")
    parser.add_argument("--restore-only-after",
                        help="do not warm reboot the diagnostic unless this marker appears")
    parser.add_argument("--expect-reset-after",
                        help="expect a three-second watchdog reset after this marker, then restore SD boot")
    parser.add_argument("--recover-on-reset", action="store_true",
                        help="interrupt an unexpected diagnostic reset, check SD CRCs and restore boot; the test still fails")
    parser.add_argument("--uart-irq-test", action="store_true",
                        help="send 32 guarded 128-byte PL011 RX challenge bursts")
    parser.add_argument("--shell-command", action="append", default=[],
                        help="run one shell command after the diagnostic shell starts")
    args = parser.parse_args()

    if not args.allow_reboot:
        parser.error("--allow-reboot is required for the documented test card")
    if not 1 <= args.attempts <= 5:
        parser.error("--attempts must be between 1 and 5")
    if not 1 <= args.tftp_port <= 65535:
        parser.error("--tftp-port must be between 1 and 65535")
    if (not args.restored_expect or any(not marker for marker in args.expect) or
            args.restore_only_after == "" or args.expect_reset_after == ""):
        parser.error("Expected output markers must not be empty")
    if args.restore_only_after is not None and args.expect_reset_after is not None:
        parser.error("--restore-only-after cannot be combined with --expect-reset-after")
    if args.uart_irq_test and args.expect_reset_after is not None:
        parser.error("--uart-irq-test cannot be combined with --expect-reset-after")
    try:
        network = ipaddress.IPv4Network(f"{args.client}/{args.netmask}",
                                       strict=False)
    except ValueError as exc:
        parser.error(f"Invalid netmask: {exc}")
    if args.server not in network or args.server == args.client:
        parser.error("Server and client must be different addresses on one subnet")
    if args.serial_load and shutil.which("sx") is None:
        parser.error("--serial-load requires the sx XMODEM sender")
    if args.serial_load and len(args.image.read_bytes()) % 1024 != 0:
        parser.error("--serial-load requires a 1024-byte-aligned image size")
    if not args.serial_load and (
            args.tftp_dir is None or not args.tftp_dir.is_dir()):
        parser.error("--tftp-dir must be the existing client-specific TFTP directory")

    image = args.image.read_bytes()
    require(len(image) < 0x2580000 and image[56:60] == b"ARM\x64",
            "Invalid ARM64 image")
    with args.log.open("xb") as log:
        if args.serial_load:
            guest = Guest(args.port, log)
            try:
                run(guest, args.image.name, image, str(args.server),
                    str(args.client), str(network.netmask), args.expect,
                    args.restored_expect, args.attempts, args.restore_only_after,
                    args.expect_reset_after, args.recover_on_reset,
                    args.uart_irq_test, serial_image=args.image.resolve(),
                    shell_commands=args.shell_command)
            finally:
                guest.close()
            return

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
                    args.restored_expect, args.attempts, args.restore_only_after,
                    args.expect_reset_after, args.recover_on_reset,
                    args.uart_irq_test, args.tftp_port,
                    shell_commands=args.shell_command)
            finally:
                guest.close()
        finally:
            temporary.unlink()


if __name__ == "__main__":
    main()
