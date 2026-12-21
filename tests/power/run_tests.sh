#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
session_binary="$(mktemp)"
trap 'rm -f -- "${binary}" "${session_binary}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/power/test_firmware_power.c" \
  "${root}/drivers/power/raspi_firmware_power.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/power/test_session.c" \
  "${root}/drivers/power/raspi_firmware_power.c" \
  "${root}/drivers/power/raspi_firmware_power_session.c" \
  -o "${session_binary}"
"${session_binary}"
