#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
POLL_KERNEL="${SINXOS_UART_POLL_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli-uart-test/sinxos-init}"
IRQ_KERNEL="${SINXOS_UART_IRQ_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli-uart-irq-uart-test/sinxos-init}"
OVERRUN_KERNEL="${SINXOS_UART_OVERRUN_KERNEL-${ROOT_DIR}/_build/raspi4b-qemu-cli-uart-irq-uart-overrun-test/sinxos-init}"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"

printf 'QEMU UART polling kernel: %s\nQEMU UART IRQ kernel: %s\nQEMU UART overrun kernel: %s\n' \
  "${POLL_KERNEL}" "${IRQ_KERNEL}" "${OVERRUN_KERNEL}"
for kernel in "${POLL_KERNEL}" "${IRQ_KERNEL}" "${OVERRUN_KERNEL}"; do
  if [[ ! -f "${kernel}" ]]; then
    printf 'UART diagnostic image not found: %s\n' "${kernel}" >&2
    exit 2
  fi
done

LOG_FILE="$(mktemp)"
DTB="$(mktemp)"
trap 'rm -f -- "${LOG_FILE}" "${DTB}"' EXIT

for tool in awk dtc fdtput timeout head tr "${QEMU_BIN}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

run_qemu() {
  local kernel="$1" input="$2" load_dtb="$3"
  local status
  local args=(-machine raspi4b -kernel "${kernel}" -smp 4 -display none
              -serial stdio -monitor none -no-reboot)

  if [[ "${load_dtb}" == yes ]]; then
    args+=(-device "loader,file=${DTB},addr=0x3ff00000")
  fi

  set +e
  {
    if [[ "${input}" == early ]]; then
      printf 'echo early-irq-input\r'
    else
      sleep 1
      if [[ "${input}" == commands ]]; then
        sleep 1
        printf 'echo irq-first\r\necho irq-second\r\n'
        printf 'echo '
        head -c 128 /dev/zero | tr '\0' x
        printf '\r\necho irq-after-long\r\n'
      elif [[ "${input}" == stress ]]; then
        sleep 1
        for ((i = 1; i <= 64; i++)); do
          printf 'echo irq-wakeup-%03d\r' "${i}"
          sleep 0.02
        done
      elif [[ "${input}" != none ]]; then
        head -c "${input}" /dev/zero | tr '\0' x
      fi
    fi
    sleep 5
  } | timeout 5s "${QEMU_BIN}" "${args[@]}" >"${LOG_FILE}" 2>&1
  status=$?
  set -e

  if [[ "${status}" -ne 124 ]]; then
    cat "${LOG_FILE}"
    printf 'Unexpected QEMU status: %s\n' "${status}" >&2
    exit 1
  fi
}

fail_case() {
  cat "${LOG_FILE}"
  printf 'UART test failed: %s\n' "$1" >&2
  exit 1
}

check_idle_samples() {
  local mode="$1"

  if ! awk -v mode="${mode}" '
    { sub(/\r$/, "") }
    /^UARTLOADTEST idle=[0-9]+ total=[0-9]+$/ {
      split($2, idle, "="); split($3, total, "=");
      i = idle[2] + 0; t = total[2] + 0;
      if (t >= 500 && i <= t &&
          ((mode == "poll" && i * 100 <= t * 5) ||
           (mode == "irq" && i * 100 >= t * 80))) valid = 1
    } END { exit !valid }
  ' "${LOG_FILE}"; then
    fail_case "${mode} idle sampling"
  fi
}

run_qemu "${POLL_KERNEL}" commands no
output="$(<"${LOG_FILE}")"
if [[ "${output}" == *'UARTIDLETEST PASS'* ]] ||
   [[ "${output}" != *$'\r\nirq-first\r\n'*$'\r\nirq-second\r\n'*$'\r\nshell: input line too long\r\n'*$'\r\nirq-after-long\r\n'* ]]; then
  fail_case 'polling baseline'
fi
check_idle_samples poll

