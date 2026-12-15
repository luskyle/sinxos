#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${SINXOS_G0_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli/sinxos-init}"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"

printf 'QEMU kernel: %s\n' "${KERNEL}"
if [[ ! -f "${KERNEL}" ]]; then
  printf 'Selected QEMU kernel not found: %s\n' "${KERNEL}" >&2
  exit 2
fi

for tool in dtc fdtput timeout "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

DTB="$(mktemp)"
LOG="$(mktemp)"
trap 'rm -f -- "${DTB}" "${LOG}"' EXIT
dtc -I dts -O dtb -o "${DTB}" "${ROOT_DIR}/tests/dtinfo/fixture.dts"
fdtput -t x "${DTB}" /soc ranges \
  1000 0 fe201000 1000 3000 0 fd000000 100 \
  7e201000 0 fe201000 200 7e100000 0 fe100000 1000
fdtput -c "${DTB}" /soc/watchdog@7e100000
fdtput -t s "${DTB}" /soc/watchdog@7e100000 compatible brcm,bcm2711-pm
fdtput -t x "${DTB}" /soc/watchdog@7e100000 reg 7e100000 114

fdtput -t s "${DTB}" /soc/watchdog@7e100000 status disabled
set +e
{ sleep 2; printf 'reboot\r'; sleep 1; printf 'echo reset-refused\r'; sleep 1; } |
  timeout 6s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
    -smp 4 -display none -serial stdio -monitor none -no-reboot \
    -device "loader,file=${DTB},addr=0x3ff00000" >"${LOG}" 2>&1
STATUS=$?
set -e
OUTPUT="$(<"${LOG}")"
if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Fq 'reboot: No such device (19)' "${LOG}" ||
   [[ "${OUTPUT}" != *$'\r\nreset-refused\r\n'* ]]; then
  cat "${LOG}"
  printf 'Disabled watchdog was not rejected.\n' >&2
  exit 1
fi

fdtput -t s "${DTB}" /soc/watchdog@7e100000 status okay
fdtput -t x "${DTB}" /soc/watchdog@7e100000 reg 7e100100 100
set +e
{ sleep 2; printf 'reboot\r'; sleep 1; printf 'echo bad-address-refused\r'; sleep 1; } |
  timeout 6s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
    -smp 4 -display none -serial stdio -monitor none -no-reboot \
    -device "loader,file=${DTB},addr=0x3ff00000" >"${LOG}" 2>&1
STATUS=$?
set -e
OUTPUT="$(<"${LOG}")"
if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Fq 'reboot: Invalid argument (22)' "${LOG}" ||
   [[ "${OUTPUT}" != *$'\r\nbad-address-refused\r\n'* ]]; then
  cat "${LOG}"
  printf 'Invalid watchdog address was not rejected.\n' >&2
  exit 1
fi

fdtput -t x "${DTB}" /soc/watchdog@7e100000 reg 7e100000 114
set +e
{
  sleep 2
  printf 'reboot extra\r'
  sleep 1
  printf 'reboot\r'
  sleep 4
  printf 'echo reset-complete\r'
  sleep 1
} | timeout 10s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
    -smp 4 -display none -serial stdio -monitor none \
    -device "loader,file=${DTB},addr=0x3ff00000" >"${LOG}" 2>&1
STATUS=$?
set -e
OUTPUT="$(<"${LOG}")"
if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Fq 'Usage: reboot' "${LOG}" ||
   ! grep -Fq 'Attempting reboot' "${LOG}" ||
   [[ "$(grep -Fc 'SinxOS Raspberry Pi 4B shell ready' "${LOG}")" -ne 2 ]] ||
   [[ "${OUTPUT}" != *$'\r\nreset-complete\r\n'* ]] ||
   grep -Fq 'reboot: No such device' "${LOG}"; then
  cat "${LOG}"
  printf 'QEMU reboot test failed.\n' >&2
  exit 1
fi

printf 'Raspberry Pi 4B reboot tests passed.\n'
