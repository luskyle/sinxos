#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
master_binary="$(mktemp)"
board_binary="$(mktemp)"
bus_binary="$(mktemp)"
dev_binary="$(mktemp)"
bsp_binary="$(mktemp)"
vpu_clock_binary="$(mktemp)"
bsp_board_binary="$(mktemp)"
bsp_boot_binary="$(mktemp)"
fixture="$(mktemp)"
trap 'rm -f -- "${binary}" "${master_binary}" "${board_binary}" "${bus_binary}" "${dev_binary}" "${bsp_binary}" "${vpu_clock_binary}" "${bsp_board_binary}" "${bsp_boot_binary}" "${fixture}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/i2c/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/i2c/test_bcm2711_bsc.c" \
  "${root}/drivers/i2c/bcm2711_bsc.c" -o "${binary}"
"${binary}"
for reset in 0 1; do
  options=()
  if [[ "${reset}" == 1 ]]; then
    options+=(-DCONFIG_I2C_RESET)
  fi
  gcc -std=c11 -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    "${options[@]}" -I"${root}/tests/i2c/include" \
    -I"${root}/tests/genet/include" -I"${root}" \
    "${root}/tests/i2c/test_bcm2711_bsc_master.c" \
    "${root}/drivers/i2c/bcm2711_bsc_master.c" \
    "${root}/drivers/i2c/bcm2711_bsc.c" -o "${master_binary}"
  "${master_binary}"
done

for reset in 0 1; do
  options=()
  if [[ "${reset}" == 1 ]]; then
    options+=(-DCONFIG_I2C_RESET)
  fi
  gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_I2C_DRIVER \
    -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer -pthread \
    "${options[@]}" -I"${root}/tests/i2c/dev_include" \
    -I"${root}/tests/i2c/include" -I"${root}/tests/genet/include" \
    -I"${root}" \
    "${root}/tests/i2c/test_i2c_dev.c" \
    "${root}/drivers/i2c/i2c_dev.c" -o "${dev_binary}"
  "${dev_binary}"
done

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_I2C_DRIVER \
  -DCONFIG_RASPI4B_I2C_BOARD \
  -Wall -Wextra -Werror -g -fsanitize=address,undefined \
  -fno-omit-frame-pointer -pthread \
  -I"${root}/tests/i2c/dev_include" -I"${root}/tests/i2c/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/i2c/test_bsp_device.c" \
  "${root}/drivers/i2c/i2c_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2c_device.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2c_node.c" \
  -o "${bsp_binary}"
"${bsp_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/i2c/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/i2c/test_i2c_boot.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2c_boot.c" \
  -o "${bsp_boot_binary}"
"${bsp_boot_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/i2c/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/i2c/test_vpu_clock.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_vpu_range.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2c_vpu_clock.c" \
  -o "${vpu_clock_binary}"
"${vpu_clock_binary}"

gcc -std=c11 -DCONFIG_RASPI4B_I2C_BOARD -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/spi/include" -I"${root}/tests/i2c/include" \
  -I"${root}/tests/gpio/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/i2c/test_bsp_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_vpu_range.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2c_vpu_clock.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2c_board.c" \
  -o "${bsp_board_binary}"
"${bsp_board_binary}"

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
# /aliases/gpio is a valid path string, not a GPIO consumer specifier.
dtc -Wno-gpios_property -Wno-unit_address_vs_reg -I dts -O dtb \
  -o "${fixture}" "${root}/tests/i2c/fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/i2c/test_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2c_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${board_binary}"
"${board_binary}" "${fixture}" "$@"

for reset in 0 1; do
  options=()
  if [[ "${reset}" == 1 ]]; then
    options+=(-DCONFIG_I2C_RESET)
  fi
  gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    "${options[@]}" -I"${root}/tests/i2c/include" \
    -I"${root}/tests/gpio/include" -I"${root}/tests/clock/include" \
    -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
    "${root}/tests/i2c/test_bus.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_i2c_bus.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_i2c_resources.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
    "${root}/drivers/i2c/bcm2711_bsc_master.c" \
    "${root}/drivers/i2c/bcm2711_bsc.c" \
    "${root}/drivers/gpio/bcm2711_gpio.c" \
    "${root}/drivers/pinctrl/bcm2711_pinctrl.c" \
    "${root}/libs/libc/fdt/dt_access.c" \
    "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
    "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
    "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
    "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
    "${libfdt}/fdt_check.c" -o "${bus_binary}"
  "${bus_binary}" "${fixture}"
done
