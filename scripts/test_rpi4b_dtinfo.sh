#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
LIBFDT_DIR="${ROOT_DIR}/libs/libc/fdt/dtc/libfdt"
KERNEL="${ROOT_DIR}/_build/raspi4b-cli/sinxos-init"
REAL_DTB="${ROOT_DIR}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"

for tool in dtc fdtput gcc timeout "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

if [[ ! -f "${KERNEL}" || ! -f "${LIBFDT_DIR}/libfdt.h" ]]; then
  printf 'Build the Pi 4B image first: ./scripts/build_rpi4b_cli.sh\n' >&2
  exit 2
fi

FIXTURE="$(mktemp)"
REORDERED="$(mktemp)"
TEST_BINARY="$(mktemp)"
LOG_FILE="$(mktemp)"
EXPECTED="$(mktemp)"
ACTUAL="$(mktemp)"
trap 'rm -f -- "${FIXTURE}" "${REORDERED}" "${TEST_BINARY}" "${LOG_FILE}" "${EXPECTED}" "${ACTUAL}"' EXIT

dtc -I dts -O dtb -o "${FIXTURE}" \
  "${ROOT_DIR}/tests/dtinfo/fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${ROOT_DIR}" -I"${LIBFDT_DIR}" \
  "${ROOT_DIR}/tests/dtinfo/test_dt_access.c" \
  "${ROOT_DIR}/libs/libc/fdt/dt_access.c" \
  "${LIBFDT_DIR}/fdt.c" "${LIBFDT_DIR}/fdt_ro.c" \
  "${LIBFDT_DIR}/fdt_wip.c" "${LIBFDT_DIR}/fdt_sw.c" \
  "${LIBFDT_DIR}/fdt_rw.c" "${LIBFDT_DIR}/fdt_strerror.c" \
  "${LIBFDT_DIR}/fdt_empty_tree.c" "${LIBFDT_DIR}/fdt_addresses.c" \
  "${LIBFDT_DIR}/fdt_overlay.c" "${LIBFDT_DIR}/fdt_check.c" \
  -o "${TEST_BINARY}"
TEST_ARGS=("${FIXTURE}" "${REORDERED}")
if [[ -f "${REAL_DTB}" ]]; then
  TEST_ARGS+=("${REAL_DTB}")
fi
"${TEST_BINARY}" "${TEST_ARGS[@]}"

set +e
{
  sleep 2
  printf 'dtinfo --summary\r'
  sleep 0.4
  printf 'dtinfo /soc/serial@1000\r'
  sleep 0.4
  printf 'dtinfo /missing\r'
  sleep 0.2
  printf 'dtinfo relative\r'
  sleep 0.2
  printf 'echo dtinfo-test-done\r'
  sleep 0.2
  printf 'dtinfo\r'
  sleep 1
} | timeout 10s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${REORDERED},addr=0x3ff00000" >"${LOG_FILE}" 2>&1
STATUS=$?
set -e

if [[ "${STATUS}" -ne 124 ]]; then
  cat "${LOG_FILE}"
  printf 'QEMU exited unexpectedly: %s\n' "${STATUS}" >&2
  exit 1
fi

for expected in \
  'Model: "DT test board"' \
  'Compatible: "sinxos,dt-test", "example,board"' \
  'cpu@0 compatible="example,cpu" status="disabled"' \
  'CPU nodes: 1' \
  'base=0x0000000100000000 size=0x0000000040000000' \
  'base=0x0000000200000000 size=0x0000000010000000' \
  'serial@1000 {' \
  'compatible = "example,uart\0ns16550a";' \
  'reg = <0x1000 0x100>;' \
  'clock-names = "uart\0bus";' \
  'test-flag;' \
  'dtinfo: FDT_ERR_NOTFOUND' \
  'Usage: dtinfo [--summary | ABSOLUTE-PATH]' \
  'dtinfo-test-done'
do
  if ! grep -Fq "${expected}" "${LOG_FILE}"; then
    cat "${LOG_FILE}"
    printf 'Missing dtinfo output: %s\n' "${expected}" >&2
    exit 1
  fi
done

LC_ALL=C dtc -I dtb -O dts "${REORDERED}" >"${EXPECTED}" 2>/dev/null
tr -d '\r' <"${LOG_FILE}" |
  sed -n '/^\/dts-v1\/;$/,/^sinxos-rpi4b> /p' | sed '$d' >"${ACTUAL}"
if ! cmp -s "${EXPECTED}" "${ACTUAL}"; then
  diff -u "${EXPECTED}" "${ACTUAL}" | head -n 80 || true
  printf 'Fixture DTS output differs from dtc.\n' >&2
  exit 1
fi

