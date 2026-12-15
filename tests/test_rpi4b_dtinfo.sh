#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${SINXOS_DTINFO_QEMU_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli/sinxos-init}"
HARDWARE_KERNEL="${SINXOS_DTINFO_HARDWARE_KERNEL-${ROOT_DIR}/_build/raspi4b-cli/sinxos-init}"
REAL_DTB="${SINXOS_DTINFO_REAL_DTB-${ROOT_DIR}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb}"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"
SOURCE_LIBFDT="${ROOT_DIR}/libs/libc/fdt/dtc/libfdt"
if [[ ${SINXOS_DTINFO_LIBFDT_DIR+x} ]]; then
  LIBFDT_DIR="${SINXOS_DTINFO_LIBFDT_DIR}"
elif [[ -f "${SOURCE_LIBFDT}/fdt.c" ]]; then
  LIBFDT_DIR="${SOURCE_LIBFDT}"
else
  LIBFDT_DIR="$(dirname "${KERNEL}")/_deps/dtc-src/libfdt"
fi

printf 'QEMU kernel: %s\nHardware kernel: %s\nReal-board DTB: %s\nlibfdt source: %s\n' \
  "${KERNEL}" "${HARDWARE_KERNEL}" "${REAL_DTB}" "${LIBFDT_DIR}"
for file in "${KERNEL}" "${HARDWARE_KERNEL}"; do
  if [[ ! -f "${file}" ]]; then
    printf 'Missing selected kernel: %s\n' "${file}" >&2
    exit 2
  fi
done
if [[ ${SINXOS_DTINFO_REAL_DTB+x} && ! -f "${REAL_DTB}" ]]; then
  printf 'Missing selected real-board DTB: %s\n' "${REAL_DTB}" >&2
  exit 2
fi
if [[ ! -f "${LIBFDT_DIR}/libfdt.h" || ! -f "${LIBFDT_DIR}/fdt.c" ]]; then
  printf 'Missing libfdt sources or headers: %s\n' "${LIBFDT_DIR}" >&2
  exit 2
fi

for tool in dtc fdtput gcc timeout aarch64-none-elf-nm "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

FIXTURE="$(mktemp)"
REORDERED="$(mktemp)"
TEST_BINARY="$(mktemp)"
HEAP_TEST_BINARY="$(mktemp)"
HEAP_FIXTURE="$(mktemp)"
LOG_FILE="$(mktemp)"
EXPECTED="$(mktemp)"
ACTUAL="$(mktemp)"
trap 'rm -f -- "${FIXTURE}" "${REORDERED}" "${TEST_BINARY}" "${HEAP_TEST_BINARY}" "${HEAP_FIXTURE}" "${LOG_FILE}" "${EXPECTED}" "${ACTUAL}"' EXIT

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

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${ROOT_DIR}" -I"${LIBFDT_DIR}" \
  "${ROOT_DIR}/tests/dtinfo/test_raspi4b_memory.c" \
  "${ROOT_DIR}/kernel/arch/arm64/qemu/qemu_raspi4b_memory.c" \
  "${ROOT_DIR}/libs/libc/fdt/dt_access.c" \
  "${LIBFDT_DIR}/fdt.c" "${LIBFDT_DIR}/fdt_ro.c" \
  "${LIBFDT_DIR}/fdt_wip.c" "${LIBFDT_DIR}/fdt_sw.c" \
  "${LIBFDT_DIR}/fdt_rw.c" "${LIBFDT_DIR}/fdt_strerror.c" \
  "${LIBFDT_DIR}/fdt_empty_tree.c" "${LIBFDT_DIR}/fdt_addresses.c" \
  "${LIBFDT_DIR}/fdt_overlay.c" "${LIBFDT_DIR}/fdt_check.c" \
  -o "${HEAP_TEST_BINARY}"
"${HEAP_TEST_BINARY}"

