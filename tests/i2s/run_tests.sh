#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
adapter_binary="$(mktemp)"
board_binary="$(mktemp)"
bus_binary="$(mktemp)"
dev_binary="$(mktemp)"
audio_binary="$(mktemp)"
tone_binary="$(mktemp)"
fixture="$(mktemp)"
trap 'rm -f -- "${binary}" "${adapter_binary}" "${board_binary}" "${bus_binary}" "${dev_binary}" "${audio_binary}" "${tone_binary}" "${fixture}"' EXIT
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/i2s/test_i2s.c" \
  "${root}/drivers/i2s/bcm2835_i2s.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/i2s/test_clock_adapter.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_clock.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${adapter_binary}"
"${adapter_binary}"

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
  -o "${fixture}" "${root}/tests/i2s/fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/i2s/test_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_resources.c" \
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
  -I"${root}/tests/spi/include" -I"${root}/tests/gpio/include" \
  -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  "${root}/tests/i2s/test_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_clock.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_device.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/drivers/i2s/bcm2835_i2s.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" \
  "${root}/drivers/gpio/bcm2711_gpio.c" \
  "${root}/drivers/pinctrl/bcm2711_pinctrl.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${bus_binary}"
"${bus_binary}" "${fixture}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/i2s" \
  "${root}/tests/i2s/test_dev.c" \
  "${root}/drivers/i2s/bcm2835_i2s_dev.c" -o "${dev_binary}"
"${dev_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/i2s" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/i2s/test_audio.c" \
  "${root}/drivers/i2s/bcm2835_i2s_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_audio.c" \
  -o "${audio_binary}"
"${audio_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/i2s" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/i2s/test_tone.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_tone.c" \
  -o "${tone_binary}"
"${tone_binary}"
