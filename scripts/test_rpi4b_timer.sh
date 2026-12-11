#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${ROOT_DIR}/_build/raspi4b-qemu-cli-timer-test/sinxos-init"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"

for tool in dtc timeout "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

if [[ ! -f "${KERNEL}" ]]; then
  printf 'Build the test image first: ./scripts/build_rpi4b_cli.sh --qemu --timer-test\n' >&2
  exit 2
fi

DTB="$(mktemp)"
LOG="$(mktemp)"
trap 'rm -f -- "${DTB}" "${LOG}"' EXIT
dtc -I dts -O dtb -o "${DTB}" "${ROOT_DIR}/tests/dtinfo/fixture.dts"

set +e
{
  sleep 2
  printf 'dtinfo --summary\r'
  sleep 1
  printf 'echo timer-test-ready\r'
  sleep 1
} | timeout 6s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${DTB},addr=0x3ff00000" >"${LOG}" 2>&1
STATUS=$?
set -e

if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Eq '^TIMERTEST PASS elapsed_us=[0-9]+ error=0' "${LOG}" ||
   ! grep -Fq 'Timer virtual interrupt: GIC ID 27 flags=0x00000f08' "${LOG}" ||
   ! grep -Fq $'\r\ntimer-test-ready\r\n' "${LOG}" ||
   grep -Fq 'TIMERTEST FAIL' "${LOG}"; then
  cat "${LOG}"
  printf 'QEMU timer and scheduling test failed.\n' >&2
  exit 1
fi

grep -E '^TIMERTEST PASS ' "${LOG}"
printf 'Raspberry Pi 4B QEMU timer and scheduling test passed.\n'
