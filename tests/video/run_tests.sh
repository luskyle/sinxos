#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
surface_binary="$(mktemp)"
bus_binary="$(mktemp)"
trap 'rm -f -- "${binary}" "${surface_binary}" "${bus_binary}"' EXIT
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
echo "BCM2835 firmware framebuffer tests passed."
