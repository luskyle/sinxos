#!/usr/bin/env bash
# -----------------------------------------------------------------------------
# run_qemu_from_package.sh
#
# 脚本用途：
#   直接使用 ./package_by_board.sh 生成的打包产物启动 QEMU，
#   让本地模拟基于发布形态的 dist 文件，而不是 _build 中间文件。
#
# 默认行为：
#   1) 从 .config 自动识别板型（优先 CONFIG_ARCH_BOARD，回退 ARCH-CHIP）。
#   2) 在 dist/<board>/<timestamp>/ 下选择最新时间戳目录。
#   3) 优先选择 sinxos-<board>.bin；若不存在则回退为该目录任意 *.bin。
#   4) 按板型关键字自动选择 QEMU 可执行文件
#      （如 x86_64 -> qemu-system-x86_64，arm -> qemu-system-arm）。
#   5) 默认按内核加载模式拼接并执行命令：
#      qemu-system-xxx ... -kernel <bin>
#
# 典型流程：
#   ./package_by_board.sh --rebuild
#   ./run_qemu_from_package.sh
#
# 常见用法：
#   - 仅预览命令（不实际执行）：
#       ./run_qemu_from_package.sh --dry-run
#   - 指定某个打包 bin 启动：
#       ./run_qemu_from_package.sh --bin dist/.../sinxos-xxx.bin
#   - 强制使用软件模拟：
#       ./run_qemu_from_package.sh --accel tcg
#   - 透传额外 QEMU 参数（放在 "--" 之后）：
#       ./run_qemu_from_package.sh -- --d guest_errors
#
# 注意事项：
#   - 本脚本不负责打包，要求 dist 中已有产物；若缺失请先执行
#     ./package_by_board.sh。
#   - accel=auto 时，检测到 /dev/kvm 则用 KVM，否则回退 TCG。
#   - load-mode=drive 会把 .bin 当作原始磁盘镜像，仅在你的启动链路
#     与镜像格式匹配时使用。
# -----------------------------------------------------------------------------
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
DIST_ROOT="${ROOT_DIR}/dist"
BOARD_NAME=""
BIN_PATH=""
ELF_PATH=""
QEMU_BIN=""
MACHINE="q35"
CPU="qemu64"
MEMORY="256M"
SMP="2"
ACCEL="auto"
NO_GRAPHIC=1
DRY_RUN=0
LOAD_MODE="kernel"
GDB_PORT=""
WAIT_GDB=0
DAEMONIZE=0
EXTRA_ARGS=()

