#!/usr/bin/env python3
"""Compile actual board/worker/USB/PM components with distinct kernel models."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
env = os.environ.copy()
for key in ("CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "OBJC_INCLUDE_PATH"):
    env.pop(key, None)
flags = [
    "gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-g", "-pthread",
    "-fsanitize=address,undefined", "-fno-omit-frame-pointer",
    "-DCONFIG_RASPI4B_USB_HID_RUNTIME",
]
with tempfile.TemporaryDirectory(prefix="sinxos-hid-board-") as directory:
    build = Path(directory)
    for wheel in (False, True):
        abi = ["-DCONFIG_INPUT_MOUSE_WHEEL"] if wheel else []
        objects = []
        for source in (
            "tests/input/inputdev_fixture.c", "drivers/input/input_upper.c",
            "drivers/input/usb_hid_input.c", "drivers/input/usb_hid_inputdev.c",
            "bsp/arm64/raspi4b/src/raspi4b_hid_inputdev.c",
            "bsp/arm64/raspi4b/src/raspi4b_hid_inputdev_shell.c",
        ):
            target = build / (Path(source).stem + ".o")
            subprocess.run(
                flags + abi + ["-I" + str(root / p) for p in
                               ("tests/input/include", "tests/genet/include", "")]
                + ["-c", str(root / source), "-o", str(target)],
                env=env, check=True,
            )
            objects.append(str(target))
        sources = (
            "tests/usb/test_raspi4b_hid_board_runtime.c",
            "tests/usb/owner_fixture.c",
            "bsp/arm64/raspi4b/src/raspi4b_xhci_owner.c",
            "bsp/arm64/raspi4b/src/raspi4b_pcie_owner.c",
            "bsp/arm64/raspi4b/src/raspi4b_xhci_dma.c",
            "bsp/arm64/raspi4b/src/raspi4b_usb_hid.c",
            "drivers/usb/usb_hid_boot.c", "drivers/usb/usb_config.c",
            "drivers/usb/usb_hub.c", "drivers/usb/xhci.c",
            "drivers/watchdog/bcm2835_pm_guard.c",
            "drivers/watchdog/bcm2835_pm_wdt.c",
        )
        binary = build / "composition"
        subprocess.run(
            flags + ["-DCONFIG_BCM2835_PM_WDT_GUARD",
                     "-DCONFIG_RASPI4B_XHCI_SELFTEST",
                     "-DCONFIG_DEVICEIO_BASEADDR=0xfe000000u",
                     "-DRASPI4B_PCIE_CPU_WINDOW_BASE=0x600000000ull",
                     "-DRASPI4B_PCIE_CPU_WINDOW_SIZE=0x10000u"]
            + ["-I" + str(root / p) for p in
               ("tests/usb/include", "tests/thermal/include",
                "tests/genet/include", "tests/usb/shell_include", "")]
            + [str(root / p) for p in sources] + objects + ["-o", str(binary)],
            env=env, check=True,
        )
        subprocess.run([str(binary)], env=env, check=True)
