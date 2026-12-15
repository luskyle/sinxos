#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf -- "${TMP_DIR}"' EXIT
touch "${TMP_DIR}/poll" "${TMP_DIR}/irq" "${TMP_DIR}/overrun"

for selected in "" "${TMP_DIR}/missing"; do
  for field in poll irq overrun; do
    poll="${TMP_DIR}/poll"
    irq="${TMP_DIR}/irq"
    overrun="${TMP_DIR}/overrun"
    case "${field}" in
      poll) poll="${selected}" ;;
      irq) irq="${selected}" ;;
      overrun) overrun="${selected}" ;;
    esac
    status=0
    SINXOS_UART_POLL_KERNEL="${poll}" SINXOS_UART_IRQ_KERNEL="${irq}" \
    SINXOS_UART_OVERRUN_KERNEL="${overrun}" \
      bash "${ROOT_DIR}/tests/test_rpi4b_uart_irq.sh" >"${TMP_DIR}/output" 2>&1 || status=$?
    if [[ "${status}" -ne 2 ]] ||
       ! grep -Fxq "QEMU UART polling kernel: ${poll}" "${TMP_DIR}/output" ||
       ! grep -Fxq "QEMU UART IRQ kernel: ${irq}" "${TMP_DIR}/output" ||
       ! grep -Fxq "QEMU UART overrun kernel: ${overrun}" "${TMP_DIR}/output" ||
       ! grep -Fxq "UART diagnostic image not found: ${selected}" "${TMP_DIR}/output"; then
      cat "${TMP_DIR}/output" >&2
      printf 'UART kernel input was not rejected.\n' >&2
      exit 1
    fi
  done
done
printf 'UART kernel input checks passed.\n'