run_qemu "${IRQ_KERNEL}" commands no
output="$(<"${LOG_FILE}")"
if [[ "${output}" != *$'UARTIDLETEST PASS\r\n'*$'echo irq-first\r\nirq-first\r\n'*$'echo irq-second\r\nirq-second\r\n'*$'\r\nshell: input line too long\r\n'*$'\r\nirq-after-long\r\n'* ]]; then
  fail_case 'interrupt receive without DTB'
fi
check_idle_samples irq

run_qemu "${IRQ_KERNEL}" early no
output="$(<"${LOG_FILE}")"
if [[ "${output}" != *$'echo early-irq-input\r\nearly-irq-input\r\n'* ]]; then
  fail_case 'input before interrupt registration'
fi

run_qemu "${IRQ_KERNEL}" stress no
output="$(<"${LOG_FILE}")"
for ((i = 1; i <= 64; i++)); do
  marker="$(printf 'irq-wakeup-%03d' "${i}")"
  if [[ "${output}" != *$'\r\n'"${marker}"$'\r\n'* ]]; then
    fail_case "repeated receive wakeup ${i}"
  fi
done

dtc -I dts -O dtb -o "${DTB}" "${ROOT_DIR}/tests/dtinfo/fixture.dts"
UART=/soc/serial@7e201000
fdtput -t x "${DTB}" "${UART}" interrupts 0 79 4
run_qemu "${IRQ_KERNEL}" commands yes
output="$(<"${LOG_FILE}")"
if [[ "${output}" != *'console: PL011 DTB address 0xfe201000'* ]] ||
   [[ "${output}" != *$'UARTIDLETEST PASS\r\n'*$'echo irq-first\r\nirq-first\r\n'*$'echo irq-second\r\nirq-second\r\n'*$'\r\nshell: input line too long\r\n'*$'\r\nirq-after-long\r\n'* ]]; then
  fail_case 'interrupt receive with DTB'
fi
check_idle_samples irq

fdtput -t x "${DTB}" "${UART}" interrupts 0 78 4
run_qemu "${IRQ_KERNEL}" none yes
output="$(<"${LOG_FILE}")"
if [[ "${output}" != *'console: invalid PL011 interrupt in DTB'* ]] ||
   [[ "${output}" == *'SinxOS Raspberry Pi 4B shell ready'* ]]; then
  fail_case 'wrong DTB interrupt'
fi

fdtput -t x "${DTB}" "${UART}" interrupts 0 79 1
run_qemu "${IRQ_KERNEL}" none yes
output="$(<"${LOG_FILE}")"
if [[ "${output}" != *'console: invalid PL011 interrupt in DTB'* ]] ||
   [[ "${output}" == *'SinxOS Raspberry Pi 4B shell ready'* ]]; then
  fail_case 'wrong DTB trigger mode'
fi

fdtput -d "${DTB}" "${UART}" interrupts
run_qemu "${IRQ_KERNEL}" none yes
output="$(<"${LOG_FILE}")"
if [[ "${output}" != *'console: invalid PL011 interrupt in DTB'* ]] ||
   [[ "${output}" == *'SinxOS Raspberry Pi 4B shell ready'* ]]; then
  fail_case 'missing DTB interrupt'
fi

for count in 255 256 1024; do
  run_qemu "${OVERRUN_KERNEL}" "${count}" no
  output="$(<"${LOG_FILE}")"
  if [[ "${count}" -eq 255 ]]; then
    expected='UARTOVERRUNTEST BYTE x'
  else
    expected='UARTOVERRUNTEST OVERFLOW'
  fi
  if [[ "${output}" != *$'UARTOVERRUNTEST READY\r\n'*"${expected}"$'\r\n'* ]] ||
     [[ "${output}" == *'console: UART overflow test'* ]]; then
    fail_case "receive buffer boundary (${count} bytes)"
  fi
done

printf 'Raspberry Pi 4B QEMU UART IRQ tests passed.\n'
