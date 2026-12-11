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
  printf 'Usage: %s [--qemu] [--timer-test] [--gpio-test] [--storage-test] [--sd-readonly] [--sd-write] [--sd-fat] [--sd-read-test] [--sd-write-test] [--clean]\n' "$0"
  printf 'Build the Raspberry Pi 4B CLI; --qemu builds a separate QEMU-only image.\n'
  printf 'Use --timer-test for a separate diagnostic image that tests timer wakeup.\n'
  printf 'Use --gpio-test for a separate GPIO diagnostic image.\n'
  printf 'Use --storage-test for a separate read-only eMMC2 diagnostic image.\n'
  printf 'Use --sd-readonly to enable the experimental read-only SD block device.\n'
  printf 'Use --sd-write for unrestricted experimental writes, or --sd-fat for an isolated data partition.\n'
  printf 'Use --sd-read-test for a separate read-only SD card diagnostic image.\n'
  printf 'Use --qemu --sd-write-test for destructive tests on a disposable image only.\n'
}

CLEAN=0
QEMU_ONLY=0
TIMER_TEST=0
GPIO_TEST=0
STORAGE_TEST=0
SD_READ_TEST=0
SD_READONLY=0
SD_WRITE=0
SD_FAT=0
SD_WRITE_TEST=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --clean) CLEAN=1; shift ;;
    --qemu) QEMU_ONLY=1; shift ;;
    --timer-test) TIMER_TEST=1; shift ;;
    --gpio-test) GPIO_TEST=1; shift ;;
    --storage-test) STORAGE_TEST=1; shift ;;
    --sd-readonly) SD_READONLY=1; shift ;;
    --sd-write) SD_WRITE=1; shift ;;
    --sd-fat) SD_WRITE=1; SD_FAT=1; shift ;;
    --sd-write-test) SD_WRITE=1; SD_WRITE_TEST=1; shift ;;
    --sd-read-test) SD_READ_TEST=1; shift ;;
    -h|--help) usage; exit 0 ;;
    *) printf 'Unknown option: %s\n' "$1" >&2; usage >&2; exit 2 ;;
  esac
done

if [[ "${SD_READ_TEST}" -eq 1 && "${SD_WRITE}" -eq 1 ]]; then
  printf '%s\n' '--sd-read-test cannot be combined with write-enabled builds.' >&2
  exit 2
fi
if [[ "${SD_WRITE_TEST}" -eq 1 && ( "${QEMU_ONLY}" -ne 1 || "${SD_FAT}" -eq 1 ) ]]; then
  printf '%s\n' '--sd-write-test requires --qemu and cannot be combined with --sd-fat.' >&2
  exit 2
fi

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
if [[ "${GPIO_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-gpio-test"
  printf '\nCONFIG_RASPI4B_GPIO_SELFTEST=y\n' >>"${CONFIG_FILE}"
fi
if [[ "${STORAGE_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-storage-test"
  printf '\nCONFIG_RASPI4B_EMMC2_SELFTEST=y\n' >>"${CONFIG_FILE}"
fi
if [[ "${SD_READONLY}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-sd-readonly"
  printf '\nCONFIG_RASPI4B_SD_READONLY=y\n' >>"${CONFIG_FILE}"
fi
if [[ "${SD_WRITE}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-sd-write"
  if [[ "${SD_READONLY}" -eq 0 ]]; then
    printf '\nCONFIG_RASPI4B_SD_READONLY=y\n' >>"${CONFIG_FILE}"
  fi
  printf '\nCONFIG_RASPI4B_SD_WRITE=y\n' >>"${CONFIG_FILE}"
fi
if [[ "${SD_FAT}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-fat"
  printf '\nCONFIG_FS_FAT=y\nCONFIG_RASPI4B_SD_FAT=y\n' >>"${CONFIG_FILE}"
fi
if [[ "${SD_WRITE_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-test"
  printf '\nCONFIG_RASPI4B_SD_WRITE_SELFTEST=y\n' >>"${CONFIG_FILE}"
fi
if [[ "${SD_READ_TEST}" -eq 1 ]]; then
  BUILD_DIR="${BUILD_DIR}-sd-read-test"
  if [[ "${SD_READONLY}" -eq 0 ]]; then
    printf '\nCONFIG_RASPI4B_SD_READONLY=y\n' >>"${CONFIG_FILE}"
  fi
  printf '\nCONFIG_RASPI4B_SD_READ_SELFTEST=y\n' >>"${CONFIG_FILE}"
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
if [[ "${GPIO_TEST}" -eq 1 ]]; then
  printf 'GPIO self-test image: not intended for normal boot.\n'
fi
if [[ "${STORAGE_TEST}" -eq 1 ]]; then
  printf 'eMMC2 self-test image: not intended for normal boot.\n'
fi
if [[ "${SD_READ_TEST}" -eq 1 ]]; then
  printf 'SD read-only self-test image: not intended for normal boot.\n'
fi
if [[ "${SD_READONLY}" -eq 1 && "${SD_WRITE}" -eq 0 ]]; then
  printf 'Experimental read-only SD block device enabled.\n'
fi
if [[ "${SD_WRITE}" -eq 1 && "${SD_FAT}" -eq 0 ]]; then
  printf 'WARNING: SD writes enabled; use only a dedicated test card.\n'
fi
if [[ "${SD_FAT}" -eq 1 ]]; then
  printf 'Experimental FAT root: writes restricted to validated SINXOSDATA partition 2.\n'
fi
