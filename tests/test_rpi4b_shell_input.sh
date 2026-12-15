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

for tool in timeout "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

LOG="$(mktemp)"
trap 'rm -f -- "${LOG}"' EXIT
LIMIT_COMMAND='echo at-limit'
OVERFLOW_COMMAND='touch /should-not-run'

set +e
{
  sleep 2
  printf 'echo crlf-probe\r\n'
  sleep 0.5
  printf '%s%*s\r\n' "${LIMIT_COMMAND}" "$((127 - ${#LIMIT_COMMAND}))" ''
  sleep 0.5
  printf '%s%*s\r\n' "${OVERFLOW_COMMAND}" "$((128 - ${#OVERFLOW_COMMAND}))" ''
  sleep 0.5
  printf 'cat /should-not-run\r\n'
  sleep 0.5
  printf 'echo after-overflow\r\n'
  sleep 1
} | timeout 8s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot >"${LOG}" 2>&1
STATUS=$?
set -e
OUTPUT="$(<"${LOG}")"

if [[ "${STATUS}" -ne 124 ]] ||
   [[ "${OUTPUT}" != *$'\r\ncrlf-probe\r\nsinxos-rpi4b> echo at-limit'* ]] ||
   [[ "${OUTPUT}" != *$'\r\nat-limit\r\n'* ]] ||
   [[ "${OUTPUT}" != *$'shell: input line too long\r\n'* ]] ||
   [[ "${OUTPUT}" != *$'\r\ncat: /should-not-run: No such file or directory (2)\r\n'* ]] ||
   [[ "${OUTPUT}" != *$'\r\nafter-overflow\r\n'* ]]; then
  cat "${LOG}"
  printf 'Raspberry Pi 4B QEMU shell input test failed.\n' >&2
  exit 1
fi

printf 'Raspberry Pi 4B QEMU shell input test passed.\n'
