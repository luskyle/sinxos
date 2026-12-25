#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0

import unittest
import zlib
from io import BytesIO
from pathlib import Path
from unittest.mock import patch

from test_rpi4b_hardware_ram import run, serial_load_timeout
from test_rpi4b_hardware_vfs import Guest, SHELL, UBOOT


class FakeGuest:
    def __init__(self) -> None:
        self.transfers = ["Bytes transferred = 5"]
        self.pings = ["host is alive"]
        self.checksums = [(1, 2), (1, 2)]
        self.image_crc = zlib.crc32(b"image")
        self.diagnostic = "NETTEST PASS"
        self.loader_help = "loadx - load binary file over serial line (xmodem mode)"
        self.events = []
        self.shell_responses = []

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
        if marker == SHELL:
            self.events.append(command)
            return self.shell_responses.pop(0)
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
        if command == "help loadx":
            return self.loader_help
        return ""

    def send(self, command: str, terminate: bool = True) -> None:
        self.events.append(command)

    def until(self, marker: bytes, timeout: int,
              abort_on: bytes | None = None) -> str:
        assert marker and timeout > 0
        output = "SD READY" if self.events[-1] == "reset" else self.diagnostic
        if abort_on and abort_on.decode() in output:
            raise RuntimeError("Unexpected UART output")
        return output


