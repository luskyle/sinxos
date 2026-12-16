#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
link_binary="$(mktemp)"
trap 'rm -f -- "${binary}" "${link_binary}"' EXIT
gcc -std=c11 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/genet/test_mdio.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_genet_mdio.c" \
  "${root}/drivers/net/mdio/bcmgenet_mdio.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_genet_regs.c" -o "${binary}"
"${binary}"
gcc -std=c11 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/genet/test_link.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_genet_link.c" \
  "${root}/drivers/net/phy/mii_link.c" -o "${link_binary}"
"${link_binary}"
