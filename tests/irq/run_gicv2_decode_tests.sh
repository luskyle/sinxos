#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -f -- "${tmp}/sinxos-conf.h" "${tmp}/sinxos/stdint.h" "${tmp}/sinxos/assert.h" "${tmp}/arch/irq.h" "${tmp}/arch/chip/chip.h" "${tmp}/arm64_arch.h" "${tmp}/arm64_internal.h" "${tmp}/gic-test"; rmdir "${tmp}/arch/chip" "${tmp}/arch" "${tmp}/sinxos" "${tmp}"' EXIT
mkdir -p "${tmp}/sinxos" "${tmp}/arch/chip"
for header in sinxos-conf.h sinxos/stdint.h sinxos/assert.h arch/irq.h \
  arch/chip/chip.h arm64_arch.h arm64_internal.h; do
  : >"${tmp}/${header}"
done

for mode in combined split; do
  flags=()
  if [[ "${mode}" == split ]]; then
    flags+=(-DCONFIG_ARM_GIC_EOIMODE)
  fi
  cc -std=c11 -Wall -Wextra -Werror -I"${tmp}" \
    -include "${root}/tests/irq/gicv2_mock.h" "${flags[@]}" \
    "${root}/kernel/arch/arm64/common/arm64_gicv2_decode.c" \
    "${root}/tests/irq/test_gicv2_decode.c" -o "${tmp}/gic-test"
  "${tmp}/gic-test"
done
