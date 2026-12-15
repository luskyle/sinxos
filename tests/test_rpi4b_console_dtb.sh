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

FIXTURE="$(mktemp)"
TEST_DTB="$(mktemp)"
LOG_FILE="$(mktemp)"
trap 'rm -f -- "${FIXTURE}" "${TEST_DTB}" "${LOG_FILE}"' EXIT

for tool in dtc fdtput timeout "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

dtc -I dts -O dtb -o "${FIXTURE}" "${ROOT_DIR}/tests/dtinfo/fixture.dts"
UART=/soc/serial@7e201000

run_case() {
  local name="$1" expected="$2" shell="$3" load_dtb="$4"
  local status
  local args=(-machine raspi4b -kernel "${KERNEL}" -smp 4 -display none
              -serial stdio -monitor none -no-reboot)

  if [[ "${load_dtb}" == yes ]]; then
    args+=(-device "loader,file=${TEST_DTB},addr=0x3ff00000")
  fi

  set +e
  { sleep 1; printf 'echo console-dtb-test-ok\r'; sleep 3; } |
    timeout 4s "${QEMU_BIN}" "${args[@]}" >"${LOG_FILE}" 2>&1
  status=$?
  set -e

  if [[ "${status}" -ne 124 ]] || ! grep -Fq "${expected}" "${LOG_FILE}"; then
    cat "${LOG_FILE}"
    printf 'Console test failed: %s (QEMU status %s)\n' "${name}" "${status}" >&2
    exit 1
  fi

  if [[ "${shell}" == yes ]]; then
    local output
    output="$(<"${LOG_FILE}")"
    if [[ "${output}" != *$'\r\nconsole-dtb-test-ok\r\n'* ]]; then
      cat "${LOG_FILE}"
      printf 'Console test did not reach an interactive shell: %s\n' "${name}" >&2
      exit 1
    fi
  elif grep -Fq 'SinxOS Raspberry Pi 4B shell ready' "${LOG_FILE}"; then
    cat "${LOG_FILE}"
    printf 'Console test unexpectedly reached the shell: %s\n' "${name}" >&2
    exit 1
  fi

  printf 'Console test passed: %s\n' "${name}"
}

run_case 'missing DTB fallback' \
  'console: no registered DTB; using configured UART' yes no

cp "${FIXTURE}" "${TEST_DTB}"
fdtput -t x "${TEST_DTB}" "${UART}" reg 3000 200
fdtput -t x "${TEST_DTB}" /soc ranges \
  1000 0 fe201000 1000 3000 0 fe201000 1000
run_case 'translated DTB address and serial I/O' \
  'console: PL011 DTB address 0xfe201000' yes yes

cp "${FIXTURE}" "${TEST_DTB}"
fdtput -t x "${TEST_DTB}" /soc ranges \
  1000 0 fe201000 1000 3000 0 fd000000 100 7e201000 0 fefff000 200
run_case 'different mapped DTB address is used' \
  'console: PL011 DTB address 0xfefff000' no yes

cp "${FIXTURE}" "${TEST_DTB}"
fdtput -t s "${TEST_DTB}" "${UART}" status disabled
run_case 'disabled UART' 'console: DTB node disabled' no yes

cp "${FIXTURE}" "${TEST_DTB}"
fdtput -t s "${TEST_DTB}" /soc status disabled
run_case 'disabled parent bus' 'console: DTB node disabled' no yes

cp "${FIXTURE}" "${TEST_DTB}"
fdtput -t bx "${TEST_DTB}" "${UART}" status 6f 6b
run_case 'invalid status' 'console: invalid DTB status' no yes

cp "${FIXTURE}" "${TEST_DTB}"
fdtput -r "${TEST_DTB}" "${UART}"
run_case 'missing UART node' 'console: PL011 node not found' no yes

cp "${FIXTURE}" "${TEST_DTB}"
fdtput -t s "${TEST_DTB}" "${UART}" compatible example,not-pl011
run_case 'incompatible UART' 'console: PL011 compatible mismatch' no yes

cp "${FIXTURE}" "${TEST_DTB}"
fdtput -t x "${TEST_DTB}" "${UART}" reg 4000 200
run_case 'unmapped reg' 'console: cannot translate DTB reg' no yes

cp "${FIXTURE}" "${TEST_DTB}"
fdtput -t x "${TEST_DTB}" "${UART}" reg 7e201000 10
run_case 'short register range' 'console: DTB reg outside mapped device region' no yes

cp "${FIXTURE}" "${TEST_DTB}"
fdtput -t x "${TEST_DTB}" /soc ranges \
  1000 0 fe201000 1000 3000 0 fd000000 100 7e201000 0 40000000 200
run_case 'outside MMIO mapping' 'console: DTB reg outside mapped device region' no yes
