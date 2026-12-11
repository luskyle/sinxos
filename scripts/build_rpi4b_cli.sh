#!/usr/bin/env bash
set -euo pipefail

# Keep host SDK headers out of the bare-metal cross-compiler search path.
unset CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH OBJC_INCLUDE_PATH

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
CONFIG_SOURCE="${ROOT_DIR}/bsp/arm64/raspi4b/configs/cli/defconfig"
BUILD_DIR="${ROOT_DIR}/_build/raspi4b-cli"
CONFIG_FILE="${ROOT_DIR}/.config"
BACKUP_FILE=""
HAD_CONFIG=0

usage() {
  printf 'Usage: %s [--qemu] [--timer-test] [--clean]\n' "$0"
  printf 'Build the Raspberry Pi 4B CLI; --qemu builds a separate QEMU-only image.\n'
  printf 'Use --timer-test for a separate diagnostic image that tests timer wakeup.\n'
}

CLEAN=0
QEMU_ONLY=0
TIMER_TEST=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --clean) CLEAN=1; shift ;;
    --qemu) QEMU_ONLY=1; shift ;;
    --timer-test) TIMER_TEST=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) printf 'Unknown option: %s\n' "$1" >&2; usage >&2; exit 2 ;;
  esac
done

for tool in cmake ninja aarch64-none-elf-gcc aarch64-none-elf-g++ \
  aarch64-none-elf-objcopy; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing required build tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

if [[ -f "${CONFIG_FILE}" ]]; then
  BACKUP_FILE="$(mktemp)"
  cp "${CONFIG_FILE}" "${BACKUP_FILE}"
  HAD_CONFIG=1
fi

restore_config() {
  if [[ "${HAD_CONFIG}" -eq 1 ]]; then
    cp "${BACKUP_FILE}" "${CONFIG_FILE}"
    rm -f "${BACKUP_FILE}"
  else
    rm -f "${CONFIG_FILE}"
  fi
}
trap restore_config EXIT

cp "${CONFIG_SOURCE}" "${CONFIG_FILE}"
if [[ "${QEMU_ONLY}" -eq 1 ]]; then
  BUILD_DIR="${ROOT_DIR}/_build/raspi4b-qemu-cli"
  printf '\nCONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP=y\n' >>"${CONFIG_FILE}"
fi
if [[ "${TIMER_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-timer-test"
  printf '\nCONFIG_RASPI4B_TIMER_SELFTEST=y\n' >>"${CONFIG_FILE}"
fi
if [[ "${CLEAN}" -eq 1 ]]; then
  cmake -E rm -rf "${BUILD_DIR}"
fi

cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja \
  -DSINXOS_TRUE_KERNEL_DEBUG=ON
cmake --build "${BUILD_DIR}" --target sinxos-init
aarch64-none-elf-objcopy -O binary \
  "${BUILD_DIR}/sinxos-init" "${BUILD_DIR}/sinxos-rpi4b.img"

printf '\nBuild complete: %s/sinxos-init\n' "${BUILD_DIR}"
printf 'Raspberry Pi boot image: %s/sinxos-rpi4b.img\n' "${BUILD_DIR}"
if [[ "${QEMU_ONLY}" -eq 1 ]]; then
  printf 'QEMU-only image: do not use this build on real hardware.\n'
  printf 'Run ./scripts/run_rpi4b_cli.sh to boot it in QEMU.\n'
fi
if [[ "${TIMER_TEST}" -eq 1 ]]; then
  printf 'Timer self-test image: not intended for normal boot.\n'
fi
