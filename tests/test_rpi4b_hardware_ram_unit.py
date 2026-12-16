#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0

import unittest
import zlib

from test_rpi4b_hardware_ram import run
from test_rpi4b_hardware_vfs import UBOOT


class FakeGuest:
    def __init__(self) -> None:
        self.transfers = ["Bytes transferred = 5"]
        self.pings = ["host is alive"]
        self.checksums = [(1, 2), (1, 2)]
        self.image_crc = zlib.crc32(b"image")
        self.diagnostic = "NETTEST PASS"
        self.events = []

    def ok(self, command: str, expected: str) -> None:
        assert command == f"echo {expected}"
        self.events.append(command)

    def enter_uboot(self) -> None:
        self.events.append("enter_uboot")

    def check_memory(self, size: int) -> None:
        assert size == 5

    def system_checksums(self) -> tuple[int, int]:
        return self.checksums.pop(0)

    def checksum(self, address: int, size: int) -> int:
        assert address == 0x80000 and size == 5
        return self.image_crc

    def command(self, command: str, marker: bytes = UBOOT) -> str:
        assert marker == UBOOT
        self.events.append(command)
        if command == "mmc dev 0":
            return "mmc0 is current device"
        if command.startswith("ping "):
            result = self.pings.pop(0)
            if result == "timeout":
                raise TimeoutError("U-Boot prompt timeout")
            return result
        if command.startswith("tftpboot "):
            result = self.transfers.pop(0)
            if result == "timeout":
                raise TimeoutError("U-Boot prompt timeout")
            return result
        if command.startswith("fdt move "):
            return "Working FDT set to 2600000"
        if command == "fdt header":
            return "0xd00dfeed"
        return ""

    def send(self, command: str) -> None:
        self.events.append(command)

    def until(self, marker: bytes, timeout: int) -> str:
        assert marker and timeout > 0
        return "SD READY" if self.events[-1] == "reset" else self.diagnostic


class RamBootTests(unittest.TestCase):
    def setUp(self) -> None:
        self.guest = FakeGuest()

    def run_boot(self) -> None:
        run(self.guest, "unique.img", b"image", "192.168.1.2",
            "192.168.1.3", "255.255.255.0", ["NETTEST PASS"],
            "SD READY", 2)

    def test_retries_then_restores(self) -> None:
        self.guest.transfers = ["Retry count exceeded", "Bytes transferred = 5"]
        self.run_boot()
        self.assertEqual(self.guest.events.count("tftpboot 0x80000 unique.img"), 2)
        self.assertIn("reset", self.guest.events)
        self.assertIn("SINXOS_SD_RESTORED", self.guest.events[-1])

    def test_ping_failure_then_success(self) -> None:
        self.guest.pings = ["ping failed; host is not alive", "host is alive"]
        self.run_boot()
        self.assertEqual(self.guest.events.count("ping 192.168.1.2"), 2)
        self.assertIn("reset", self.guest.events)

    def test_ping_exhaustion_restores_without_transfer(self) -> None:
        self.guest.pings = ["host is not alive", "host is not alive"]
        with self.assertRaisesRegex(RuntimeError, "TFTP server is unreachable"):
            self.run_boot()
        self.assertEqual(self.guest.events.count("ping 192.168.1.2"), 2)
        self.assertNotIn("tftpboot 0x80000 unique.img", self.guest.events)
        self.assertIn("reset", self.guest.events)

    def test_ping_timeout_does_not_reset_unknown_state(self) -> None:
        self.guest.pings = ["timeout"]
        with self.assertRaises(TimeoutError):
            self.run_boot()
        self.assertNotIn("reset", self.guest.events)

    def test_transfer_failure_restores_without_booting(self) -> None:
        self.guest.transfers = ["failed", "failed"]
        with self.assertRaisesRegex(RuntimeError, "TFTP transfer failed"):
            self.run_boot()
        self.assertNotIn("booti 0x80000 - 0x02600000", self.guest.events)
        self.assertIn("reset", self.guest.events)

    def test_missing_diagnostic_restores(self) -> None:
        self.guest.diagnostic = "NETTEST FAIL"
        with self.assertRaisesRegex(RuntimeError, "Missing diagnostic output"):
            self.run_boot()
        self.assertEqual(self.guest.events.count("enter_uboot"), 2)
        self.assertIn("reset", self.guest.events)

    def test_safety_marker_prevents_diagnostic_reboot(self) -> None:
        self.guest.diagnostic = "MAILBOXTEST FAIL error=-110"
        with self.assertRaisesRegex(RuntimeError, "Restore refused"):
            run(self.guest, "unique.img", b"image", "192.168.1.2",
                "192.168.1.3", "255.255.255.0", ["MAILBOXTEST PASS"],
                "SD READY", 2, "MAILBOXTEST PASS error=0")
        self.assertEqual(self.guest.events.count("enter_uboot"), 1)
        self.assertNotIn("reset", self.guest.events)

    def test_safety_marker_allows_recovery(self) -> None:
        self.guest.diagnostic = "MAILBOXTEST PASS error=0 revision=0x1"
        run(self.guest, "unique.img", b"image", "192.168.1.2",
            "192.168.1.3", "255.255.255.0", ["MAILBOXTEST PASS"],
            "SD READY", 2, "MAILBOXTEST PASS error=0")
        self.assertIn("reset", self.guest.events)

    def test_unknown_uboot_state_is_not_reset(self) -> None:
        self.guest.transfers = ["timeout"]
        with self.assertRaises(TimeoutError):
            self.run_boot()
        self.assertNotIn("reset", self.guest.events)

    def test_changed_sd_blocks_reset(self) -> None:
        self.guest.checksums = [(1, 2), (1, 3)]
        with self.assertRaisesRegex(RuntimeError, "partition changed"):
            self.run_boot()
        self.assertNotIn("reset", self.guest.events)

    def test_bad_image_crc_restores_without_booting(self) -> None:
        self.guest.image_crc = 0
        with self.assertRaisesRegex(RuntimeError, "image checksum mismatch"):
            self.run_boot()
        self.assertNotIn("booti 0x80000 - 0x02600000", self.guest.events)
        self.assertIn("reset", self.guest.events)


if __name__ == "__main__":
    unittest.main()
