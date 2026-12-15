#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf -- "${TMP_DIR}"' EXIT

for script in test_rpi4b_tree.sh test_rpi4b_shell_input.sh \
              test_rpi4b_console_dtb.sh test_rpi4b_reboot.sh; do
  for selected in "" "${TMP_DIR}/missing-kernel"; do
    status=0
    SINXOS_G0_KERNEL="${selected}" bash "${ROOT_DIR}/tests/${script}" \
      >"${TMP_DIR}/output" 2>&1 || status=$?
    if [[ "${status}" -ne 2 ]] ||
       ! grep -Fxq "QEMU kernel: ${selected}" "${TMP_DIR}/output" ||
       ! grep -Fxq "Selected QEMU kernel not found: ${selected}" "${TMP_DIR}/output"; then
      cat "${TMP_DIR}/output" >&2
      printf 'Invalid kernel selection was not rejected by %s.\n' "${script}" >&2
      exit 1
    fi
  done
done

for entry in \
  'SINXOS_FILE_KERNEL test_rpi4b_file_commands.sh Selected QEMU kernel not found:' \
  'SINXOS_TIMER_KERNEL test_rpi4b_timer.sh Timer image not found:' \
  'SINXOS_GPIO_KERNEL test_rpi4b_gpio.sh GPIO image not found:' \
  'SINXOS_EMMC2_KERNEL test_rpi4b_emmc2.sh eMMC2 image not found:'; do
  read -r variable script message <<<"${entry}"
  for selected in "" "${TMP_DIR}/missing-kernel"; do
    status=0
    env "${variable}=${selected}" bash "${ROOT_DIR}/tests/${script}" \
      >"${TMP_DIR}/output" 2>&1 || status=$?
    if [[ "${status}" -ne 2 ]] ||
       ! grep -Fxq "${message} ${selected}" "${TMP_DIR}/output"; then
      cat "${TMP_DIR}/output" >&2
      printf 'Invalid kernel selection was not rejected by %s.\n' "${script}" >&2
      exit 1
    fi
  done
done
printf 'G0 kernel input checks passed.\n'
