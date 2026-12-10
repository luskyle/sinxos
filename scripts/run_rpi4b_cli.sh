#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${ROOT_DIR}/_build/raspi4b-cli/sinxos-init"
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"
SMOKE=0
TIMEOUT_SECONDS=35

usage() {
  cat <<'EOF'
Usage:
  ./scripts/run_rpi4b_cli.sh [--kernel <ELF>] [--qemu <path>] [--smoke]

Options:
  --kernel <path>    ARM64 kernel ELF (default: _build/raspi4b-cli/sinxos-init)
  --qemu <path>      QEMU executable (default: qemu-system-aarch64)
  --smoke            Run to the CLI prompt and exit successfully when observed
  --timeout <secs>   Smoke-test timeout (default: 35)
  -h, --help         Show this help
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --kernel) KERNEL="$2"; shift 2 ;;
    --qemu) QEMU_BIN="$2"; shift 2 ;;
    --smoke) SMOKE=1; shift ;;
    --timeout) TIMEOUT_SECONDS="$2"; shift 2 ;;
    -h|--help) usage; exit 0 ;;
    *) printf 'Unknown option: %s\n' "$1" >&2; usage >&2; exit 2 ;;
  esac
done

if [[ ! -f "${KERNEL}" ]]; then
  printf 'Kernel ELF not found: %s\nRun ./scripts/build_rpi4b_cli.sh first.\n' "${KERNEL}" >&2
  exit 2
fi

if ! command -v "${QEMU_BIN}" >/dev/null 2>&1; then
  printf 'QEMU executable not found: %s\n' "${QEMU_BIN}" >&2
  exit 127
fi

if ! "${QEMU_BIN}" -machine help 2>&1 | grep -q 'raspi4b'; then
  printf 'This QEMU build does not provide the raspi4b machine.\n' >&2
  exit 2
fi

QEMU_ARGS=(
  -machine raspi4b
  -kernel "${KERNEL}"
  -smp 4
  -display none
  -serial stdio
  -monitor none
  -no-reboot
)

if [[ "${SMOKE}" -eq 0 ]]; then
  exec "${QEMU_BIN}" "${QEMU_ARGS[@]}"
fi

LOG_FILE="$(mktemp)"
trap 'rm -f "${LOG_FILE}"' EXIT
set +e
{
  sleep 2
  printf 'uptime\r'
  sleep 1
  printf 'uptime\r'
  sleep 0.2
  printf 'pwd\r'
  sleep 0.2
  printf 'ls\r'
  sleep 0.2
  printf 'mkdir /work\r'
  sleep 0.2
  printf 'cd /work\r'
  sleep 0.2
  printf 'pwd\r'
  sleep 0.2
  printf 'touch note.txt\r'
  sleep 0.2
  printf 'cp note.txt copied.txt\r'
  sleep 0.2
  printf 'mv copied.txt moved.txt\r'
  sleep 0.2
  printf 'ls\r'
  sleep 0.2
  printf 'cat note.txt\r'
  sleep 0.2
  printf 'cat moved.txt\r'
  sleep 0.2
  printf 'basename /work/moved.txt\r'
  sleep 0.2
  printf 'basename /work/moved.txt .txt\r'
  sleep 0.2
  printf 'basename /\r'
  sleep 0.2
  printf 'dirname /work/moved.txt\r'
  sleep 0.2
  printf 'dirname file\r'
  sleep 0.2
  printf 'rm note.txt\r'
  sleep 0.2
  printf 'cat note.txt\r'
  sleep 0.2
  printf 'rm moved.txt\r'
  sleep 0.2
  printf 'rm -f absent.txt\r'
  sleep 0.2
  printf 'mkdir /empty\r'
  sleep 0.2
  printf 'rmdir /empty\r'
  sleep 0.2
  printf 'mkdir /empty\r'
  sleep 0.2
  printf 'rmdir /empty\r'
  sleep 0.2
  printf 'cd /\r'
  sleep 0.2
  printf 'cat /missing\r'
  sleep 0.2
  printf 'help\r'
  sleep 0.2
  printf 'version\r'
  sleep 0.2
  printf 'uname\r'
  sleep 0.2
  printf 'meminfo\r'
  sleep 0.2
  printf 'echo "shell smoke"\r'
  sleep 0.2
  printf 'exit\r'
} | timeout "${TIMEOUT_SECONDS}s" "${QEMU_BIN}" "${QEMU_ARGS[@]}" \
  >"${LOG_FILE}" 2>&1
QEMU_STATUS=$?
set -e

cat "${LOG_FILE}"
for expected in \
  'sinxos-rpi4b>' \
  'Available commands:' \
  'SinxOS shell' \
  'System:  sinxos' \
  'Uptime: ' \
  'note.txt' \
  'moved.txt' \
  'basename /work/moved.txt' \
  'dirname /work/moved.txt' \
  'basename /work/moved.txt .txt' \
  'dirname file' \
  'cat: note.txt: No such file or directory' \
  'cat: /missing:' \
  'Heap total: ' \
  'shell smoke' \
  'Shell stopped.'
do
  if ! grep -Fq "${expected}" "${LOG_FILE}"; then
    printf '\nShell smoke test did not observe expected output: %s\n' \
      "${expected}" >&2
    printf 'QEMU exit status: %s\n' "${QEMU_STATUS}" >&2
    exit 1
  fi
done

for unexpected in \
  'mkdir:' \
  'touch:' \
  'ls:' \
  'cp:' \
  'mv:' \
  'rm:' \
  'rmdir:' \
  'basename:' \
  'dirname:'
do
  if grep -Fq "${unexpected}" "${LOG_FILE}"; then
    printf '\nShell smoke test observed an unexpected command error: %s\n' \
      "${unexpected}" >&2
    exit 1
  fi
done

if ! grep -Fq $'\r\nnote.txt\r\n' "${LOG_FILE}"; then
  printf '\nShell smoke test did not list the created file.\n' >&2
  exit 1
fi
if ! grep -Fq $'\r\nmoved.txt\r\n' "${LOG_FILE}"; then
  printf '\nShell smoke test did not list the renamed file.\n' >&2
  exit 1
fi
if ! grep -Fq $'\r\nwork\r\n' "${LOG_FILE}" ||
   ! grep -Fq $'\r\n.\r\n' "${LOG_FILE}"; then
  printf '\nShell smoke test did not validate path utility output.\n' >&2
  exit 1
fi

mapfile -t UPTIME_VALUES < <(
  grep -Eo 'Uptime: [0-9]+ ms' "${LOG_FILE}" | grep -Eo '[0-9]+'
)
if [[ "${#UPTIME_VALUES[@]}" -lt 2 ]] ||
   (( UPTIME_VALUES[1] <= UPTIME_VALUES[0] )); then
  printf '\nUptime did not advance between readings.\n' >&2
  exit 1
fi

if ! grep -Fq $'\r\n/\r\n' "${LOG_FILE}" ||
   ! grep -Fq $'\r\n/work\r\n' "${LOG_FILE}"; then
  printf '\nShell pwd/cd smoke test did not report /work.\n' >&2
  exit 1
fi

printf '\nRaspberry Pi 4B QEMU shell smoke test passed.\n'
