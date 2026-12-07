#!/usr/bin/env bash
set -euo pipefail

# -----------------------------------------------------------------------------
# stop_qemu_sim.sh
#
# 脚本用途：
#   终止 QEMU 模拟进程，默认仅处理与当前项目目录相关的 QEMU 实例，
#   减少误杀其他项目或系统服务中 QEMU 进程的风险。
#
# 默认行为：
#   1) 扫描进程列表中的 qemu-system-* 进程。
#   2) 仅筛选命令行包含当前项目根目录路径的进程。
#   3) 使用 SIGTERM 发送结束信号。
#
# 常见用法：
#   ./stop_qemu_sim.sh
#   ./stop_qemu_sim.sh --dry-run
#   ./stop_qemu_sim.sh --signal KILL
#   ./stop_qemu_sim.sh --all
#   ./stop_qemu_sim.sh --pid 12345
# -----------------------------------------------------------------------------

ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
SIGNAL="TERM"
DRY_RUN=0
ALL_QEMU=0
TARGET_PID=""

usage() {
  cat <<'EOF'
Usage:
  ./stop_qemu_sim.sh [options]

Options:
  --pid <pid>         Stop a specific process id directly
  --signal <name>     Signal to send: TERM|KILL|INT|QUIT (default: TERM)
  --all               Stop all qemu-system-* processes (not only this project)
  --dry-run           Print matched process list and command only
  -h, --help          Show this help

Examples:
  ./stop_qemu_sim.sh
  ./stop_qemu_sim.sh --dry-run
  ./stop_qemu_sim.sh --signal KILL
  ./stop_qemu_sim.sh --all
  ./stop_qemu_sim.sh --pid 12345
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --pid)
      TARGET_PID="$2"
      shift 2
      ;;
    --signal)
      SIGNAL="$2"
      shift 2
      ;;
    --all)
      ALL_QEMU=1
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
    *)
      echo "Unknown argument: $1" >&2
      usage
      exit 2
      ;;
  esac
done

case "${SIGNAL}" in
  TERM|KILL|INT|QUIT)
    ;;
  *)
    echo "Unsupported signal: ${SIGNAL}" >&2
    echo "Allowed: TERM|KILL|INT|QUIT" >&2
    exit 2
    ;;
esac

kill_one() {
  local pid="$1"

  if ! kill -0 "${pid}" >/dev/null 2>&1; then
    echo "Skip pid ${pid}: process not running"
    return 0
  fi

  if [[ "${DRY_RUN}" -eq 1 ]]; then
    echo "[dry-run] kill -${SIGNAL} ${pid}"
    return 0
  fi

  kill "-${SIGNAL}" "${pid}"
  echo "Sent SIG${SIGNAL} to pid ${pid}"
}

if [[ -n "${TARGET_PID}" ]]; then
  if [[ ! "${TARGET_PID}" =~ ^[0-9]+$ ]]; then
    echo "Invalid --pid: ${TARGET_PID}" >&2
    exit 2
  fi

  kill_one "${TARGET_PID}"
  exit 0
fi

mapfile -t CANDIDATES < <(
  ps -eo pid=,args= | awk -v root="${ROOT_DIR}" -v all="${ALL_QEMU}" '
    {
      pid=$1
      $1=""
      cmd=substr($0,2)
      split(cmd, parts, /[[:space:]]+/)
      exe=parts[1]

      if (exe ~ /(^|\/)qemu-system-/) {
        if (all == "1") {
          print pid "\t" cmd
        } else if (index(cmd, root) > 0) {
          print pid "\t" cmd
        }
      }
    }
  '
)

if [[ ${#CANDIDATES[@]} -eq 0 ]]; then
  if [[ "${ALL_QEMU}" -eq 1 ]]; then
    echo "No qemu-system-* process found."
  else
    echo "No project-scoped qemu-system-* process found for: ${ROOT_DIR}"
    echo "Use --all to target all qemu-system-* processes."
  fi
  exit 0
fi

echo "Matched QEMU process(es):"
for row in "${CANDIDATES[@]}"; do
  pid="${row%%$'\t'*}"
  cmd="${row#*$'\t'}"
  echo "  PID=${pid} CMD=${cmd}"
done

for row in "${CANDIDATES[@]}"; do
  pid="${row%%$'\t'*}"
  kill_one "${pid}"
done
