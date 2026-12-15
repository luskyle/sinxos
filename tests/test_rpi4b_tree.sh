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

set +e
{
  sleep 2
  for command in \
    'mkdir /reg' \
    'mkdir /reg/branch' \
    'touch /reg/branch/leaf' \
    'cd /reg' \
    'tree' \
    'tree .' \
    'tree ./branch' \
    'tree ../reg' \
    'tree ./branch/leaf/.' \
    'echo tree-test-ready'; do
    printf '%s\r' "${command}"
    sleep 0.2
  done
  sleep 1
} | timeout 8s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot >"${LOG}" 2>&1
STATUS=$?
set -e
OUTPUT="$(<"${LOG}")"

if [[ "${STATUS}" -ne 124 ]] ||
   [[ "${OUTPUT}" != *$'sinxos-rpi4b> tree\r\n.\r\n`-- branch\r\n    `-- leaf\r\n\r\n1 directory, 1 file\r\n'* ]] ||
   [[ "${OUTPUT}" != *$'sinxos-rpi4b> tree .\r\n.\r\n`-- branch\r\n    `-- leaf\r\n\r\n1 directory, 1 file\r\n'* ]] ||
   [[ "${OUTPUT}" != *$'sinxos-rpi4b> tree ./branch\r\n./branch\r\n`-- leaf\r\n\r\n0 directories, 1 file\r\n'* ]] ||
   [[ "${OUTPUT}" != *$'sinxos-rpi4b> tree ../reg\r\n../reg\r\n`-- branch\r\n    `-- leaf\r\n\r\n1 directory, 1 file\r\n'* ]] ||
   [[ "${OUTPUT}" != *$'tree: ./branch/leaf/.: Not a directory (20)\r\n'* ]] ||
   [[ "${OUTPUT}" != *$'\r\ntree-test-ready\r\n'* ]]; then
  cat "${LOG}"
  printf 'Raspberry Pi 4B QEMU tree test failed.\n' >&2
  exit 1
fi

printf 'Raspberry Pi 4B QEMU tree test passed.\n'