class RamBootTests(unittest.TestCase):
    def setUp(self) -> None:
        self.guest = FakeGuest()

    def test_serial_timeout_scales_and_remains_bounded(self) -> None:
        self.assertEqual(serial_load_timeout(1), 300)
        self.assertEqual(serial_load_timeout(240 * 2048), 300)
        self.assertEqual(serial_load_timeout(240 * 2048 + 1), 301)
        self.assertEqual(serial_load_timeout(1130496), 612)
        self.assertEqual(serial_load_timeout(100 * 1024 * 1024), 900)
        for size in (0, -1):
            with self.assertRaisesRegex(RuntimeError, "Empty serial image"):
                serial_load_timeout(size)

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
        self.assertIn("setenv tftpdstp 69", self.guest.events)

    def test_unprivileged_tftp_port_is_temporary(self) -> None:
        run(self.guest, "unique.img", b"image", "192.168.1.2",
            "192.168.1.3", "255.255.255.0", ["NETTEST PASS"],
            "SD READY", 2, tftp_port=1069)
        self.assertIn("setenv tftpdstp 1069", self.guest.events)
        self.assertNotIn("saveenv", self.guest.events)
        self.assertIn("reset", self.guest.events)

    def test_invalid_tftp_port_does_not_touch_board(self) -> None:
        for port in (0, -1, 65536):
            with self.assertRaisesRegex(RuntimeError, "TFTP port"):
                run(self.guest, "unique.img", b"image", "192.168.1.2",
                    "192.168.1.3", "255.255.255.0", ["NETTEST PASS"],
                    "SD READY", 2, tftp_port=port)
        self.assertEqual(self.guest.events, [])

    def test_serial_load_skips_network_and_checks_crc(self) -> None:
        with patch("test_rpi4b_hardware_ram.load_xmodem",
                   return_value=(0, 5)) as loader:
            run(self.guest, "unique.img", b"image", "192.168.1.2",
                "192.168.1.3", "255.255.255.0", ["NETTEST PASS"],
                "SD READY", 2, serial_image=Path("unique.img"))
        loader.assert_called_once_with(self.guest, Path("unique.img"))
        self.assertFalse(any(command.startswith(("ping ", "tftpboot ", "setenv "))
                             for command in self.guest.events))
        self.assertIn("booti 0x80000 - 0x02600000", self.guest.events)
        self.assertIn("reset", self.guest.events)

    def test_serial_size_mismatch_restores_without_boot(self) -> None:
        with patch("test_rpi4b_hardware_ram.load_xmodem",
                   return_value=(0, 1024)):
            with self.assertRaisesRegex(RuntimeError, "size mismatch"):
                run(self.guest, "unique.img", b"image", "192.168.1.2",
                    "192.168.1.3", "255.255.255.0", ["NETTEST PASS"],
                    "SD READY", 2, serial_image=Path("unique.img"))
        self.assertNotIn("booti 0x80000 - 0x02600000", self.guest.events)
        self.assertIn("reset", self.guest.events)

    def test_serial_crc_mismatch_restores_without_boot(self) -> None:
        self.guest.image_crc = 0
        with patch("test_rpi4b_hardware_ram.load_xmodem", return_value=(0, 5)):
            with self.assertRaisesRegex(RuntimeError, "checksum mismatch"):
                run(self.guest, "unique.img", b"image", "192.168.1.2",
                    "192.168.1.3", "255.255.255.0", ["NETTEST PASS"],
                    "SD READY", 2, serial_image=Path("unique.img"))
        self.assertNotIn("booti 0x80000 - 0x02600000", self.guest.events)
        self.assertIn("reset", self.guest.events)

    def test_serial_loader_unknown_state_is_not_reset(self) -> None:
        with patch("test_rpi4b_hardware_ram.load_xmodem",
                   side_effect=TimeoutError("Loader did not return")):
            with self.assertRaises(TimeoutError):
                run(self.guest, "unique.img", b"image", "192.168.1.2",
                    "192.168.1.3", "255.255.255.0", ["NETTEST PASS"],
                    "SD READY", 2, serial_image=Path("unique.img"))
        self.assertNotIn("reset", self.guest.events)

    def test_shell_commands_run_after_diagnostic(self) -> None:
        self.guest.shell_responses = ["FB open error=0",
                                      "FB close error=0"]
        run(self.guest, "unique.img", b"image", "192.168.1.2",
            "192.168.1.3", "255.255.255.0", ["NETTEST PASS"],
            "SD READY", 2, shell_commands=["fb open", "fb close"])
        self.assertLess(self.guest.events.index("fb open"),
                        self.guest.events.index("fb close"))
        self.assertLess(self.guest.events.index("fb close"),
                        self.guest.events.index("echo SINXOS_RAM_OK"))

    def test_missing_serial_loader_restores_without_transfer(self) -> None:
        self.guest.loader_help = "Unknown command 'loadx'"
        with patch("test_rpi4b_hardware_ram.load_xmodem") as loader:
            with self.assertRaisesRegex(RuntimeError, "does not advertise"):
                run(self.guest, "unique.img", b"image", "192.168.1.2",
                    "192.168.1.3", "255.255.255.0", ["NETTEST PASS"],
                    "SD READY", 2, serial_image=Path("unique.img"))
        loader.assert_not_called()
        self.assertIn("reset", self.guest.events)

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

    def test_runtime_failed_with_closed_marker_still_restores(self) -> None:
        self.guest.diagnostic = (
            "WIFIRUNTIMETEST FAIL error=-110 rounds=1 closed=1 cleanup=0")
        with self.assertRaisesRegex(RuntimeError, "Missing diagnostic output"):
            run(self.guest, "unique.img", b"image", "192.168.1.2",
                "192.168.1.3", "255.255.255.0", ["WIFIRUNTIMETEST PASS"],
                "SD READY", 2, restore_marker="closed=1 cleanup=0")
        self.assertIn("reset", self.guest.events)
        self.assertIn("SINXOS_SD_RESTORED", self.guest.events[-1])

    def test_runtime_uncertain_close_does_not_reboot(self) -> None:
        self.guest.diagnostic = (
            "WIFIRUNTIMETEST FAIL error=-117 closed=0 cleanup=-117")
        with self.assertRaisesRegex(RuntimeError, "Restore refused"):
            run(self.guest, "unique.img", b"image", "192.168.1.2",
                "192.168.1.3", "255.255.255.0", ["WIFIRUNTIMETEST PASS"],
                "SD READY", 2, restore_marker="closed=1 cleanup=0")
        self.assertNotIn("reset", self.guest.events)

    def test_runtime_missing_prompt_does_not_assume_recovery(self) -> None:
        with patch.object(self.guest, "until",
                          side_effect=RuntimeError("UART prompt timeout")):
            with self.assertRaisesRegex(RuntimeError, "UART prompt timeout"):
                run(self.guest, "unique.img", b"image", "192.168.1.2",
                    "192.168.1.3", "255.255.255.0", ["WIFIRUNTIMETEST PASS"],
                    "SD READY", 2, restore_marker="closed=1 cleanup=0")
        self.assertNotIn("reset", self.guest.events)

    def test_unexpected_reboot_does_not_restore_again(self) -> None:
        self.guest.diagnostic = (
            "Synchronous Abort\nU-Boot 2025.01\nSD READY\nsinxos-rpi4b> ")
        with self.assertRaisesRegex(RuntimeError, "Unexpected UART output"):
            self.run_boot()
        self.assertEqual(self.guest.events.count("enter_uboot"), 1)
        self.assertNotIn("reset", self.guest.events)
        self.assertNotIn("echo SINXOS_RAM_OK", self.guest.events)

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


