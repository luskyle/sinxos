#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0

"""Prepare external BCM43455 resources for a local Pi 4B diagnostic build."""

import argparse
import gzip
import hashlib
import json
from pathlib import Path


RAM_SIZE = 800 * 1024


def convert_nvram(text: bytes) -> bytes:
    if b"\0" in text:
        raise ValueError("NVRAM text contains NUL")
    entries = {}
    for line in text.decode("ascii").splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        key, separator, value = line.partition("=")
        key, value = key.strip(), value.strip()
        if (not separator or not key or not value or
                any(c.isspace() for c in key) or key in entries):
            raise ValueError(f"Invalid or duplicate NVRAM key: {key!r}")
        entries[key] = value
    for key, expected in (("boardtype", "0x6e4"), ("devid", "0x43ab"),
                          ("sromrev", "11")):
        if entries.get(key) != expected:
            raise ValueError(f"Pi 4B NVRAM requires {key}={expected}")
    binary = b"".join(f"{key}={value}\0".encode("ascii")
                      for key, value in entries.items()) + b"\0"
    binary += bytes((-len(binary)) % 64)
    if len(binary) > 64 * 1024:
        raise ValueError("NVRAM is too large")
    return binary


def validate_layout(firmware: bytes, nvram: bytes, clm: bytes) -> None:
    if len(firmware) < 4 or firmware[:4] in (bytes(4), b"\xff" * 4):
        raise ValueError("Missing firmware reset vector")
    if not clm or len(clm) > 256 * 1024:
        raise ValueError("Invalid CLM length")
    firmware_aligned = (len(firmware) + 3) & ~3
    if firmware_aligned > RAM_SIZE - 4 - len(nvram):
        raise ValueError("Firmware overlaps NVRAM or length token")


def c_array(name: str, data: bytes) -> str:
    rows = [", ".join(f"0x{x:02x}" for x in data[i:i + 16])
            for i in range(0, len(data), 16)]
    return f"static const uint8_t {name}[] =\n{{\n" + \
        "".join(f"  {row},\n" for row in rows) + "};\n\n"


def prepare(firmware_path: Path, nvram_path: Path, clm_path: Path,
            license_path: Path, output: Path) -> dict:
    firmware = firmware_path.read_bytes()
    nvram_text = nvram_path.read_bytes()
    clm = clm_path.read_bytes()
    license_bytes = license_path.read_bytes()
    if license_path.suffix == ".gz":
        license_bytes = gzip.decompress(license_bytes)
    if not license_bytes.strip():
        raise ValueError("Firmware license is empty")
    nvram = convert_nvram(nvram_text)
    validate_layout(firmware, nvram, clm)
    # Preserve each external input and its notices in the build directory.
    output.mkdir(parents=True, exist_ok=True)
    for name, data in (("firmware.bin", firmware), ("nvram.txt", nvram_text),
                       ("nvram.bin", nvram), ("clm_blob", clm),
                       ("firmware-license.txt", license_bytes)):
        (output / name).write_bytes(data)
    source = '#include "bsp/arm64/raspi4b/src/raspi4b_wifi_resources.h"\n\n'
    source += c_array("firmware", firmware)
    source += c_array("nvram", nvram)
    source += c_array("clm", clm)
    source += """const struct bcmf_firmware_image_s g_raspi4b_wifi_resources =
{
  .firmware = firmware,
  .firmware_size = sizeof(firmware),
  .nvram = nvram,
  .nvram_size = sizeof(nvram),
  .clm = clm,
  .clm_size = sizeof(clm)
};
"""
    (output / "resources.c").write_text(source)
    manifest = {
        "board": "raspberrypi,4-model-b",
        "firmware": {"path": str(firmware_path.resolve()),
                     "size": len(firmware),
                     "sha256": hashlib.sha256(firmware).hexdigest()},
        "nvram_text": {"path": str(nvram_path.resolve()),
                       "size": len(nvram_text),
                       "sha256": hashlib.sha256(nvram_text).hexdigest()},
        "nvram_binary": {"size": len(nvram),
                         "sha256": hashlib.sha256(nvram).hexdigest()},
        "clm": {"path": str(clm_path.resolve()), "size": len(clm),
                "sha256": hashlib.sha256(clm).hexdigest()},
        "license": {"path": str(license_path.resolve()),
                    "sha256": hashlib.sha256(license_bytes).hexdigest()},
    }
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    return manifest


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("firmware", "nvram", "clm", "license", "output"):
        parser.add_argument(f"--{name}", type=Path, required=True)
    args = parser.parse_args()
    try:
        manifest = prepare(args.firmware, args.nvram, args.clm, args.license,
                           args.output)
    except (OSError, ValueError, UnicodeError) as error:
        parser.error(str(error))
    print("BCM43455 external resources: firmware=%d nvram=%d clm=%d" %
          (manifest["firmware"]["size"], manifest["nvram_binary"]["size"],
           manifest["clm"]["size"]))


if __name__ == "__main__":
    main()
