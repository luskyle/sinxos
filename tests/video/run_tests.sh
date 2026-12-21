#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
surface_binary="$(mktemp)"
bus_binary="$(mktemp)"
platform_binary="$(mktemp)"
dev_binary="$(mktemp)"
board_dev_binary="$(mktemp)"
edid_binary="$(mktemp)"
edid_shell_binary="$(mktemp)"
fixture="$(mktemp)"
trap 'rm -f -- "${binary}" "${surface_binary}" "${bus_binary}" \
  "${platform_binary}" "${dev_binary}" "${board_dev_binary}" \
  "${edid_binary}" "${edid_shell_binary}" \
  "${fixture}"' EXIT
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -DCONFIG_ARCH_DCACHE \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/video/test_framebuffer.c" \
  "${root}/drivers/mailbox/bcm2835_mailbox.c" \
  "${root}/drivers/video/bcm2835_framebuffer.c" -o "${binary}"
for mode in 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do
  "${binary}" "${mode}"
done
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/video" -I"${root}/drivers/mailbox" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_edid.c" \
  "${root}/drivers/video/raspberrypi_edid.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_edid.c" \
  -o "${edid_binary}"
"${edid_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/firmware/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/video" -I"${root}/drivers/mailbox" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_edid_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_edid_shell.c" \
  -o "${edid_shell_binary}"
"${edid_shell_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/video/test_surface.c" \
  "${root}/drivers/video/bcm2835_framebuffer_surface.c" -o "${surface_binary}"
"${surface_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -DCONFIG_ARCH_DCACHE \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/mailbox" -I"${root}/drivers/video" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_bus.c" \
  "${root}/drivers/video/bcm2835_framebuffer.c" \
  "${root}/drivers/video/bcm2835_framebuffer_surface.c" \
  "${root}/drivers/mailbox/bcm2835_mailbox.c" -o "${bus_binary}"
"${bus_binary}"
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
dtc -Wno-unit_address_vs_reg -Wno-simple_bus_reg -I dts -O dtb \
  -o "${fixture}" "${root}/tests/video/fixture.dts"
gcc -std=c11 -D_GNU_SOURCE -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer -DCONFIG_ARCH_DCACHE \
  -DCONFIG_RASPI4B_FRAMEBUFFER_EARLY \
  -DCONFIG_RAM_START=0u -DCONFIG_RAM_END=0x30000000u \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  -I"${root}/drivers/mailbox" -I"${root}/drivers/video" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_platform.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_early.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_platform.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_platform_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_session.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_selftest.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_mailbox.c" \
  "${root}/kernel/arch/arm64/qemu/qemu_raspi4b_memory.c" \
  "${root}/drivers/video/bcm2835_framebuffer.c" \
  "${root}/drivers/video/bcm2835_framebuffer_surface.c" \
  "${root}/drivers/mailbox/bcm2835_mailbox.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${platform_binary}"
"${platform_binary}" "${fixture}"
"${platform_binary}" "${fixture}" session
"${platform_binary}" "${fixture}" selftest
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  -I"${root}/drivers/video" \
  "${root}/tests/video/test_dev.c" \
  "${root}/drivers/video/bcm2835_framebuffer_dev.c" \
  "${root}/drivers/video/bcm2835_framebuffer_surface.c" -o "${dev_binary}"
"${dev_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/drivers/video" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/video/test_board_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_framebuffer_dev.c" \
  -o "${board_dev_binary}"
"${board_dev_binary}"
echo "BCM2835 firmware framebuffer tests passed."
