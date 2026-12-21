#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
board_binary="$(mktemp)"
bus_binary="$(mktemp)"
clock_binary="$(mktemp)"
device_binary="$(mktemp)"
session_binary="$(mktemp)"
shell_binary="$(mktemp)"
fixture="$(mktemp)"
trap 'rm -f -- "${binary}" "${board_binary}" "${bus_binary}" "${clock_binary}" "${device_binary}" "${session_binary}" "${shell_binary}" "${fixture}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pwm/test_pwm.c" \
  "${root}/drivers/pwm/bcm2711_pwm.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pwm/test_clock.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pwm_clock.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${clock_binary}"
"${clock_binary}"

gcc -std=c11 -DCONFIG_RASPI4B_PWM_BOARD -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/gpio/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}/drivers/pinctrl" \
  -I"${root}/drivers/pwm" \
  "${root}/tests/pwm/test_device.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pwm_device.c" \
  -o "${device_binary}"
"${device_binary}"

gcc -std=c11 -DCONFIG_RASPI4B_PWM_BOARD -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/spi/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/gpio/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" -I"${root}/drivers/pinctrl" \
  -I"${root}/drivers/pwm" \
  "${root}/tests/pwm/test_session.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pwm_session.c" \
  -o "${session_binary}"
"${session_binary}"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/firmware/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" -I"${root}/drivers/pinctrl" \
  -I"${root}/drivers/pwm" \
  "${root}/tests/pwm/test_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pwm_shell.c" \
  -o "${shell_binary}"
"${shell_binary}"

if [[ ${SINXOS_DTINFO_LIBFDT_DIR+x} ]]; then
  libfdt="${SINXOS_DTINFO_LIBFDT_DIR}"
elif [[ -f "${root}/libs/libc/fdt/dtc/libfdt/fdt.c" ]]; then
  libfdt="${root}/libs/libc/fdt/dtc/libfdt"
else
  libfdt="${root}/_build/raspi4b-cli/_deps/dtc-src/libfdt"
fi
for file in "${libfdt}/libfdt.h" "${libfdt}/fdt.c"; do
  if [[ ! -f "${file}" ]]; then
    printf 'Missing libfdt source: %s\n' "${file}" >&2; exit 2
  fi
done
dtc -Wno-gpios_property -Wno-unit_address_vs_reg -I dts -O dtb \
  -o "${fixture}" "${root}/tests/pwm/fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/pwm/test_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pwm_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${board_binary}"
"${board_binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/pwm" -I"${root}/tests/spi/include" \
  -I"${root}/tests/gpio/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  "${root}/tests/pwm/test_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pwm_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pwm_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/drivers/pwm/bcm2711_pwm.c" \
  "${root}/drivers/gpio/bcm2711_gpio.c" \
  "${root}/drivers/pinctrl/bcm2711_pinctrl.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${bus_binary}"
"${bus_binary}" "${fixture}"
