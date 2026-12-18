#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
trap 'rm -f -- "${binary}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/mmc/test_sdhci_sdio.c" \
  "${root}/drivers/mmc/sdhci_sdio.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/netdev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/mmc/test_shared_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_mmc_irq.c" -o "${binary}"
"${binary}"
