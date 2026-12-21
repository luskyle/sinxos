#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
surface_binary="$(mktemp)"
trap 'rm -f -- "${binary}" "${surface_binary}"' EXIT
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
echo "BCM2835 firmware framebuffer tests passed."