usage() {
  cat <<'EOF'
Usage:
  ./run_qemu_from_package.sh [options] [-- <extra qemu args>]

Options:
  --board <name>        Board name under dist/ (default: auto from .config)
  --bin <path>          Use a specific packaged .bin file
  --qemu <cmd>          QEMU executable (default: auto by board)
  --machine <name>      QEMU machine type (default: q35)
  --cpu <name>          CPU model (default: qemu64)
  --mem <size>          Memory size (default: 256M)
  --smp <n>             CPU core count (default: 2)
  --accel <mode>        auto|kvm|tcg|none (default: auto)
  --graphic             Enable graphical output (disable -nographic)
  --load-mode <mode>    kernel|drive (default: kernel)
  --gdb <port>          Enable QEMU gdb stub on tcp::<port>
  --wait-gdb            Pause CPU at startup (-S), wait for debugger attach
  --daemonize           Run QEMU in background (useful with --gdb)
  --dry-run             Print command without running it
  -h, --help            Show this help

Notes:
  - If --bin is not given, script picks latest package:
      dist/<board>/<timestamp>/*.bin
  - load-mode=kernel uses: -kernel <bin>
  - load-mode=drive  uses: -drive format=raw,file=<bin>

Examples:
  ./run_qemu_from_package.sh
  ./run_qemu_from_package.sh --board x86_64-intel64
  ./run_qemu_from_package.sh --bin dist/x86_64-intel64/20260508-093921/sinxos-x86_64-intel64.bin
  ./run_qemu_from_package.sh --gdb 1234 --wait-gdb --daemonize
  ./run_qemu_from_package.sh --accel tcg -- --d guest_errors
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

auto_board_name() {
  local cfg_board
  local arch
  local chip

  cfg_board="$(read_config_value CONFIG_ARCH_BOARD || true)"
  arch="$(read_config_value CONFIG_ARCH || true)"
  chip="$(read_config_value CONFIG_ARCH_CHIP || true)"

  if [[ -n "${cfg_board}" ]]; then
    printf '%s' "${cfg_board}"
    return 0
  fi

  if [[ -n "${arch}" || -n "${chip}" ]]; then
    printf '%s-%s' "${arch:-unknown}" "${chip:-unknown}"
    return 0
  fi

  printf '%s' "x86_64-intel64"
}

auto_qemu_bin() {
  local board="$1"

  case "${board}" in
    x86_64*|*intel64*|*x64*)
      printf '%s' "qemu-system-x86_64"
      ;;
    x86*|i386*)
      printf '%s' "qemu-system-i386"
      ;;
    arm64*|aarch64*)
      printf '%s' "qemu-system-aarch64"
      ;;
    arm*)
      printf '%s' "qemu-system-arm"
      ;;
    riscv64*|risc-v*)
      printf '%s' "qemu-system-riscv64"
      ;;
    *)
      printf '%s' "qemu-system-x86_64"
      ;;
  esac
}

find_latest_bin() {
  local board="$1"
  local board_dir="${DIST_ROOT}/${board}"
  local latest_dir
  local picked

  if [[ ! -d "${board_dir}" ]]; then
    echo "dist board directory does not exist: ${board_dir}" >&2
    echo "Run ./package_by_board.sh first or pass --bin." >&2
    exit 2
  fi

  latest_dir="$(find "${board_dir}" -mindepth 1 -maxdepth 1 -type d | sort | tail -n1)"
  if [[ -z "${latest_dir}" ]]; then
    echo "No package timestamp directory under: ${board_dir}" >&2
    echo "Run ./package_by_board.sh first or pass --bin." >&2
    exit 2
  fi

  picked="$(find "${latest_dir}" -maxdepth 1 -type f -name "sinxos-${board}.bin" | head -n1 || true)"
  if [[ -z "${picked}" ]]; then
    picked="$(find "${latest_dir}" -maxdepth 1 -type f -name "*.bin" | sort | head -n1 || true)"
  fi

  if [[ -z "${picked}" ]]; then
    echo "No .bin file found in latest package: ${latest_dir}" >&2
    exit 2
  fi

  printf '%s' "${picked}"
}

find_elf_for_bin() {
  local bin_path="$1"
  local dir
  local base
  local board
  local picked

  dir="$(dirname "${bin_path}")"
  base="$(basename "${bin_path}")"
  board="${base#sinxos-}"
  board="${board%.bin}"

  picked="${dir}/sinxos-${board}.elf"
  if [[ -f "${picked}" ]]; then
    printf '%s' "${picked}"
    return 0
  fi

  picked="$(find "${dir}" -maxdepth 1 -type f -name "*.elf" | sort | head -n1 || true)"
  printf '%s' "${picked}"
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --board)
      BOARD_NAME="$2"
      shift 2
      ;;
    --bin)
      BIN_PATH="$2"
      shift 2
      ;;
    --qemu)
      QEMU_BIN="$2"
      shift 2
      ;;
    --machine)
      MACHINE="$2"
      shift 2
      ;;
    --cpu)
      CPU="$2"
      shift 2
      ;;
    --mem)
      MEMORY="$2"
      shift 2
      ;;
    --smp)
      SMP="$2"
      shift 2
      ;;
    --accel)
      ACCEL="$2"
      shift 2
      ;;
    --graphic)
      NO_GRAPHIC=0
      shift
      ;;
    --load-mode)
      LOAD_MODE="$2"
      shift 2
      ;;
    --gdb)
      GDB_PORT="$2"
      shift 2
      ;;
    --wait-gdb)
      WAIT_GDB=1
      shift
      ;;
    --daemonize)
      DAEMONIZE=1
      shift
      ;;
    --dry-run)
      DRY_RUN=1
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    --)
      shift
      EXTRA_ARGS=("$@")
      break
      ;;
    *)
      echo "Unknown argument: $1" >&2
      usage
      exit 2
      ;;
  esac
done

if [[ -z "${BOARD_NAME}" ]]; then
  BOARD_NAME="$(auto_board_name)"
fi

if [[ -z "${BIN_PATH}" ]]; then
  BIN_PATH="$(find_latest_bin "${BOARD_NAME}")"
fi

if [[ ! -f "${BIN_PATH}" ]]; then
  echo "BIN file does not exist: ${BIN_PATH}" >&2
  exit 2
fi

ELF_PATH="$(find_elf_for_bin "${BIN_PATH}")"

if [[ -z "${QEMU_BIN}" ]]; then
  QEMU_BIN="$(auto_qemu_bin "${BOARD_NAME}")"
fi

if ! command -v "${QEMU_BIN}" >/dev/null 2>&1; then
  echo "QEMU executable not found: ${QEMU_BIN}" >&2
  exit 3
fi

CMD=("${QEMU_BIN}")

if [[ "${ACCEL}" == "auto" ]]; then
  if [[ -e /dev/kvm ]]; then
    CMD+=("-accel" "kvm")
  else
    CMD+=("-accel" "tcg")
  fi
elif [[ "${ACCEL}" == "kvm" || "${ACCEL}" == "tcg" ]]; then
  CMD+=("-accel" "${ACCEL}")
elif [[ "${ACCEL}" == "none" ]]; then
  :
else
  echo "Unsupported --accel: ${ACCEL}. Use auto|kvm|tcg|none." >&2
  exit 2
fi

if [[ -n "${GDB_PORT}" ]]; then
  if [[ ! "${GDB_PORT}" =~ ^[0-9]+$ ]]; then
    echo "Invalid --gdb port: ${GDB_PORT}" >&2
    exit 2
  fi

  CMD+=("-gdb" "tcp::${GDB_PORT}")

  # Use TCG in debug mode to avoid KVM stepping/breakpoint limitations.
  if [[ "${ACCEL}" == "auto" ]]; then
    for ((i=0; i<${#CMD[@]}; i++)); do
      if [[ "${CMD[$i]}" == "-accel" ]]; then
        CMD[$((i+1))]="tcg"
        break
      fi
    done
  fi
fi

if [[ "${WAIT_GDB}" -eq 1 ]]; then
  if [[ -z "${GDB_PORT}" ]]; then
    echo "--wait-gdb requires --gdb <port>" >&2
    exit 2
  fi

  CMD+=("-S")
fi

if [[ "${DAEMONIZE}" -eq 1 ]]; then
  CMD+=("-daemonize")
fi

CMD+=(
  "-machine" "${MACHINE}"
  "-cpu" "${CPU}"
  "-m" "${MEMORY}"
  "-smp" "${SMP}"
  "-serial" "mon:stdio"
  "-no-reboot"
  "-no-shutdown"
)

if [[ "${NO_GRAPHIC}" -eq 1 ]]; then
  CMD+=("-nographic")
fi

case "${LOAD_MODE}" in
  kernel)
    CMD+=("-kernel" "${BIN_PATH}")
    ;;
  drive)
    CMD+=("-drive" "format=raw,file=${BIN_PATH}")
    ;;
  *)
    echo "Unsupported --load-mode: ${LOAD_MODE}. Use kernel|drive." >&2
    exit 2
    ;;
esac

if [[ ${#EXTRA_ARGS[@]} -gt 0 ]]; then
  CMD+=("${EXTRA_ARGS[@]}")
fi

echo "Board : ${BOARD_NAME}"
echo "BIN   : ${BIN_PATH}"
if [[ -n "${ELF_PATH}" ]]; then
  echo "ELF   : ${ELF_PATH}"
fi
echo "QEMU  : ${QEMU_BIN}"
echo "Mode  : ${LOAD_MODE}"
if [[ -n "${GDB_PORT}" ]]; then
  echo "GDB   : tcp::${GDB_PORT}"
fi
echo "Cmd   : ${CMD[*]}"

if [[ "${DRY_RUN}" -eq 1 ]]; then
  exit 0
fi

exec "${CMD[@]}"
