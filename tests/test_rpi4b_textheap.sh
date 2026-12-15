#!/usr/bin/env bash
set -euo pipefail

unset CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH OBJC_INCLUDE_PATH

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
for tool in cmake ninja aarch64-none-elf-nm; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing text heap test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

mkdir -p "${ROOT_DIR}/_build"
WORK_DIR="$(mktemp -d "${ROOT_DIR}/_build/textheap.XXXXXX")"
trap 'rm -rf -- "${WORK_DIR}"' EXIT
BUILD="${WORK_DIR}/build"

for mode in disabled enabled; do
  expected=0
  sed '/^CONFIG_ARCH_USE_TEXT_HEAP=/d' \
    "${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig" >"${WORK_DIR}/config"
  printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' >>"${WORK_DIR}/config"
  if [[ "${mode}" == enabled ]]; then
    printf 'CONFIG_ARCH_USE_TEXT_HEAP=y\n' >>"${WORK_DIR}/config"
    expected=1048576
  fi

  if ! cmake -S "${ROOT_DIR}" -B "${BUILD}" -G Ninja \
       -DSINXOS_TRUE_KERNEL_DEBUG=ON \
       -DSINXOS_CONFIG_FILE="${WORK_DIR}/config" \
       >"${WORK_DIR}/build.log" 2>&1 ||
     ! cmake --build "${BUILD}" --target sinxos-init -j 2 \
       >>"${WORK_DIR}/build.log" 2>&1; then
    tail -60 "${WORK_DIR}/build.log"
    printf 'Text heap fixture build failed: %s\n' "${mode}" >&2
    exit 1
  fi

  aarch64-none-elf-nm --defined-only "${BUILD}/sinxos-init" >"${WORK_DIR}/symbols"
  start="$(awk '$3 == "_sload" { print "0x" $1 }' "${WORK_DIR}/symbols")"
  end="$(awk '$3 == "_eload" { print "0x" $1 }' "${WORK_DIR}/symbols")"
  rodata="$(awk '$3 == "_srodata" { print "0x" $1 }' "${WORK_DIR}/symbols")"
  heap="$(awk '$3 == "g_idle_topstack" { print "0x" $1 }' "${WORK_DIR}/symbols")"
  if [[ -z "${start}" || -z "${end}" || -z "${rodata}" || -z "${heap}" ]] ||
     ((end - start != expected || start % 4096 != 0 ||
       end > rodata || end > heap)); then
    printf 'Invalid text heap layout: mode=%s start=%s end=%s rodata=%s heap=%s\n' \
      "${mode}" "${start}" "${end}" "${rodata}" "${heap}" >&2
    exit 1
  fi

  if ! "${ROOT_DIR}/scripts/run_rpi4b_cli.sh" \
       --kernel "${BUILD}/sinxos-init" --smoke >"${WORK_DIR}/qemu.log" 2>&1; then
    cat "${WORK_DIR}/qemu.log"
    printf 'Text heap configuration did not reach CLI: %s\n' "${mode}" >&2
    exit 1
  fi
  printf 'TEXTHEAPTEST PASS mode=%s reserved_bytes=%s\n' "${mode}" "${expected}"
done