sed -n '/^\t\tserial@1000 {$/,/^\t\t};$/p' "${EXPECTED}" >"${ACTUAL}"
tr -d '\r' <"${LOG_FILE}" |
  sed -n '/^sinxos-rpi4b> dtinfo \/soc\/serial@1000$/,/^sinxos-rpi4b> /p' |
  sed '1d;$d' >"${EXPECTED}"
if [[ ! -s "${ACTUAL}" ]] || ! cmp -s "${ACTUAL}" "${EXPECTED}"; then
  diff -u "${ACTUAL}" "${EXPECTED}" | head -n 80 || true
  printf 'Subtree output differs from dtc.\n' >&2
  exit 1
fi

if [[ -f "${REAL_DTB}" ]]; then
  LC_ALL=C dtc -I dtb -O dts "${REAL_DTB}" >"${EXPECTED}" 2>/dev/null
  set +e
  {
    sleep 2
    printf 'dtinfo\r'
    sleep 8
  } | timeout 15s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
    -smp 4 -display none -serial stdio -monitor none -no-reboot \
    -device "loader,file=${REAL_DTB},addr=0x3ff00000" >"${LOG_FILE}" 2>&1
  STATUS=$?
  set -e

  tr -d '\r' <"${LOG_FILE}" |
    sed -n '/^\/dts-v1\/;$/,/^sinxos-rpi4b> /p' | sed '$d' >"${ACTUAL}"
  if [[ "${STATUS}" -ne 124 ]] || ! cmp -s "${EXPECTED}" "${ACTUAL}"; then
    diff -u "${EXPECTED}" "${ACTUAL}" | head -n 80 || true
    printf 'Pi 4B DTS output differs from dtc (QEMU status: %s).\n' \
      "${STATUS}" >&2
    exit 1
  fi

  printf 'Pi 4B DTS matches dtc byte for byte.\n'
else
  printf 'Pi 4B DTB not present; skipped real-board DTB comparison.\n'
fi

fdtput -t x "${FIXTURE}" / '#address-cells' 1
fdtput -t x "${FIXTURE}" / '#size-cells' 1
fdtput -t x "${FIXTURE}" /soc ranges 1000 fe201000 1000 3000 fd000000 100 7e201000 fe201000 200
fdtput -t x "${FIXTURE}" /memory@100000000 reg 80000000 20000000
fdtput -c "${FIXTURE}" /memory@0
fdtput -t s "${FIXTURE}" /memory@0 device_type memory
fdtput -t x "${FIXTURE}" /memory@0 reg 1000 2000 3000
fdtput -t bx "${FIXTURE}" / model 41 42

set +e
{
  sleep 2
  printf 'dtinfo --summary\r'
  sleep 0.4
  printf 'echo dtinfo-invalid-test-done\r'
  sleep 0.2
} | timeout 8s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${FIXTURE},addr=0x3ff00000" >"${LOG_FILE}" 2>&1
STATUS=$?
set -e

if [[ "${STATUS}" -ne 124 ]]; then
  cat "${LOG_FILE}"
  printf 'QEMU exited unexpectedly: %s\n' "${STATUS}" >&2
  exit 1
fi

for expected in \
  'Model: (invalid string property)' \
  'base=0x80000000 size=0x20000000' \
  'reg: invalid length' \
  'dtinfo-invalid-test-done'
do
  if ! grep -Fq "${expected}" "${LOG_FILE}"; then
    cat "${LOG_FILE}"
    printf 'Missing dtinfo invalid-property output: %s\n' "${expected}" >&2
    exit 1
  fi
done

read -r b1 b2 b3 b4 < <(od -An -tu1 -j 8 -N 4 "${FIXTURE}")
STRUCT_OFFSET=$((b1 * 16777216 + b2 * 65536 + b3 * 256 + b4))
printf '\000\000\000\011' |
  dd of="${FIXTURE}" bs=1 seek="${STRUCT_OFFSET}" conv=notrunc status=none

set +e
{
  sleep 2
  printf 'dtinfo\r'
  sleep 0.4
  printf 'echo dtinfo-corrupt-test-done\r'
  sleep 0.2
} | timeout 8s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${FIXTURE},addr=0x3ff00000" >"${LOG_FILE}" 2>&1
STATUS=$?
set -e

if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Fq 'console: invalid DTB' "${LOG_FILE}" ||
   grep -Fq 'sinxos-rpi4b>' "${LOG_FILE}"; then
  cat "${LOG_FILE}"
  printf 'Corrupt boot DTB was not rejected cleanly (QEMU status: %s).\n' \
    "${STATUS}" >&2
  exit 1
fi

printf 'Raspberry Pi 4B dtinfo fixture test passed.\n'
