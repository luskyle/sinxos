#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
link_binary="$(mktemp)"
restart_binary="$(mktemp)"
cache_binary="$(mktemp)"
mac_binary="$(mktemp)"
dma_binary="$(mktemp)"
ring_binary="$(mktemp)"
netdev_binary="$(mktemp)"
trap 'rm -f -- "${binary}" "${link_binary}" "${restart_binary}" "${cache_binary}" "${mac_binary}" "${dma_binary}" "${ring_binary}" "${netdev_binary}"' EXIT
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
gcc -std=c11 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/genet/test_restart.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_genet_restart_test.c" \
  -o "${restart_binary}"
"${restart_binary}"
gcc -std=c11 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  -DCONFIG_ARCH_DCACHE -DCONFIG_ARCH_ICACHE \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/genet/test_cache.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_cache_test.c" \
  -o "${cache_binary}"
"${cache_binary}"
gcc -std=c11 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/genet/test_mac.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_genet_mac_test.c" \
  "${root}/drivers/net/bcmgenet/bcmgenet_mac.c" \
  -o "${mac_binary}"
"${mac_binary}"
gcc -std=c11 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/genet/test_dma.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_genet_dma_test.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_genet_regs.c" \
  "${root}/drivers/net/bcmgenet/bcmgenet_dma.c" \
  -o "${dma_binary}"
"${dma_binary}"
gcc -std=c11 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/genet/test_ring.c" \
  "${root}/drivers/net/bcmgenet/bcmgenet_dma.c" \
  -o "${ring_binary}"
"${ring_binary}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -DCONFIG_NET_IPv4 -DCONFIG_NET_ARP -DCONFIG_SCHED_HPWORK \
  -DCONFIG_NET_ETH_PKTSIZE=1514 \
  -I"${root}/tests/genet/netdev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/genet/test_netdev.c" \
  "${root}/drivers/net/bcmgenet/bcmgenet_netdev.c" \
  -o "${netdev_binary}"
"${netdev_binary}"
