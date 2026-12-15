#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -f -- "${tmp}/sinxos-conf.h" "${tmp}/sinxos/sys/types.h" "${tmp}/sinxos/stdint.h" "${tmp}/sinxos/assert.h" "${tmp}/sinxos/errno.h" "${tmp}/sinxos/debug.h" "${tmp}/sinxos/arch/arch.h" "${tmp}/sinxos/libs/pci/pci.h" "${tmp}/sinxos/libs/spinlock.h" "${tmp}/arch/irq.h" "${tmp}/arm64_internal.h" "${tmp}/arm64_gic.h" "${tmp}/gic-test"; rmdir "${tmp}/sinxos/sys" "${tmp}/sinxos/arch" "${tmp}/sinxos/libs/pci" "${tmp}/sinxos/libs" "${tmp}/sinxos" "${tmp}/arch" "${tmp}"' EXIT
mkdir -p "${tmp}/sinxos/sys" "${tmp}/sinxos/arch" \
  "${tmp}/sinxos/libs/pci" "${tmp}/arch"
for header in sinxos-conf.h sinxos/sys/types.h sinxos/stdint.h \
  sinxos/assert.h sinxos/errno.h sinxos/debug.h sinxos/arch/arch.h \
  sinxos/libs/pci/pci.h sinxos/libs/spinlock.h arch/irq.h arm64_internal.h \
  arm64_gic.h; do
  : >"${tmp}/${header}"
done

for mode in nonsecure secure smp secure-smp; do
  flags=()
  if [[ "${mode}" == secure || "${mode}" == secure-smp ]]; then
    flags+=(-DCONFIG_ARCH_TRUSTZONE_SECURE)
  fi
  if [[ "${mode}" == smp || "${mode}" == secure-smp ]]; then
    flags+=(-DCONFIG_SMP)
  fi
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Wno-unused-parameter \
    -fsanitize=undefined -fno-sanitize-recover=all -pthread -I"${tmp}" \
    -include "${root}/tests/irq/gicv2_dist_mock.h" "${flags[@]}" \
    "${root}/kernel/arch/arm64/common/arm64_gicv2.c" \
    "${root}/tests/irq/test_gicv2_dist.c" -o "${tmp}/gic-test"
  "${tmp}/gic-test"
done
