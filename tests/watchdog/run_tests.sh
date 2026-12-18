#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
pm_binary="$(mktemp)"
device_binary="$(mktemp)"
trap 'rm -f -- "${binary}" "${pm_binary}" "${device_binary}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/watchdog/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/watchdog/test_bcm_pm_reset.c" \
  "${root}/drivers/watchdog/bcm_pm_reset.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/watchdog/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/watchdog/test_pm_wdt.c" \
  "${root}/drivers/watchdog/bcm2835_pm_wdt.c" -o "${pm_binary}"
"${pm_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/watchdog/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/watchdog/test_pm_wdt_device.c" \
  "${root}/drivers/watchdog/bcm2835_pm_wdt.c" \
  "${root}/drivers/watchdog/bcm2835_pm_wdt_dev.c" -o "${device_binary}"
"${device_binary}"
