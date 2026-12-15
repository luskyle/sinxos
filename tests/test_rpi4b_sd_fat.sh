#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${SINXOS_SD_FAT_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli-sd-write-fat/sinxos-init}"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"

printf 'QEMU SD FAT kernel: %s\n' "${KERNEL}"
if [[ ! -f "${KERNEL}" ]]; then
  printf 'SD FAT image not found: %s\n' "${KERNEL}" >&2
  exit 2
fi

for tool in dtc fdtput timeout sha256sum truncate python3 mkfs.fat fsck.fat \
  mcopy mmd mtype "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

DTB="$(mktemp)"
IMAGE="$(mktemp)"
EMPTY="$(mktemp)"
PADDED="$(mktemp)"
PARTITION="$(mktemp)"
BOOT_DIR="$(mktemp -d)"
trap 'rm -f -- "${DTB}" "${IMAGE}" "${EMPTY}" "${PADDED}" "${PARTITION}" "${BOOT_DIR}/config.txt"; rmdir -- "${BOOT_DIR}"' EXIT
truncate -s 256M "${EMPTY}"
printf 'test boot files\n' >"${BOOT_DIR}/config.txt"
rm -f -- "${IMAGE}"
python3 "${ROOT_DIR}/scripts/create_rpi4b_sd_image.py" \
  --boot-dir "${BOOT_DIR}" --output "${IMAGE}" --size 256MiB --boot-size 64MiB
python3 - "${IMAGE}" <<'PY'
import sys

with open(sys.argv[1], "r+b") as disk:
    disk.seek((2048 + 120000) * 512)
    disk.write(b"unchanged system partition sentinel")
PY
cp --sparse=always "${IMAGE}" "${PADDED}"
truncate -s 512M "${PADDED}"
ORIGINAL_HASH="$(sha256sum "${IMAGE}" | cut -d ' ' -f 1)"
EMPTY_HASH="$(sha256sum "${EMPTY}" | cut -d ' ' -f 1)"
SYSTEM_HASH="$(dd if="${IMAGE}" bs=1M count=65 status=none | sha256sum | cut -d ' ' -f 1)"
dtc -I dts -O dtb -o "${DTB}" "${ROOT_DIR}/tests/dtinfo/fixture.dts"
fdtput -t x "${DTB}" /soc ranges \
  1000 0 fe201000 1000 3000 0 fd000000 100 \
  7e201000 0 fe201000 200 7e100000 0 fe100000 1000
fdtput -c "${DTB}" /soc/watchdog@7e100000
fdtput -t s "${DTB}" /soc/watchdog@7e100000 compatible brcm,bcm2711-pm
fdtput -t x "${DTB}" /soc/watchdog@7e100000 reg 7e100000 114
fdtput -c "${DTB}" /emmc2bus
fdtput -t x "${DTB}" /emmc2bus '#address-cells' 2
fdtput -t x "${DTB}" /emmc2bus '#size-cells' 1
fdtput -t x "${DTB}" /emmc2bus ranges 0 7e000000 0 fe000000 1800000
fdtput -c "${DTB}" /emmc2bus/mmc@7e340000
fdtput -t s "${DTB}" /emmc2bus/mmc@7e340000 compatible brcm,bcm2711-emmc2
fdtput -t x "${DTB}" /emmc2bus/mmc@7e340000 reg 0 7e340000 100
fdtput -t x "${DTB}" /emmc2bus/mmc@7e340000 interrupts 0 7e 4

python3 - "${QEMU_BIN}" "${KERNEL}" "${DTB}" "${IMAGE}" "${EMPTY}" "${PADDED}" <<'PY'
import hashlib
import os
import select
import struct
import subprocess
import sys
import time

qemu, kernel, dtb, image, empty, padded = sys.argv[1:]
prompt = b"sinxos-rpi4b> "