class ResetGuest(FakeGuest):
    def __init__(self) -> None:
        super().__init__()
        self.reset_responses = [
            ("WATCHDOGTEST PASS\n"
             "WATCHDOGRESET ARMED timeout_ms=3000", b"timeout_ms=3000"),
            ("\nU-Boot ", b"\nU-Boot "),
            ("2025.01\nHit any key", b"Hit any key"),
            ("U-Boot> ", UBOOT),
        ]

    def until(self, marker: bytes, timeout: int,
              abort_on: bytes | None = None) -> str:
        if self.events[-1] == "reset":
            return super().until(marker, timeout, abort_on)
        output, expected_marker = self.reset_responses.pop(0)
        assert marker == expected_marker
        if abort_on and abort_on.decode() in output:
            raise RuntimeError("Unexpected UART output")
        return output


class WatchdogResetTests(unittest.TestCase):
    def setUp(self) -> None:
        self.guest = ResetGuest()

    def run_boot(self) -> None:
        with patch("test_rpi4b_hardware_ram.time.monotonic",
                   side_effect=[100.0, 103.2]):
            run(self.guest, "unique.img", b"image", "192.168.1.2",
                "192.168.1.3", "255.255.255.0", ["WATCHDOGTEST PASS"],
                "SD READY", 2, reset_marker="timeout_ms=3000")

    def test_expiration_restores_and_checks_storage(self) -> None:
        self.run_boot()
        self.assertIn(" ", self.guest.events)
        self.assertIn("reset", self.guest.events)
        self.assertEqual(self.guest.checksums, [])
        self.assertNotIn("echo SINXOS_RAM_OK", self.guest.events)
        self.assertEqual(self.guest.events.count("enter_uboot"), 1)

    def test_premature_reset_fails_and_restores(self) -> None:
        with patch("test_rpi4b_hardware_ram.time.monotonic",
                   side_effect=[100.0, 100.1]):
            with self.assertRaisesRegex(RuntimeError, "reset timing"):
                run(self.guest, "unique.img", b"image", "192.168.1.2",
                    "192.168.1.3", "255.255.255.0", ["WATCHDOGTEST PASS"],
                    "SD READY", 2, reset_marker="timeout_ms=3000")
        self.assertIn("reset", self.guest.events)
        self.assertEqual(self.guest.checksums, [])

    def test_changed_card_blocks_final_boot(self) -> None:
        self.guest.checksums = [(1, 2), (1, 3)]
        with self.assertRaisesRegex(RuntimeError, "partition changed"):
            self.run_boot()
        self.assertNotIn("reset", self.guest.events)

    def test_unexpected_shell_is_not_rebooted(self) -> None:
        self.guest.reset_responses[1] = (SHELL.decode(), b"\nU-Boot ")
        with self.assertRaisesRegex(RuntimeError, "Unexpected UART output"):
            self.run_boot()
        self.assertNotIn("reset", self.guest.events)

    def test_reset_before_armed_marker_is_rejected(self) -> None:
        self.guest.reset_responses[0] = ("\nU-Boot ", b"timeout_ms=3000")
        with self.assertRaisesRegex(RuntimeError, "Unexpected UART output"):
            self.run_boot()
        self.assertNotIn("reset", self.guest.events)

    def test_missing_selftest_result_still_restores(self) -> None:
        self.guest.reset_responses[0] = (
            "WATCHDOGRESET ARMED timeout_ms=3000", b"timeout_ms=3000")
        with self.assertRaisesRegex(RuntimeError, "Missing diagnostic output"):
            self.run_boot()
        self.assertIn("reset", self.guest.events)


