#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${1:-${ROOT_DIR}/_build/raspi4b-cli-sd-write-fat}"
TICK_PATH="${2:-batched}"
if [[ "${TICK_PATH}" != batched && "${TICK_PATH}" != legacy ]]; then
  printf 'Tick path must be batched or legacy: %s\n' "${TICK_PATH}" >&2
  exit 2
fi
TIMER_OBJ="${BUILD_DIR}/kernel/CMakeFiles/arch.dir/arch/arm64/common/arm64_arch_timer.c.obj"
ADAPTER_OBJ="${BUILD_DIR}/kernel/CMakeFiles/arch.dir/arch/arm64/qemu/qemu_timer.c.obj"
ELF="${BUILD_DIR}/sinxos-init"
NM="${NM:-aarch64-none-elf-nm}"

if ! command -v "${NM}" >/dev/null 2>&1; then
  printf 'Missing symbol tool: %s\n' "${NM}" >&2
  exit 127
fi

for file in "${TIMER_OBJ}" "${ADAPTER_OBJ}" "${ELF}"; do
  if [[ ! -f "${file}" ]]; then
    printf 'Missing ARM64 periodic build artifact: %s\n' "${file}" >&2
    exit 2
  fi
done

timer_symbols="$("${NM}" "${TIMER_OBJ}")"
adapter_symbols="$("${NM}" "${ADAPTER_OBJ}")"
elf_symbols="$("${NM}" "${ELF}")"
if [[ "${TICK_PATH}" == legacy ]]; then
  expected=nxsched_process_timer
  unexpected=nxsched_process_ticks
else
  expected=nxsched_process_ticks
  unexpected=nxsched_process_timer
fi

if grep -Eq '(^|[[:space:]])nxsched_process_(timer|ticks)$' <<<"${timer_symbols}" ||
   ! grep -Eq "(^|[[:space:]])U[[:space:]]+${expected}$" <<<"${adapter_symbols}" ||
   grep -Eq "(^|[[:space:]])U[[:space:]]+${unexpected}$" <<<"${adapter_symbols}" ||
   ! grep -Eq '[[:space:]][tT][[:space:]]+qemu_process_ticks$' <<<"${adapter_symbols}" ||
   ! grep -Eq '(^|[[:space:]])U[[:space:]]+arm64_arch_timer_tick_initialize$' <<<"${adapter_symbols}" ||
   ! grep -Eq '[[:space:]][tT][[:space:]]+qemu_process_ticks$' <<<"${elf_symbols}"; then
  printf 'ARM64 timer/scheduler boundary is missing or directly coupled: %s\n' \
    "${BUILD_DIR}" >&2
  exit 1
fi

printf 'ARM64 %s periodic timer/scheduler boundary verified: %s\n' \
  "${TICK_PATH}" "${BUILD_DIR}"
