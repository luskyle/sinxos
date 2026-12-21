#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
core_binary="$(mktemp)"
board_binary="$(mktemp)"
shell_binary="$(mktemp)"
fixture="$(mktemp)"
trap 'rm -f -- "${core_binary}" "${board_binary}" "${shell_binary}" "${fixture}"' EXIT

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/nvmem/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" \
  -I"${root}" \
  "${root}/tests/nvmem/test_rpi_otp.c" \
  "${root}/drivers/nvmem/rpi_otp.c" -o "${core_binary}"
"${core_binary}"

if [[ ${SINXOS_DTINFO_LIBFDT_DIR+x} ]]; then
  libfdt="${SINXOS_DTINFO_LIBFDT_DIR}"
elif [[ -f "${root}/libs/libc/fdt/dtc/libfdt/fdt.c" ]]; then
  libfdt="${root}/libs/libc/fdt/dtc/libfdt"
else
  libfdt="${root}/_build/raspi4b-cli/_deps/dtc-src/libfdt"
fi
for file in "${libfdt}/libfdt.h" "${libfdt}/fdt.c"; do
  if [[ ! -f "${file}" ]]; then
    printf 'Missing libfdt source: %s\n' "${file}" >&2
    exit 2
  fi
done
dtc -I dts -O dtb -o "${fixture}" "${root}/tests/nvmem/fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/nvmem/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/nvmem/test_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_otp_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_otp.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/drivers/nvmem/rpi_otp.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${board_binary}"
"${board_binary}" "${fixture}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/firmware/dev_include" -I"${root}/tests/nvmem/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/nvmem/test_otp_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_otp_shell.c" \
  -o "${shell_binary}"
"${shell_binary}"
