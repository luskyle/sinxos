#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${SINXOS_SD_READ_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli-sd-read-test/sinxos-init}"
AUTO_KERNEL="${SINXOS_SD_READ_AUTO_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli-sd-readonly/sinxos-init}"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"

printf 'QEMU SD read kernel: %s\nQEMU SD read-only kernel: %s\n' \
  "${KERNEL}" "${AUTO_KERNEL}"
for kernel in "${KERNEL}" "${AUTO_KERNEL}"; do
  if [[ ! -f "${kernel}" ]]; then
    printf 'SD read image not found: %s\n' "${kernel}" >&2
    exit 2
  fi
done

for tool in dtc fdtput timeout sha256sum truncate python3 "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

DTB="$(mktemp)"
LOG="$(mktemp)"
IMAGE="$(mktemp)"
LARGE_IMAGE="$(mktemp)"
trap 'rm -f -- "${DTB}" "${LOG}" "${IMAGE}" "${LARGE_IMAGE}"' EXIT
truncate -s 64M "${IMAGE}"
python3 - "${IMAGE}" <<'PY'
import sys

with open(sys.argv[1], "r+b") as image:
    image.write(bytes((i * 13 + 19) % 256 for i in range(512)))
    image.write(bytes((i * 17 + 23) % 256 for i in range(512)))
    image.seek(-512, 2)
    image.write(bytes((i * 7 + 37) % 256 for i in range(512)))
PY
ORIGINAL_HASH="$(sha256sum "${IMAGE}" | cut -d ' ' -f 1)"
FIRST_CRC="$(python3 -c 'import sys,zlib; print("%08x" % zlib.crc32(open(sys.argv[1],"rb").read(512)))' "${IMAGE}")"
SECOND_CRC="$(python3 -c 'import sys,zlib; f=open(sys.argv[1],"rb"); f.seek(512); print("%08x" % zlib.crc32(f.read(512)))' "${IMAGE}")"
LAST_CRC="$(python3 -c 'import sys,zlib; f=open(sys.argv[1],"rb"); f.seek(-512,2); print("%08x" % zlib.crc32(f.read(512)))' "${IMAGE}")"
dtc -I dts -O dtb -o "${DTB}" "${ROOT_DIR}/tests/dtinfo/fixture.dts"
fdtput -c "${DTB}" /emmc2bus
fdtput -t x "${DTB}" /emmc2bus '#address-cells' 2
fdtput -t x "${DTB}" /emmc2bus '#size-cells' 1
fdtput -t x "${DTB}" /emmc2bus ranges 0 7e000000 0 fe000000 1800000
fdtput -c "${DTB}" /emmc2bus/mmc@7e340000
fdtput -t s "${DTB}" /emmc2bus/mmc@7e340000 compatible brcm,bcm2711-emmc2
fdtput -t x "${DTB}" /emmc2bus/mmc@7e340000 reg 0 7e340000 100
fdtput -t x "${DTB}" /emmc2bus/mmc@7e340000 interrupts 0 7e 4

run_case() {
  local expected="$1"
  shift
  set +e
  { sleep 3; printf 'echo sd-read-test-ready\r'; sleep 1; } |
    timeout 6s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
      -smp 4 -display none -serial stdio -monitor none -no-reboot \
      -device "loader,file=${DTB},addr=0x3ff00000" "$@" >"${LOG}" 2>&1
  local status=$?
  set -e
  local output
  output="$(<"${LOG}")"
  if [[ "${status}" -ne 124 ]] ||
     ! grep -Fq "${expected}" "${LOG}" ||
     [[ "${output}" != *$'\r\nsd-read-test-ready\r\n'* ]]; then
    cat "${LOG}"
    printf 'SD read test failed: expected %s\n' "${expected}" >&2
    exit 1
  fi
}

run_case 'SDREADTEST FAIL stage=cmd8 sectors=0 first=00000000 second=00000000 last=00000000 error=-110'
run_case "SDREADTEST PASS stage=ready sectors=131072 first=${FIRST_CRC} second=${SECOND_CRC} last=${LAST_CRC} error=0" \
  -drive "if=none,id=sdtest,format=raw,file=${IMAGE}" \
  -device sd-card,drive=sdtest,bus=/generic-sdhci/sd-bus
truncate -s 4G "${LARGE_IMAGE}"
python3 - "${IMAGE}" "${LARGE_IMAGE}" <<'PY'
import sys

with open(sys.argv[1], "rb") as source, open(sys.argv[2], "r+b") as target:
    target.write(source.read(1024))
    source.seek(-512, 2)
    target.seek(-512, 2)
    target.write(source.read(512))
PY
LARGE_HASH="$(sha256sum "${LARGE_IMAGE}" | cut -d ' ' -f 1)"
run_case "SDREADTEST PASS stage=ready sectors=8388608 first=${FIRST_CRC} second=${SECOND_CRC} last=${LAST_CRC} error=0" \
  -drive "if=none,id=sdtest,format=raw,file=${LARGE_IMAGE}" \
  -device sd-card,drive=sdtest,bus=/generic-sdhci/sd-bus
fdtput -t s "${DTB}" /emmc2bus/mmc@7e340000 status disabled
run_case 'SDREADTEST FAIL stage=probe sectors=0 first=00000000 second=00000000 last=00000000 error=-19'
fdtput -t s "${DTB}" /emmc2bus/mmc@7e340000 status okay
KERNEL="${AUTO_KERNEL}"
run_case 'SD: initialization failed at cmd8: -110'
run_case 'SD: /dev/mmcsd0 ready (read-only)' \
  -drive "if=none,id=sdtest,format=raw,file=${IMAGE}" \
  -device sd-card,drive=sdtest,bus=/generic-sdhci/sd-bus

if [[ "$(sha256sum "${IMAGE}" | cut -d ' ' -f 1)" != "${ORIGINAL_HASH}" ]]; then
  printf 'Read-only SD test unexpectedly changed the image.\n' >&2
  exit 1
fi
if [[ "$(sha256sum "${LARGE_IMAGE}" | cut -d ' ' -f 1)" != "${LARGE_HASH}" ]]; then
  printf 'Read-only SD test unexpectedly changed the large image.\n' >&2
  exit 1
fi

printf 'Raspberry Pi 4B QEMU SD read-only tests passed.\n'
