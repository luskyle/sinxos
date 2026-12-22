#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
monitor_binary="$(mktemp)"
worker_binary="$(mktemp)"
guard_binary="$(mktemp)"
thermal_frequency_binary="$(mktemp)"
thermal_policy_binary="$(mktemp)"
service_binary="$(mktemp)"
shell_binary="$(mktemp)"
device_binary="$(mktemp)"
board_binary="$(mktemp)"
fixture="$(mktemp)"
trap 'rm -f -- "${binary}" "${monitor_binary}" "${worker_binary}" "${guard_binary}" "${thermal_frequency_binary}" "${thermal_policy_binary}" "${service_binary}" "${shell_binary}" "${device_binary}" "${board_binary}" "${fixture}"' EXIT

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  "${root}/tests/thermal/test_thermal.c" \
  "${root}/drivers/thermal/bcm2711_thermal.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  "${root}/tests/thermal/test_monitor.c" \
  "${root}/drivers/thermal/bcm2711_thermal_monitor.c" \
  "${root}/drivers/thermal/bcm2711_thermal.c" -o "${monitor_binary}"
"${monitor_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/thermal/worker_include" \
  -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" \
  -I"${root}/drivers/thermal" \
  "${root}/tests/thermal/test_worker.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_thermal_worker.c" \
  "${root}/drivers/thermal/bcm2711_thermal_monitor.c" \
  "${root}/drivers/thermal/bcm2711_thermal.c" -o "${worker_binary}"
"${worker_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/thermal/worker_include" \
  -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" \
  -I"${root}/drivers/thermal" \
  "${root}/tests/thermal/test_guard.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_thermal_guard.c" -o "${guard_binary}"
"${guard_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/thermal/worker_include" \
  -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" \
  -I"${root}/drivers/thermal" \
  "${root}/tests/thermal/test_thermal_frequency.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_thermal_frequency.c" \
  -o "${thermal_frequency_binary}"
"${thermal_frequency_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/thermal/worker_include" \
  -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" \
  -I"${root}/drivers/thermal" \
  "${root}/tests/thermal/test_thermal_frequency_policy.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_thermal_frequency.c" \
  -o "${thermal_policy_binary}"
"${thermal_policy_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/thermal/worker_include" \
  -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/thermal/test_service.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_thermal_service.c" \
  -o "${service_binary}"
"${service_binary}"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/firmware/dev_include" \
  -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" \
  -I"${root}/drivers/thermal" \
  "${root}/tests/thermal/test_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_thermal_shell.c" \
  -o "${shell_binary}"
"${shell_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  "${root}/tests/thermal/test_device.c" \
  "${root}/drivers/thermal/bcm2711_thermal_dev.c" -o "${device_binary}"
"${device_binary}"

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
dtc -I dts -O dtb -o "${fixture}" "${root}/tests/dtinfo/fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/thermal/test_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_thermal.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${board_binary}"
"${board_binary}" "${fixture}"
