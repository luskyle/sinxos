#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${SINXOS_SMP_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli-smp-test/sinxos-init}"
DTB="${SINXOS_SMP_DTB-${ROOT_DIR}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb}"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"

printf 'QEMU SMP kernel: %s\n' "${KERNEL}"
printf 'QEMU Pi 4B DTB: %s\n' "${DTB}"
for file in "${KERNEL}" "${DTB}"; do
  if [[ ! -f "${file}" ]]; then
    printf 'Required SMP test input not found: %s\n' "${file}" >&2
    exit 2
  fi
done
for tool in fdtget "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing SMP test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

for pair in cpu@1:e0 cpu@2:e8 cpu@3:f0; do
  node="${pair%%:*}"
  expected="${pair##*:}"
  if [[ "$(fdtget -t s "${DTB}" "/cpus/${node}" enable-method)" != spin-table ]] ||
     [[ "$(fdtget -t x "${DTB}" "/cpus/${node}" cpu-release-addr)" != "0 ${expected}" ]]; then
    printf 'Unexpected %s spin-table definition in %s\n' "${node}" "${DTB}" >&2
    exit 1
  fi
done

LOG="$(mktemp)"
trap 'rm -f -- "${LOG}"' EXIT
set +e
{
  sleep 2
  printf 'uptime\r'
  sleep 0.5
  printf 'reboot\r'
  sleep 5
  printf 'uptime\r'
  sleep 0.5
  printf 'echo smp-reset-complete\r'
  sleep 1
} | timeout 14s "${QEMU_BIN}" \
  -machine "raspi4b,dtb=${DTB}" \
  -kernel "${KERNEL}" \
  -device "loader,file=${DTB},addr=0x3ff00000" \
  -smp 4 -display none -serial stdio -monitor none >"${LOG}" 2>&1
STATUS=$?
set -e

expected='SMPTEST PASS cpus=0x0000000f arrived=4 counter=80000 iterations=20000 ipi_calls=4 ipi_mask=0x0000000f error=0'
if [[ "${STATUS}" -ne 124 ]] ||
   [[ "$(grep -aFc "${expected}" "${LOG}")" -lt 2 ]] ||
   [[ "$(grep -aFc 'SinxOS Raspberry Pi 4B shell ready' "${LOG}")" -lt 2 ]] ||
   [[ "$(grep -aFc 'Uptime:' "${LOG}")" -lt 2 ]] ||
   ! grep -aFq 'Attempting reboot; unsaved data will be lost.' "${LOG}" ||
   ! grep -aFq 'smp-reset-complete' "${LOG}" ||
   grep -aEq 'SMPTEST FAIL|ASSERT|PANIC|error=-' "${LOG}"; then
  cat "${LOG}" >&2
  printf 'Raspberry Pi 4B SMP QEMU self-test or reboot failed.\n' >&2
  exit 1
fi

printf 'Raspberry Pi 4B SMP QEMU self-test and reboot passed.\n'
