#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf -- "${TMP_DIR}"' EXIT
touch "${TMP_DIR}/read" "${TMP_DIR}/readonly"

for selected in "" "${TMP_DIR}/missing"; do
  for field in read readonly; do
    read_kernel="${TMP_DIR}/read"
    auto_kernel="${TMP_DIR}/readonly"
    if [[ "${field}" == read ]]; then
      read_kernel="${selected}"
    else
      auto_kernel="${selected}"
    fi
    status=0
    SINXOS_SD_READ_KERNEL="${read_kernel}" SINXOS_SD_READ_AUTO_KERNEL="${auto_kernel}" \
      bash "${ROOT_DIR}/tests/test_rpi4b_sd_read.sh" >"${TMP_DIR}/output" 2>&1 || status=$?
    if [[ "${status}" -ne 2 ]] ||
       ! grep -Fxq "QEMU SD read kernel: ${read_kernel}" "${TMP_DIR}/output" ||
       ! grep -Fxq "QEMU SD read-only kernel: ${auto_kernel}" "${TMP_DIR}/output" ||
       ! grep -Fxq "SD read image not found: ${selected}" "${TMP_DIR}/output"; then
      cat "${TMP_DIR}/output" >&2
      printf 'SD read input was not rejected.\n' >&2
      exit 1
    fi
  done

  for entry in \
    'SINXOS_SD_WRITE_KERNEL test_rpi4b_sd_write.sh SD write image not found:' \
    'SINXOS_SD_FAT_KERNEL test_rpi4b_sd_fat.sh SD FAT image not found:'; do
    read -r variable script message <<<"${entry}"
    status=0
    env "${variable}=${selected}" bash "${ROOT_DIR}/tests/${script}" \
      >"${TMP_DIR}/output" 2>&1 || status=$?
    if [[ "${status}" -ne 2 ]] ||
       ! grep -Fxq "${message} ${selected}" "${TMP_DIR}/output"; then
      cat "${TMP_DIR}/output" >&2
      printf 'Storage input was not rejected by %s.\n' "${script}" >&2
      exit 1
    fi
  done
done
printf 'SD kernel input checks passed.\n'
