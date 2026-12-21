#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
uart_binary="$(mktemp)"
clock_binary="$(mktemp)"
bus_binary="$(mktemp)"
board_device_binary="$(mktemp)"
irq_binary="$(mktemp)"
rx_irq_binary="$(mktemp)"
dev_binary="$(mktemp)"
manager_binary="$(mktemp)"
boot_binary="$(mktemp)"
board_binary="$(mktemp)"
fixture="$(mktemp)"
trap 'rm -f -- "${binary}" "${uart_binary}" "${clock_binary}" "${bus_binary}" "${board_device_binary}" "${irq_binary}" "${rx_irq_binary}" "${dev_binary}" "${manager_binary}" "${boot_binary}" "${board_binary}" "${fixture}"' EXIT
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/serial/test_pl011_rx.c" \
  "${root}/drivers/serial/pl011_rx.c" -o "${binary}"
"${binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/serial/test_pl011_uart.c" \
  "${root}/drivers/serial/pl011_uart.c" -o "${uart_binary}"
"${uart_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/serial/test_uart_clock.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_clock.c" \
  -o "${clock_binary}"
"${clock_binary}"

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
dtc -Wno-unit_address_vs_reg -Wno-simple_bus_reg -I dts -O dtb \
  -o "${fixture}" "${root}/tests/serial/uart-fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/serial/test_uart_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${board_binary}"
"${board_binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" -I"${libfdt}" \
  "${root}/tests/serial/test_uart_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/drivers/serial/pl011_uart.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${bus_binary}"
"${bus_binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_RASPI4B_UART_BOARD \
  -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${libfdt}" \
  "${root}/tests/serial/test_uart_board_device.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_clock.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/drivers/serial/pl011_uart.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${board_device_binary}"
"${board_device_binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" -I"${libfdt}" \
  "${root}/tests/serial/test_uart_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${irq_binary}"
"${irq_binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${libfdt}" \
  "${root}/tests/serial/test_uart_rx_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_rx.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_irq.c" \
  "${root}/drivers/serial/pl011_rx.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${rx_irq_binary}"
"${rx_irq_binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  "${root}/tests/serial/test_pl011_uart_dev.c" \
  "${root}/drivers/serial/pl011_uart_dev.c" -o "${dev_binary}"
"${dev_binary}"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_RASPI4B_UART_MANAGER \
  -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}/tests/clock/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/serial/test_uart_manager.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_manager.c" \
  -o "${manager_binary}"
"${manager_binary}"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_RASPI4B_UART_MANAGER \
  -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}/tests/clock/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/serial/test_uart_manager_boot.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_manager_boot.c" \
  -o "${boot_binary}"
"${boot_binary}"
