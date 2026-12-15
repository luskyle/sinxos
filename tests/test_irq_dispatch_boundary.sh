#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
build="${1:-${root}/_build/raspi4b-cli-timer-test-sd-write-fat-evidence}"
path="${2:-legacy}"
nm="${NM:-aarch64-none-elf-nm}"
if [[ "${path}" == sinxos ]]; then
  selected=sinxos_irq_dispatch
  other=irq_dispatch
elif [[ "${path}" == legacy ]]; then
  selected=irq_dispatch
  other=sinxos_irq_dispatch
else
  printf 'IRQ dispatch path must be legacy or sinxos: %s\n' "${path}" >&2
  exit 2
fi

object="${build}/kernel/CMakeFiles/kernel.dir/irq/${selected}.c.obj"
map="${build}/sinxos-init.map"
elf="${build}/sinxos-init"
if ! command -v "${nm}" >/dev/null 2>&1; then
  printf 'Missing symbol tool: %s\n' "${nm}" >&2
  exit 127
fi
for file in "${object}" "${map}" "${elf}"; do
  if [[ ! -f "${file}" ]]; then
    printf 'Missing IRQ dispatch build artifact: %s\n' "${file}" >&2
    exit 2
  fi
done

symbols="$("${nm}" "${object}")"
elf_symbols="$("${nm}" "${elf}")"
doirq_symbols="$("${nm}" "${build}/kernel/CMakeFiles/arch.dir/arch/arm64/common/arm64_doirq.c.obj")"
if ! grep -Fxq "kernel/libkernel.a(${selected}.c.obj)" "${map}" ||
   grep -Fxq "kernel/libkernel.a(${other}.c.obj)" "${map}" ||
   ! grep -Eq '[[:space:]]T[[:space:]]+irq_dispatch$' <<<"${symbols}" ||
   ! grep -Eq '[[:space:]]U[[:space:]]+irq_dispatch$' <<<"${doirq_symbols}" ||
   ! grep -Eq '[[:space:]]T[[:space:]]+irq_dispatch$' <<<"${elf_symbols}"; then
  printf 'Unexpected ARM64 IRQ dispatch boundary: %s (%s)\n' "${build}" "${path}" >&2
  exit 1
fi
if [[ "${path}" == sinxos ]]; then
  for symbol in irq_initialize irq_attach; do
    if ! grep -Eq "[[:space:]]T[[:space:]]+${symbol}$" <<<"${symbols}"; then
      printf 'Missing SinxOS IRQ core symbol: %s\n' "${symbol}" >&2
      exit 1
    fi
  done
  if grep -Eq '[[:space:]]g_irqvector$' <<<"${elf_symbols}" ||
     grep -Fxq 'kernel/libkernel.a(irq_initialize.c.obj)' "${map}" ||
     grep -Fxq 'kernel/libkernel.a(irq_attach.c.obj)' "${map}"; then
    printf 'Legacy IRQ table or registration linked into SinxOS IRQ core.\n' >&2
    exit 1
  fi
elif ! grep -Eq '[[:space:]]U[[:space:]]+g_irqvector$' <<<"${symbols}"; then
  printf 'Legacy dispatcher does not reference its IRQ table.\n' >&2
  exit 1
fi
printf 'ARM64 %s IRQ dispatch boundary verified: %s\n' "${path}" "${build}"