class Guest:
    def __init__(self, disk=None, write_protected=False):
        args = [qemu, "-machine", "raspi4b", "-kernel", kernel,
                "-smp", "4", "-display", "none", "-serial", "stdio",
                "-monitor", "none", "-no-reboot",
                "-device", f"loader,file={dtb},addr=0x3ff00000"]
        if disk is not None:
            if write_protected:
                args += ["-global", "generic-sdhci.wp-inverted=on"]
            args += ["-drive", f"if=none,id=sdtest,format=raw,file={disk}",
                     "-device", "sd-card,drive=sdtest,bus=/generic-sdhci/sd-bus"]
        self.proc = subprocess.Popen(args, stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT)
        self.buffer = bytearray()
        self.log = bytearray()

    def until(self, marker, timeout=30):
        deadline = time.monotonic() + timeout
        while True:
            pos = self.buffer.find(marker)
            if pos >= 0:
                end = pos + len(marker)
                data = bytes(self.buffer[:end])
                del self.buffer[:end]
                return data
            remaining = deadline - time.monotonic()
            if remaining <= 0 or self.proc.poll() is not None:
                raise RuntimeError(f"waiting for {marker!r}, status={self.proc.poll()}")
            if select.select([self.proc.stdout], [], [], min(0.5, remaining))[0]:
                data = os.read(self.proc.stdout.fileno(), 8192)
                self.buffer.extend(data)
                self.log.extend(data)

    def command(self, command):
        self.proc.stdin.write(command.encode() + b"\r")
        self.proc.stdin.flush()
        return self.until(prompt)

    def stop(self):
        if self.proc.poll() is None:
            self.proc.terminate()
        try:
            self.proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait(timeout=5)


def require(condition, message):
    if not condition:
        raise RuntimeError(message)

