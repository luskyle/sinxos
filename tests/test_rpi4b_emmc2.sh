#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${SINXOS_EMMC2_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli-storage-test/sinxos-init}"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"

printf 'QEMU eMMC2 kernel: %s\n' "${KERNEL}"
if [[ ! -f "${KERNEL}" ]]; then
  printf 'eMMC2 image not found: %s\n' "${KERNEL}" >&2
  exit 2
fi

for tool in dtc fdtput timeout sha256sum truncate "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

DTB="$(mktemp)"
LOG="$(mktemp)"
IMAGE="$(mktemp)"
trap 'rm -f -- "${DTB}" "${LOG}" "${IMAGE}"' EXIT
truncate -s 64M "${IMAGE}"
ORIGINAL_HASH="$(sha256sum "${IMAGE}" | cut -d ' ' -f 1)"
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
  { sleep 2; printf 'echo storage-test-ready\r'; sleep 1; } |
    timeout 5s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
      -smp 4 -display none -serial stdio -monitor none -no-reboot \
      -device "loader,file=${DTB},addr=0x3ff00000" "$@" >"${LOG}" 2>&1
  local status=$?
  set -e
  local output
  output="$(<"${LOG}")"
  if [[ "${status}" -ne 124 ]] ||
     ! grep -Fq "${expected}" "${LOG}" ||
     [[ "${output}" != *$'\r\nstorage-test-ready\r\n'* ]]; then
    cat "${LOG}"
    printf 'eMMC2 probe test failed: expected %s\n' "${expected}" >&2
    exit 1
  fi
}

run_case 'EMMC2TEST PASS present=0 '
run_case 'EMMC2TEST PASS present=1 ' \
  -drive "if=none,id=sdtest,format=raw,file=${IMAGE}" \
  -device sd-card,drive=sdtest,bus=/generic-sdhci/sd-bus
fdtput -t s "${DTB}" /emmc2bus/mmc@7e340000 status disabled
run_case 'EMMC2TEST FAIL present=0 state=0x00000000 caps=0x00000000 error=-19'
fdtput -t s "${DTB}" /emmc2bus/mmc@7e340000 status okay
fdtput -t x "${DTB}" /emmc2bus/mmc@7e340000 reg 0 7e340004 fc
run_case 'EMMC2TEST FAIL present=0 state=0x00000000 caps=0x00000000 error=-22'
fdtput -t x "${DTB}" /emmc2bus/mmc@7e340000 reg 0 7e340000 100
fdtput -t x "${DTB}" /emmc2bus/mmc@7e340000 interrupts 0 7d 4
run_case 'EMMC2TEST FAIL present=0 state=0x00000000 caps=0x00000000 error=-22'

if [[ "$(sha256sum "${IMAGE}" | cut -d ' ' -f 1)" != "${ORIGINAL_HASH}" ]]; then
  printf 'Read-only eMMC2 probe unexpectedly changed the SD image.\n' >&2
  exit 1
fi

printf 'Raspberry Pi 4B QEMU eMMC2 read-only probe tests passed.\n'
