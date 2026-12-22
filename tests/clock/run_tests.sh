#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
cprman_binary="$(mktemp)"
gate_binary="$(mktemp)"
aux_gate_binary="$(mktemp)"
firmware_binary="$(mktemp)"
session_binary="$(mktemp)"
cpu_frequency_binary="$(mktemp)"
board_binary="$(mktemp)"
observe_binary="$(mktemp)"
pcm_binary="$(mktemp)"
lease_binary="$(mktemp)"
fixture="$(mktemp)"
trap 'rm -f -- "${cprman_binary}" "${gate_binary}" "${aux_gate_binary}" "${firmware_binary}" "${session_binary}" "${cpu_frequency_binary}" "${board_binary}" "${observe_binary}" "${pcm_binary}" "${lease_binary}" "${fixture}"' EXIT

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_cprman.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${cprman_binary}"
"${cprman_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_cprman_gate.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${gate_binary}"
"${gate_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_aux_gate.c" \
  "${root}/drivers/clock/bcm2835_aux_gate.c" -o "${aux_gate_binary}"
"${aux_gate_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_cprman_pcm.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${pcm_binary}"
"${pcm_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_cprman_lease.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${lease_binary}"
"${lease_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_firmware_clock.c" \
  "${root}/drivers/clock/firmware_clock.c" \
  "${root}/drivers/reset/firmware_reset.c" -o "${firmware_binary}"
"${firmware_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/clock" \
  "${root}/tests/clock/test_firmware_clock_session.c" \
  "${root}/drivers/clock/firmware_clock.c" -o "${session_binary}"
"${session_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/clock" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/clock/test_cpu_frequency.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_cpu_frequency.c" \
  "${root}/drivers/clock/firmware_clock.c" -o "${cpu_frequency_binary}"
"${cpu_frequency_binary}"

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
dtc -I dts -O dtb -o "${fixture}" "${root}/tests/firmware/fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/clock/test_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_clock.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" \
  "${root}/drivers/clock/firmware_clock.c" \
  "${root}/drivers/reset/firmware_reset.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${board_binary}"
"${board_binary}" "${fixture}"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/clock/test_bsc_observe.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_clock.c" \
  "${root}/drivers/clock/firmware_clock.c" \
  "${root}/drivers/reset/firmware_reset.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${observe_binary}"
"${observe_binary}" "${fixture}"
