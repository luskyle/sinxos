#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
hub_binary="$(mktemp)"
trap 'rm -f -- "${binary}" "${hub_binary}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_xhci.c" \
  "${root}/drivers/usb/xhci.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_usb_hub.c" \
  "${root}/drivers/usb/usb_hub.c" -o "${hub_binary}"
"${hub_binary}"
