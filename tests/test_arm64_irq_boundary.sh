#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${1:-${ROOT_DIR}/_build/raspi4b-cli-timer-test-sd-write-fat}"
IRQ_PATH="${2:-legacy}"
NM="${NM:-aarch64-none-elf-nm}"
OBJDUMP="${OBJDUMP:-aarch64-none-elf-objdump}"
OBJECT="${BUILD_DIR}/kernel/CMakeFiles/kernel.dir/sched/sched_processtimer.c.obj"
ELF="${BUILD_DIR}/sinxos-init"

if [[ "${IRQ_PATH}" != legacy && "${IRQ_PATH}" != sinxos ]]; then
  printf 'IRQ state path must be legacy or sinxos: %s\n' "${IRQ_PATH}" >&2
  exit 2
fi
for tool in "${NM}" "${OBJDUMP}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing symbol tool: %s\n' "${tool}" >&2
    exit 127
  fi
done
for file in "${OBJECT}" "${ELF}"; do
  if [[ ! -f "${file}" ]]; then
    printf 'Missing IRQ state build artifact: %s\n' "${file}" >&2
    exit 2
  fi
done

if [[ "${IRQ_PATH}" == sinxos ]]; then
  prefix=sinxos_arm64_irq
  unexpected=up_irq
else
  prefix=up_irq
  unexpected=sinxos_arm64_irq
fi
symbols="$("${NM}" "${OBJECT}")"
elf_symbols="$("${NM}" "${ELF}")"
disassembly="$("${OBJDUMP}" -dr "${OBJECT}")"
for action in save restore; do
  if ! grep -Eq "[[:space:]]t[[:space:]]+${prefix}_${action}$" <<<"${symbols}" ||
     ! grep -Eq "[[:space:]]t[[:space:]]+${prefix}_${action}$" <<<"${elf_symbols}" ||
     ! grep -Eq "[[:space:]]bl[[:space:]].*<${prefix}_${action}>" <<<"${disassembly}" ||
     grep -Eq "[[:space:]]t[[:space:]]+${unexpected}_${action}$" <<<"${symbols}"; then
    printf 'Unexpected ARM64 IRQ state call path: %s (%s)\n' \
      "${BUILD_DIR}" "${IRQ_PATH}" >&2
    exit 1
  fi
done
printf 'ARM64 %s local IRQ state boundary verified: %s\n' "${IRQ_PATH}" "${BUILD_DIR}"
