#!/usr/bin/env bash
set -euo pipefail
unset CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH OBJC_INCLUDE_PATH

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
trap 'rm -f -- "${binary}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_bcmf_sdio_bus.c" \
  "${root}/drivers/wireless/bcmf_sdio_bus.c" -o "${binary}"
"${binary}"
for guard in 0 1; do
options=()
if [[ "${guard}" == 1 ]]; then options+=(-DCONFIG_BCM2835_PM_WDT_GUARD); fi
gcc -std=c11 -Wall -Wextra -Werror -g "${options[@]}" \
  -DCONFIG_RASPI4B_SD_DMA \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/wireless/runtime_include" \
  -I"${root}/tests/watchdog/include" -I"${root}/tests/thermal/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_raspi4b_wifi_transport.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_wifi_transport.c" -o "${binary}"
"${binary}"
done
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/wireless/netdev_include" \
  -I"${root}/tests/genet/netdev_include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  "${root}/tests/wireless/test_raspi4b_wifi.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_wifi.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_bdc.c" \
  "${root}/drivers/wireless/bcmf_bdc.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_firmware.c" \
  "${root}/drivers/wireless/bcmf_firmware.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_sdpcm.c" \
  "${root}/drivers/wireless/bcmf_sdpcm.c" \
  "${root}/drivers/wireless/bcmf_bdc.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_clm.c" \
  "${root}/drivers/wireless/bcmf_clm.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_scan.c" \
  "${root}/drivers/wireless/bcmf_scan.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_station.c" \
  "${root}/drivers/wireless/bcmf_station.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/wireless/netdev_include" \
  -I"${root}/tests/genet/netdev_include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  "${root}/tests/wireless/test_netdev.c" \
  "${root}/drivers/wireless/bcmf_netdev.c" \
  "${root}/drivers/wireless/bcmf_station.c" -o "${binary}"
"${binary}"