class UnexpectedResetGuest(FakeGuest):
    def __init__(self) -> None:
        super().__init__()
        self.pending = bytearray(b"PCIEGUARD ARMED\nU-Boot 2025.01")
        self.abort = True

    def until(self, marker: bytes, timeout: int,
              abort_on: bytes | None = None) -> str:
        if self.events[-1] == "reset":
            return super().until(marker, timeout, abort_on)
        if self.abort:
            self.abort = False
            raise RuntimeError("Unexpected UART output")
        if marker == b"Hit any key":
            return "PCIEGUARD ARMED\nU-Boot 2025.01\nHit any key"
        assert marker == UBOOT
        return UBOOT.decode()


class UnexpectedResetTests(unittest.TestCase):
    def run_boot(self, guest: FakeGuest, recover: bool) -> None:
        run(guest, "unique.img", b"image", "192.168.1.2",
            "192.168.1.3", "255.255.255.0", ["PCIEBRINGUP PASS"],
            "SD READY", 2, recover_unexpected_reset=recover)

    def test_explicit_recovery_keeps_failure_and_restores(self) -> None:
        guest = UnexpectedResetGuest()
        with self.assertRaisesRegex(RuntimeError, "Unexpected UART output"):
            self.run_boot(guest, True)
        self.assertIn(" ", guest.events)
        self.assertIn("reset", guest.events)
        self.assertEqual(guest.checksums, [])

    def test_default_does_not_interact_with_unknown_boot(self) -> None:
        guest = UnexpectedResetGuest()
        with self.assertRaisesRegex(RuntimeError, "Unexpected UART output"):
            self.run_boot(guest, False)
        self.assertNotIn(" ", guest.events)
        self.assertNotIn("reset", guest.events)

    def test_timeout_without_banner_is_not_reset(self) -> None:
        guest = UnexpectedResetGuest()
        guest.pending = bytearray(b"PCIEGUARD ARMED")
        with self.assertRaisesRegex(RuntimeError, "Unexpected UART output"):
            self.run_boot(guest, True)
        self.assertNotIn(" ", guest.events)
        self.assertNotIn("reset", guest.events)


class UartAbortTests(unittest.TestCase):
    def setUp(self) -> None:
        self.guest = Guest.__new__(Guest)
        self.guest.fd = 123
        self.guest.log = BytesIO()
        self.guest.pending = bytearray()

    def test_reboot_banner_split_across_reads(self) -> None:
        chunks = [b"exception\r\nU-Bo", b"ot 2025.01\r\n" + SHELL]
        with patch("test_rpi4b_hardware_vfs.select.select",
                   return_value=([123], [], [])), \
             patch("test_rpi4b_hardware_vfs.os.read", side_effect=chunks):
            with self.assertRaisesRegex(RuntimeError, "Unexpected UART output"):
                self.guest.until(SHELL, 1, abort_on=b"\nU-Boot ")

    def test_prompt_precedes_later_banner(self) -> None:
        self.guest.pending.extend(SHELL + b"\r\nU-Boot 2025.01")
        self.assertEqual(self.guest.until(SHELL, 1, abort_on=b"\nU-Boot "),
                         SHELL.decode())
        self.assertTrue(self.guest.pending.startswith(b"\r\nU-Boot "))


if __name__ == "__main__":
    unittest.main()
