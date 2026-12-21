#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0

"""Prepare an externally supplied BCM4345 Bluetooth patch for a local build."""

import argparse
import hashlib
import json
from pathlib import Path


MAX_COMMANDS = 4096
MAX_HCD_SIZE = MAX_COMMANDS * (3 + 255)
MODELS = {
    "BCM4345C0.hcd": ("HCI_BCM_MODEL_4345C0", 0x6119),
    "BCM4345C5.hcd": ("HCI_BCM_MODEL_4345C5", 0x6606),
}


def validate_hcd(data: bytes) -> int:
    if not data or len(data) > MAX_HCD_SIZE:
        raise ValueError("HCD size is outside the accepted range")
    offset = 0
    commands = 0
    while offset < len(data):
        if len(data) - offset < 3:
            raise ValueError("HCD ends inside a command header")
        parameters = data[offset + 2]
        if len(data) - offset - 3 < parameters:
            raise ValueError("HCD ends inside command parameters")
        commands += 1
        if commands > MAX_COMMANDS:
            raise ValueError("HCD has too many commands")
        offset += 3 + parameters
    return commands


def validate_license(data: bytes) -> None:
    if not data or len(data) > 1024 * 1024:
        raise ValueError("Firmware license size is outside the accepted range")
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError as error:
        raise ValueError("Firmware license is not UTF-8") from error
    required = ("BlueZ project has permission", "Broadcom", "Cypress",
                "BCM firmware")
    if any(marker not in text for marker in required):
        raise ValueError("Firmware license lacks BlueZ/Broadcom/Cypress notice")


def c_array(name: str, data: bytes) -> str:
    rows = [", ".join(f"0x{x:02x}" for x in data[i:i + 16])
            for i in range(0, len(data), 16)]
    return (f"static const uint8_t {name}[] =\n{{\n" +
            "".join(f"  {row},\n" for row in rows) + "};\n\n")


def prepare(hcd_path: Path, license_path: Path, output: Path) -> dict:
    hcd = hcd_path.read_bytes()
    license_data = license_path.read_bytes()
    model = MODELS.get(hcd_path.name)
    if model is None:
        raise ValueError("HCD filename must be BCM4345C0.hcd or BCM4345C5.hcd")
    commands = validate_hcd(hcd)
    validate_license(license_data)
    hcd_sha = hashlib.sha256(hcd).hexdigest()
    license_sha = hashlib.sha256(license_data).hexdigest()

    output.mkdir(parents=True, exist_ok=True)
    (output / "hcd.bin").write_bytes(hcd)
    (output / "firmware-license.txt").write_bytes(license_data)
    source = ('/* Generated from explicit external inputs; do not hand-edit. */\n'
              '#include "sinxos/stdint.h"\n'
              '#include "drivers/bluetooth/hci_bcm_bringup.h"\n'
              '#include "bsp/arm64/raspi4b/src/raspi4b_bt_firmware_resources.h"\n\n')
    source += c_array("hcd", hcd)
    source += c_array("license_text", license_data)
    source += f"""const struct raspi4b_bt_firmware_resource_s
g_raspi4b_bt_firmware_resource =
{{
  .hcd = hcd,
  .hcd_size = sizeof(hcd),
  .commands = {commands}u,
  .model = {model[0]},
  .model_name = "{hcd_path.stem}",
  .subversion = 0x{model[1]:04x}u,
  .sha256 = "{hcd_sha}",
  .license = license_text,
  .license_size = sizeof(license_text)
}};
"""
    (output / "resources.c").write_text(source)
    manifest = {
        "model": hcd_path.stem,
        "subversion": f"0x{model[1]:04x}",
        "commands": commands,
        "hcd": {"path": str(hcd_path.resolve()), "size": len(hcd),
                "sha256": hcd_sha},
        "license": {"path": str(license_path.resolve()),
                    "size": len(license_data), "sha256": license_sha},
    }
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    return manifest


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("hcd", "license", "output"):
        parser.add_argument(f"--{name}", type=Path, required=True)
    args = parser.parse_args()
    try:
        manifest = prepare(args.hcd, args.license, args.output)
    except (OSError, ValueError) as error:
        parser.error(str(error))
    print("BCM Bluetooth resources: model=%s commands=%d hcd=%d license=%d" %
          (manifest["model"], manifest["commands"], manifest["hcd"]["size"],
           manifest["license"]["size"]))


if __name__ == "__main__":
    main()