def digest(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.digest()


def rejected_layout(name, change):
    global guest
    with open(image, "r+b") as disk:
        mbr = bytearray(disk.read(512))
        disk.seek(133120 * 512)
        boot = bytearray(disk.read(512))
        original_mbr, original_boot = mbr[:], boot[:]
        change(mbr, boot)
        disk.seek(0)
        disk.write(mbr)
        disk.seek(133120 * 512)
        disk.write(boot)
    before = digest(image)
    try:
        guest = Guest(image)
        output = guest.until(prompt)
        require(b"SD: FAT root unavailable" in output and
                b"FAT root mounted" not in output,
                name + " was not rejected")
        require(b"writefile:" in guest.command("writefile /FAIL.TXT should fail"),
                name + " allowed a file write")
        guest.stop()
        require(digest(image) == before, name + " modified the disk")
    finally:
        if guest is not None:
            guest.stop()
        with open(image, "r+b") as disk:
            disk.write(original_mbr)
            disk.seek(133120 * 512)
            disk.write(original_boot)

def overlap_third(mbr, boot):
    mbr[482] = 0x83
    struct.pack_into("<II", mbr, 486, 133121, 1024)

def set_partition(mbr, index, start, size):
    offset = 446 + index * 16
    mbr[offset:offset + 16] = bytes(16)
    mbr[offset + 4] = 0x83
    struct.pack_into("<II", mbr, offset + 8, start, size)

def overlap_optional_partitions(mbr, boot):
    set_partition(mbr, 2, 100, 1000)
    set_partition(mbr, 3, 500, 100)

def duplicate_optional_partitions(mbr, boot):
    set_partition(mbr, 2, 100, 100)
    set_partition(mbr, 3, 100, 100)

def accepted_padded_layout(name, change):
    global guest
    with open(padded, "r+b") as disk:
        original_mbr = disk.read(512)
        mbr = bytearray(original_mbr)
        change(mbr)
        disk.seek(0)
        disk.write(mbr)
    before = digest(padded)
    try:
        guest = Guest(padded)
        boot = guest.until(prompt)
        require(b"SD: FAT root mounted read-write" in boot and
                b"SDPARTTEST PASS" in boot, name + " was rejected")
        guest.stop()
        require(digest(padded) == before, name + " modified the disk")
    finally:
        if guest is not None:
            guest.stop()
        with open(padded, "r+b") as disk:
            disk.write(original_mbr)


guest = None
try:
    guest = Guest()
    boot = guest.until(prompt)
    require(b"SD: FAT root unavailable at cmd8: -110" in boot,
            "no-card error missing")
    require(b"writefile:" in guest.command("writefile /FAIL.TXT should fail"),
            "no-card root unexpectedly accepted a write")
    guest.stop()

    guest = Guest(empty)
    boot = guest.until(prompt)
    require(b"SD: FAT root unavailable" in boot and b"FAT root mounted" not in boot,
            "invalid FAT image was not rejected")
    require(b"writefile:" in guest.command("writefile /FAIL.TXT should fail"),
            "failed FAT mount unexpectedly accepted a write")
    guest.stop()

    rejected_layout("missing user partition",
                    lambda m, b: m.__setitem__(slice(462, 478), bytes(16)))
    rejected_layout("overlapping partitions",
                    lambda m, b: struct.pack_into("<I", m, 470, 2048))
    rejected_layout("out-of-range partition",
                    lambda m, b: struct.pack_into("<I", m, 474, 524288))
    rejected_layout("wrong partition type", lambda m, b: m.__setitem__(466, 0x83))
    rejected_layout("extended partition", lambda m, b: m.__setitem__(450, 0x0f))
    rejected_layout("overlapping third partition", overlap_third)
    for index in (2, 3):
        rejected_layout(f"partition {index + 1} duplicates system partition",
                        lambda m, b: set_partition(m, index, 2048, 131072))
        rejected_layout(f"partition {index + 1} partially overlaps system",
                        lambda m, b: set_partition(m, index, 2040, 16))
        rejected_layout(f"partition {index + 1} duplicates data partition",
                        lambda m, b: set_partition(m, index, 133120, 391168))
        rejected_layout(f"partition {index + 1} exceeds card",
                        lambda m, b: set_partition(m, index, 524280, 16))
    rejected_layout("fourth partition overlaps data",
                    lambda m, b: set_partition(m, 3, 133121, 1024))
    rejected_layout("third and fourth partitions overlap",
                    overlap_optional_partitions)
    rejected_layout("third and fourth partitions duplicate",
                    duplicate_optional_partitions)
    rejected_layout("protective GPT entry", lambda m, b: m.__setitem__(450, 0xee))
    rejected_layout("wrong volume label",
                    lambda m, b: b.__setitem__(slice(71, 82), b"NOTUSER    "))
    rejected_layout("wrong hidden-sector offset",
                    lambda m, b: struct.pack_into("<I", b, 28, 2048))
    rejected_layout("missing MBR signature", lambda m, b: m.__setitem__(510, 0))

    before = digest(image)
    guest = Guest(image, write_protected=True)
    boot = guest.until(prompt)
    require(b"SD: FAT root unavailable" in boot, "write-protected card mounted")
    require(b"writefile:" in guest.command("writefile /FAIL.TXT should fail"),
            "write-protected root unexpectedly accepted a write")
    guest.stop()
    require(digest(image) == before, "write-protected disk was modified")

    before = digest(padded)
    guest = Guest(padded)
    boot = guest.until(prompt)
    require(b"SD: FAT root mounted read-write" in boot and b"SDPARTTEST PASS" in boot,
            "partition with trailing free space failed")
    guest.stop()
    require(digest(padded) == before, "trailing free space test modified the disk")
    accepted_padded_layout(
        "partitions adjacent to system and data",
        lambda m: (set_partition(m, 2, 1, 2047),
                   set_partition(m, 3, 524288, 10)))
    accepted_padded_layout(
        "adjacent optional partitions",
        lambda m: (set_partition(m, 2, 1, 100),
                   set_partition(m, 3, 101, 100)))

    for disk in (image,):
        guest = Guest(disk)
        boot = guest.until(prompt)
        require(b"SD: FAT root mounted read-write" in boot, "FAT mount failed")
        require(b"SDPARTTEST PASS" in boot, "partition boundary test failed")
        require(b"console\r\n" in guest.command("ls /dev"),
                "pseudo-device overlay unavailable")
        output = guest.command("writefile /HELLO.TXT a longer value to be replaced")
        require(b"writefile:" not in output, "initial writefile failed")
        output = guest.command("writefile /HELLO.TXT hello persistent world")
        require(b"writefile:" not in output, "writefile failed")
        output = guest.command("cat /HELLO.TXT")
        require(b"hello persistent world\r\n" in output, "first read mismatch")
        output = guest.command("cp /HELLO.TXT /COPY.TXT")
        require(b"cp:" not in output, "copy failed")
        require(b"writefile:" not in guest.command(
                    "writefile /COPY.TXT a much longer old destination value"),
                "existing copy destination setup failed")
        require(b"cp:" not in guest.command("cp /HELLO.TXT /COPY.TXT"),
                "copy to an existing file failed")
        require(b"\r\nhello persistent world\r\nsinxos-rpi4b> "
                in guest.command("cat /COPY.TXT"),
                "existing destination was not replaced and truncated")
        for alias in ("/HELLO.TXT", "/hello.txt"):
            require(b"Invalid argument (22)" in guest.command(
                        "cp /HELLO.TXT " + alias),
                    "same-file copy was not rejected: " + alias)
            require(b"\r\nhello persistent world\r\nsinxos-rpi4b> "
                    in guest.command("cat /HELLO.TXT"),
                    "same-file copy damaged source: " + alias)
        require(b"touch:" not in guest.command("touch /EMPTY1.TXT /EMPTY2.TXT"),
                "empty copy fixtures failed")
        require(b"cp:" not in guest.command("cp /EMPTY1.TXT /EMPTY2.TXT"),
                "distinct empty files were confused with the same cluster")
        require(b"Invalid argument (22)" in guest.command(
                    "cp /EMPTY1.TXT /empty1.txt"),
                "same empty file alias was not rejected")
        require(b"mkdir:" not in guest.command("mkdir /TREE"),
                "tree fixture directory creation failed")
        require(b"writefile:" not in guest.command("writefile /TREE/LEAF.TXT test"),
                "tree fixture file creation failed")
        require(b"writefile:" not in guest.command(
                    "writefile /TREE/../DOT.TXT dot persistent data"),
                "FAT dot-parent file creation failed")
        require(b"writefile:" not in guest.command(
                    "writefile /DOTCOPY.TXT a longer value to replace"),
                "FAT dot-copy fixture failed")
        require(b"cp:" not in guest.command("cp /DOT.TXT /TREE/../DOTCOPY.TXT"),
                "FAT dot-parent copy failed")
        require(b"Invalid argument (22)" in guest.command(
                    "cp /DOT.TXT /TREE/../DOT.TXT"),
                "FAT dot-parent self-copy was not rejected")
        require(b"\r\nLEAF.TXT\r\n" in guest.command("ls /TREE/."),
                "FAT terminal dot directory lookup failed")
        require(b"\r\nHELLO.TXT\r\n" in guest.command("ls /TREE/.."),
                "FAT terminal dotdot directory lookup failed")
        require(b"\r\nLEAF.TXT\r\n" in guest.command("ls /dev/../TREE"),
                "FAT lookup failed after leaving pseudo-device overlay")
        require(b"\r\nconsole\r\n" in guest.command("ls /TREE/../dev"),
                "pseudo-device lookup failed after leaving FAT directory")
        require(b"No such file or directory (2)" in guest.command(
                    "writefile /TREE/missing/../BAD.TXT bad"),
                "missing FAT prefix was silently discarded")
        require(b"Not a directory (20)" in guest.command(
                    "writefile /HELLO.TXT/../BAD2.TXT bad"),
                "regular FAT prefix was silently discarded")
        require(b"Invalid argument (22)" in guest.command("rmdir /TREE/."),
                "FAT terminal dot removal was not rejected")
        require(b"Directory not empty (39)" in guest.command("rmdir /TREE/.."),
                "FAT terminal dotdot removal was not rejected")
        require(b"Invalid argument (22)" in guest.command("mv /DOT.TXT /TREE/."),
                "FAT rename to terminal dot was not rejected")
        require(b"mkdir:" not in guest.command("mkdir /TREE/../TEMPDIR"),
                "FAT dot-parent directory creation failed")
        require(b"rmdir:" not in guest.command("rmdir /TREE/../TEMPDIR"),
                "FAT dot-parent directory removal failed")
        require(b"mv:" not in guest.command("mv /DOTCOPY.TXT /TREE/../MOVED.TXT"),
                "FAT dot-parent rename failed")
        for path in ("/DOT.TXT", "/MOVED.TXT"):
            require(b"\r\ndot persistent data\r\nsinxos-rpi4b> "
                    in guest.command("cat " + path),
                    "FAT dot-path operations damaged data: " + path)
        require(b"cd:" not in guest.command("cd /TREE"),
                "tree fixture directory change failed")
        output = guest.command("tree")
        require(b"tree\r\n.\r\n`-- LEAF.TXT\r\n\r\n0 directories, 1 file\r\n"
                in output, "tree current directory failed on FAT")
        require(b"cd:" not in guest.command("cd /"),
                "return to FAT root failed")
        output = guest.command("tree ./TREE")
        require(b"tree ./TREE\r\n./TREE\r\n`-- LEAF.TXT\r\n\r\n0 directories, 1 file\r\n"
                in output, "tree relative directory failed on FAT")
        line = "0123456789" * 8
        for i in range(14):
            option = "" if i == 0 else "--append "
            output = guest.command(f"writefile {option}/MULTI.TXT {line}")
            require(b"writefile:" not in output, "multi-sector write failed")
        require((line.encode() + b"\r\n") * 14 in guest.command("cat /MULTI.TXT"),
                "multi-sector content mismatch")
        guest.proc.stdin.write(b"reboot\r")
        guest.proc.stdin.flush()
        guest.proc.wait(timeout=30)
        require(guest.proc.returncode == 0, "QEMU reboot failed")
        guest.stop()

        guest = Guest(disk)
        boot = guest.until(prompt)
        require(b"SD: FAT root mounted read-write" in boot, "FAT remount failed")
        for path in ("/HELLO.TXT", "/COPY.TXT"):
            require(b"hello persistent world\r\n" in guest.command("cat " + path),
                    "file contents did not survive reboot: " + path)
        for path in ("/DOT.TXT", "/MOVED.TXT"):
            require(b"\r\ndot persistent data\r\nsinxos-rpi4b> "
                    in guest.command("cat " + path),
                    "dot-path file contents did not survive reboot: " + path)
        require((line.encode() + b"\r\n") * 14 in guest.command("cat /MULTI.TXT"),
                "multi-sector content did not survive reboot")
        guest.stop()
except Exception:
    if guest is not None:
        guest.stop()
        sys.stderr.buffer.write(guest.log)
    raise
PY

if [[ "$(sha256sum "${IMAGE}" | cut -d ' ' -f 1)" == "${ORIGINAL_HASH}" ]]; then
  printf 'FAT image did not change after writing.\n' >&2
  exit 1
fi
if [[ "$(sha256sum "${EMPTY}" | cut -d ' ' -f 1)" != "${EMPTY_HASH}" ]]; then
  printf 'Invalid FAT image was unexpectedly modified.\n' >&2
  exit 1
fi
if [[ "$(dd if="${IMAGE}" bs=1M count=65 status=none | sha256sum | cut -d ' ' -f 1)" != "${SYSTEM_HASH}" ]]; then
  printf 'FAT operations unexpectedly modified the MBR or system partition.\n' >&2
  exit 1
fi
dd if="${IMAGE}" of="${PARTITION}" bs=1M skip=1 count=64 status=none
fsck.fat -n "${PARTITION}"
dd if="${IMAGE}" of="${PARTITION}" bs=1M skip=65 count=191 status=none
fsck.fat -n "${PARTITION}"
printf 'Raspberry Pi 4B QEMU SD FAT persistence tests passed.\n'
