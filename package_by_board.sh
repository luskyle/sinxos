#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="${ROOT_DIR}/_build"
OUT_ROOT="${ROOT_DIR}/dist"
FORMATS="bin,hex,srec"
TARGET_NAME="sinxos-init"
BOARD_NAME=""
SKIP_BUILD=0
CLEAN_OUT=0
REBUILD=0

usage() {
  cat <<'EOF'
Usage:
  ./package_by_board.sh [options]

Options:
  --board <name>         Override board name (default: read from .config)
  --build-dir <path>     Build directory (default: _build)
  --out-dir <path>       Output root directory (default: dist)
  --formats <list>       Output formats, comma-separated: bin,hex,srec
                         (default: bin,hex,srec)
  --target <name>        ELF target file name in build dir (default: sinxos-init)
  --skip-build           Skip cmake configure/build step
  --rebuild              Force clean reconfigure and rebuild before packaging
  --clean                Remove board output directory before packaging
  -h, --help             Show this help

Examples:
  ./package_by_board.sh
  ./package_by_board.sh --board qemu-intel64 --formats bin,hex
  ./package_by_board.sh --build-dir _build --out-dir dist
EOF
}

read_config_value() {
  local key="$1"
  local cfg="${ROOT_DIR}/.config"

  if [[ ! -f "${cfg}" ]]; then
    return 1
  fi

  local line
  line="$(grep -E "^${key}=" "${cfg}" | head -n1 || true)"
  if [[ -z "${line}" ]]; then
    return 1
  fi

  line="${line#*=}"
  line="${line%\"}"
  line="${line#\"}"
  printf '%s' "${line}"
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --board)
      BOARD_NAME="$2"
      shift 2
      ;;
    --build-dir)
      BUILD_DIR="$2"
      shift 2
      ;;
    --out-dir)
      OUT_ROOT="$2"
      shift 2
      ;;
    --formats)
      FORMATS="$2"
      shift 2
      ;;
    --target)
      TARGET_NAME="$2"
      shift 2
      ;;
    --skip-build)
      SKIP_BUILD=1
      shift
      ;;
    --rebuild)
      REBUILD=1
      shift
      ;;
    --clean)
      CLEAN_OUT=1
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "Unknown argument: $1" >&2
      usage
      exit 2
      ;;
  esac
done

if [[ "${SKIP_BUILD}" -eq 1 && "${REBUILD}" -eq 1 ]]; then
  echo "--rebuild cannot be used with --skip-build" >&2
  exit 2
fi

ARCH_NAME="$(read_config_value CONFIG_ARCH || true)"
CHIP_NAME="$(read_config_value CONFIG_ARCH_CHIP || true)"
CFG_BOARD="$(read_config_value CONFIG_ARCH_BOARD || true)"

if [[ -z "${BOARD_NAME}" ]]; then
  if [[ -n "${CFG_BOARD}" ]]; then
    BOARD_NAME="${CFG_BOARD}"
  elif [[ -n "${ARCH_NAME}" || -n "${CHIP_NAME}" ]]; then
    BOARD_NAME="${ARCH_NAME}-${CHIP_NAME}"
  else
    BOARD_NAME="unknown-board"
  fi
fi

if [[ "${SKIP_BUILD}" -eq 0 ]]; then
  if [[ "${REBUILD}" -eq 1 ]]; then
    if [[ -n "${BUILD_DIR}" && "${BUILD_DIR}" != "/" ]]; then
      rm -rf "${BUILD_DIR}"
    fi
  fi

  if [[ ! -f "${BUILD_DIR}/build.ninja" ]]; then
    cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja
  fi
  cmake --build "${BUILD_DIR}" -j
fi

ELF_PATH="${BUILD_DIR}/${TARGET_NAME}"
if [[ ! -f "${ELF_PATH}" ]]; then
  if [[ -f "${BUILD_DIR}/sinxos-init" ]]; then
    ELF_PATH="${BUILD_DIR}/sinxos-init"
  elif [[ -f "${BUILD_DIR}/sinxos" ]]; then
    ELF_PATH="${BUILD_DIR}/sinxos"
  else
    echo "Cannot find ELF target in ${BUILD_DIR}." >&2
    echo "Try --target <file> to specify the target file name." >&2
    exit 3
  fi
fi

OBJCOPY_BIN="objcopy"
if [[ -f "${BUILD_DIR}/CMakeCache.txt" ]]; then
  CACHED_OBJCOPY="$(grep -E '^CMAKE_OBJCOPY:FILEPATH=' "${BUILD_DIR}/CMakeCache.txt" | head -n1 | cut -d= -f2- || true)"
  if [[ -n "${CACHED_OBJCOPY}" ]]; then
    OBJCOPY_BIN="${CACHED_OBJCOPY}"
  fi
fi

if ! command -v "${OBJCOPY_BIN}" >/dev/null 2>&1; then
  echo "objcopy not found: ${OBJCOPY_BIN}" >&2
  exit 4
fi

STAMP="$(date +%Y%m%d-%H%M%S)"
BOARD_DIR="${OUT_ROOT}/${BOARD_NAME}"
PKG_DIR="${BOARD_DIR}/${STAMP}"

if [[ "${CLEAN_OUT}" -eq 1 ]]; then
  rm -rf "${BOARD_DIR}"
fi

mkdir -p "${PKG_DIR}"

BASE_NAME="sinxos-${BOARD_NAME}"
cp -f "${ELF_PATH}" "${PKG_DIR}/${BASE_NAME}.elf"

if [[ -f "${BUILD_DIR}/sinxos.map" ]]; then
  cp -f "${BUILD_DIR}/sinxos.map" "${PKG_DIR}/${BASE_NAME}.map"
fi

IFS=',' read -r -a FORMAT_ARRAY <<< "${FORMATS}"
for fmt in "${FORMAT_ARRAY[@]}"; do
  fmt="$(echo "${fmt}" | tr '[:upper:]' '[:lower:]' | xargs)"
  case "${fmt}" in
    bin)
      "${OBJCOPY_BIN}" -O binary "${ELF_PATH}" "${PKG_DIR}/${BASE_NAME}.bin"
      ;;
    hex)
      "${OBJCOPY_BIN}" -O ihex "${ELF_PATH}" "${PKG_DIR}/${BASE_NAME}.hex"
      ;;
    srec)
      "${OBJCOPY_BIN}" -O srec "${ELF_PATH}" "${PKG_DIR}/${BASE_NAME}.srec"
      ;;
    "")
      ;;
    *)
      echo "Unsupported format: ${fmt}. Supported: bin,hex,srec" >&2
      exit 5
      ;;
  esac
done

(
  cd "${PKG_DIR}"
  sha256sum * > SHA256SUMS
)

MANIFEST_FILE="${PKG_DIR}/manifest.txt"
{
  echo "board=${BOARD_NAME}"
  echo "arch=${ARCH_NAME:-unknown}"
  echo "chip=${CHIP_NAME:-unknown}"
  echo "build_dir=${BUILD_DIR}"
  echo "elf=$(basename "${BASE_NAME}.elf")"
  echo "formats=${FORMATS}"
  echo "generated_at=$(date -Iseconds)"
} > "${MANIFEST_FILE}"

cat <<EOF
Package generated successfully.
Board: ${BOARD_NAME}
ELF:   ${ELF_PATH}
Out:   ${PKG_DIR}
Files:
$(ls -1 "${PKG_DIR}" | sed 's/^/  - /')
EOF