cp "${FIXTURE}" "${HEAP_FIXTURE}"
fdtput -c "${HEAP_FIXTURE}" /memory@0
fdtput -t s "${HEAP_FIXTURE}" /memory@0 device_type memory
fdtput -t x "${HEAP_FIXTURE}" /memory@0 reg 0 0 0 2000000
fdtput -c "${HEAP_FIXTURE}" /reserved-memory
fdtput -t x "${HEAP_FIXTURE}" /reserved-memory '#address-cells' 2
fdtput -t x "${HEAP_FIXTURE}" /reserved-memory '#size-cells' 2
fdtput -t x "${HEAP_FIXTURE}" /reserved-memory ranges
fdtput -c "${HEAP_FIXTURE}" /reserved-memory/buffer@1000000
fdtput -t x "${HEAP_FIXTURE}" /reserved-memory/buffer@1000000 \
  reg 0 1000000 0 1000
HEAP_SYMBOL="$(aarch64-none-elf-nm -n "${KERNEL}" |
  awk '$3 == "g_idle_topstack" { print $1 }')"
if [[ -z "${HEAP_SYMBOL}" ]]; then
  printf 'Cannot find the Pi 4B heap start symbol.\n' >&2
  exit 1
fi
HEAP_EXPECTED=$((0x1000000 - 16#${HEAP_SYMBOL}))
set +e
{
  sleep 2
  printf 'meminfo\r'
  sleep 1
} | timeout 6s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${HEAP_FIXTURE},addr=0x3ff00000" >"${LOG_FILE}" 2>&1
STATUS=$?
set -e
if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Fq "Heap total: ${HEAP_EXPECTED} bytes" "${LOG_FILE}" ||
   grep -Fq 'heap: QEMU compatibility fallback' "${LOG_FILE}"; then
  cat "${LOG_FILE}"
  printf 'QEMU heap was not limited to the DTB reservation.\n' >&2
  exit 1
fi

fdtput -t x "${HEAP_FIXTURE}" /reserved-memory/buffer@1000000 no-map
set +e
timeout 5s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${HEAP_FIXTURE},addr=0x3ff00000" \
  </dev/null >"${LOG_FILE}" 2>&1
STATUS=$?
set -e
if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Fq 'MMU: invalid DTB or unsupported no-map mapping' "${LOG_FILE}" ||
   grep -Fq 'sinxos-rpi4b>' "${LOG_FILE}"; then
  cat "${LOG_FILE}"
  printf 'QEMU did not reject no-map RAM before MMU setup.\n' >&2
  exit 1
fi

fdtput -t x "${HEAP_FIXTURE}" /reserved-memory/buffer@1000000 \
  reg 0 fe000000 0 1000
set +e
timeout 5s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${HEAP_FIXTURE},addr=0x3ff00000" \
  </dev/null >"${LOG_FILE}" 2>&1
STATUS=$?
set -e
if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Fq 'MMU: invalid DTB or unsupported no-map mapping' "${LOG_FILE}" ||
   grep -Fq 'sinxos-rpi4b>' "${LOG_FILE}"; then
  cat "${LOG_FILE}"
  printf 'QEMU did not reject no-map device memory before MMU setup.\n' >&2
  exit 1
fi
fdtput -d "${HEAP_FIXTURE}" /reserved-memory/buffer@1000000 no-map

fdtput -t x "${HEAP_FIXTURE}" /reserved-memory/buffer@1000000 \
  reg 0 0 0 400000
set +e
timeout 5s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${HEAP_FIXTURE},addr=0x3ff00000" \
  </dev/null >"${LOG_FILE}" 2>&1
STATUS=$?
set -e
if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Fq 'heap: unsafe or invalid DTB memory layout' "${LOG_FILE}" ||
   grep -Fq 'sinxos-rpi4b>' "${LOG_FILE}"; then
  cat "${LOG_FILE}"
  printf 'QEMU did not reject a reservation covering the heap start.\n' >&2
  exit 1
fi

printf -v HEAP_SMALL_END '%x' "$((16#${HEAP_SYMBOL} + 0x8000))"
fdtput -t x "${HEAP_FIXTURE}" /reserved-memory/buffer@1000000 \
  reg 0 "${HEAP_SMALL_END}" 0 1000
set +e
timeout 5s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${HEAP_FIXTURE},addr=0x3ff00000" \
  </dev/null >"${LOG_FILE}" 2>&1
STATUS=$?
set -e
if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Fq 'heap: unsafe or invalid DTB memory layout' "${LOG_FILE}" ||
   grep -Fq 'sinxos-rpi4b>' "${LOG_FILE}"; then
  cat "${LOG_FILE}"
  printf 'QEMU did not reject a heap smaller than 64 KiB.\n' >&2
  exit 1
fi

set +e
timeout 5s "${QEMU_BIN}" -machine raspi4b -kernel "${HARDWARE_KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${FIXTURE},addr=0x3ff00000" \
  </dev/null >"${LOG_FILE}" 2>&1
STATUS=$?
set -e
if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Fq 'MMU: invalid DTB or unsupported no-map mapping' "${LOG_FILE}" ||
   grep -Fq 'sinxos-rpi4b>' "${LOG_FILE}"; then
  cat "${LOG_FILE}"
  printf 'Hardware image did not reject a missing bootloader DTB.\n' >&2
  exit 1
fi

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
  'Timer virtual interrupt: GIC ID 27 flags=0x00000f08' \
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
fdtput -t x "${FIXTURE}" /memory@0 reg 0 30000000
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
  'dtinfo-invalid-test-done'
do
  if ! grep -Fq "${expected}" "${LOG_FILE}"; then
    cat "${LOG_FILE}"
    printf 'Missing dtinfo invalid-property output: %s\n' "${expected}" >&2
    exit 1
  fi
done

fdtput -t x "${FIXTURE}" /memory@0 reg 1000 2000 3000
set +e
timeout 5s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${FIXTURE},addr=0x3ff00000" \
  </dev/null >"${LOG_FILE}" 2>&1
STATUS=$?
set -e
if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Fq 'heap: unsafe or invalid DTB memory layout' "${LOG_FILE}" ||
   grep -Fq 'sinxos-rpi4b>' "${LOG_FILE}"; then
  cat "${LOG_FILE}"
  printf 'Malformed DTB memory range was not rejected.\n' >&2
  exit 1
fi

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
   ! grep -Fq 'MMU: invalid DTB or unsupported no-map mapping' "${LOG_FILE}" ||
   grep -Fq 'sinxos-rpi4b>' "${LOG_FILE}"; then
  cat "${LOG_FILE}"
  printf 'Corrupt boot DTB was not rejected cleanly (QEMU status: %s).\n' \
    "${STATUS}" >&2
  exit 1
fi

fdtput -t x "${REORDERED}" /interrupt-controller '#interrupt-cells' 2
set +e
{
  sleep 2
  printf 'dtinfo --summary\r'
  sleep 0.4
  printf 'echo irq-error-test-done\r'
  sleep 0.4
} | timeout 6s "${QEMU_BIN}" -machine raspi4b -kernel "${KERNEL}" \
  -smp 4 -display none -serial stdio -monitor none -no-reboot \
  -device "loader,file=${REORDERED},addr=0x3ff00000" >"${LOG_FILE}" 2>&1
STATUS=$?
set -e

if [[ "${STATUS}" -ne 124 ]] ||
   ! grep -Fq 'dtinfo: FDT_ERR_BADNCELLS' "${LOG_FILE}" ||
   ! grep -Fq 'irq-error-test-done' "${LOG_FILE}"; then
  cat "${LOG_FILE}"
  printf 'Invalid timer interrupt cells were not reported.\n' >&2
  exit 1
fi

printf 'Raspberry Pi 4B dtinfo fixture test passed.\n'
