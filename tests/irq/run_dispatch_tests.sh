#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
legacy="$(mktemp)"
trap 'rm -f -- "${binary}" "${legacy}"' EXIT

"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/irq/include" \
  "${root}/kernel/irq/sinxos_irq_dispatch.c" \
  "${root}/tests/irq/test_dispatch.c" -o "${binary}"
"${binary}"
 "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/irq/include" \
  "${root}/kernel/irq/irq_attach.c" \
  "${root}/tests/irq/test_attach_legacy.c" -o "${legacy}"
"${legacy}"
printf 'SinxOS IRQ dispatch host tests passed.\n'
