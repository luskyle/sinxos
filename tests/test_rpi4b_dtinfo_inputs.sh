#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf -- "${TMP_DIR}"' EXIT
touch "${TMP_DIR}/qemu.elf" "${TMP_DIR}/hardware.elf" "${TMP_DIR}/board.dtb"

check_missing() {
  local qemu="$1" hardware="$2" dtb="$3" expected="$4"
  local status=0
  SINXOS_DTINFO_QEMU_KERNEL="${qemu}" \
  SINXOS_DTINFO_HARDWARE_KERNEL="${hardware}" \
  SINXOS_DTINFO_REAL_DTB="${dtb}" \
    bash "${ROOT_DIR}/tests/test_rpi4b_dtinfo.sh" >"${TMP_DIR}/output" 2>&1 || status=$?
  if [[ "${status}" -ne 2 ]] ||
     ! grep -Fxq "QEMU kernel: ${qemu}" "${TMP_DIR}/output" ||
     ! grep -Fxq "Hardware kernel: ${hardware}" "${TMP_DIR}/output" ||
     ! grep -Fxq "Real-board DTB: ${dtb}" "${TMP_DIR}/output" ||
     ! grep -Fxq "${expected}" "${TMP_DIR}/output"; then
    cat "${TMP_DIR}/output" >&2
    printf 'Missing dtinfo input was not rejected as expected.\n' >&2
    exit 1
  fi
}

check_missing "${TMP_DIR}/missing-qemu" "${TMP_DIR}/hardware.elf" "${TMP_DIR}/board.dtb" \
  "Missing selected kernel: ${TMP_DIR}/missing-qemu"
check_missing "${TMP_DIR}/qemu.elf" "${TMP_DIR}/missing-hardware" "${TMP_DIR}/board.dtb" \
  "Missing selected kernel: ${TMP_DIR}/missing-hardware"
check_missing "${TMP_DIR}/qemu.elf" "${TMP_DIR}/hardware.elf" "${TMP_DIR}/missing-dtb" \
  "Missing selected real-board DTB: ${TMP_DIR}/missing-dtb"

status=0
SINXOS_DTINFO_QEMU_KERNEL="${TMP_DIR}/qemu.elf" \
SINXOS_DTINFO_HARDWARE_KERNEL="${TMP_DIR}/hardware.elf" \
SINXOS_DTINFO_REAL_DTB="${TMP_DIR}/board.dtb" \
SINXOS_DTINFO_LIBFDT_DIR="${TMP_DIR}/missing-libfdt" \
  bash "${ROOT_DIR}/tests/test_rpi4b_dtinfo.sh" >"${TMP_DIR}/output" 2>&1 || status=$?
if [[ "${status}" -ne 2 ]] ||
   ! grep -Fxq "Missing libfdt sources or headers: ${TMP_DIR}/missing-libfdt" "${TMP_DIR}/output"; then
  cat "${TMP_DIR}/output" >&2
  printf 'Missing explicit libfdt source was not rejected.\n' >&2
  exit 1
fi

mkdir -p "${TMP_DIR}/repo/tests" "${TMP_DIR}/build/_deps/dtc-src/libfdt"
cp "${ROOT_DIR}/tests/test_rpi4b_dtinfo.sh" "${TMP_DIR}/repo/tests/"
touch "${TMP_DIR}/build/sinxos-init" \
  "${TMP_DIR}/build/_deps/dtc-src/libfdt/fdt.c" \
  "${TMP_DIR}/build/_deps/dtc-src/libfdt/libfdt.h"
status=0
SINXOS_DTINFO_QEMU_KERNEL="${TMP_DIR}/build/sinxos-init" \
SINXOS_DTINFO_HARDWARE_KERNEL="${TMP_DIR}/hardware.elf" \
QEMU_BIN="${TMP_DIR}/missing-qemu" \
  bash "${TMP_DIR}/repo/tests/test_rpi4b_dtinfo.sh" >"${TMP_DIR}/output" 2>&1 || status=$?
if [[ "${status}" -ne 127 ]] ||
   ! grep -Fxq "libfdt source: ${TMP_DIR}/build/_deps/dtc-src/libfdt" "${TMP_DIR}/output" ||
   ! grep -Fxq "Missing test tool: ${TMP_DIR}/missing-qemu" "${TMP_DIR}/output"; then
  cat "${TMP_DIR}/output" >&2
  printf 'Build-local libfdt source was not selected.\n' >&2
  exit 1
fi
printf 'dtinfo input selection checks passed.\n'
