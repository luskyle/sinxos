#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
KERNEL="${ROOT_DIR}/_build/raspi4b-qemu-cli/sinxos-init"
DEFAULT_DTB="${ROOT_DIR}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb"
DTB=""
if [[ -f "${DEFAULT_DTB}" ]]; then
  DTB="${DEFAULT_DTB}"
fi
QEMU_BIN="${QEMU_BIN:-qemu-system-aarch64}"
SMOKE=0
TIMEOUT_SECONDS=35
DTB_LOAD_ADDRESS=0x3ff00000

usage() {
  cat <<'EOF'
Usage:
  ./scripts/run_rpi4b_cli.sh [--kernel <image>] [--dtb <file>] [--qemu <path>] [--smoke]

Options:
  --kernel <path>    ARM64 ELF or raw kernel image (default: _build/raspi4b-qemu-cli/sinxos-init)
  --dtb <path>       Device tree blob (defaults to the local Pi 4B DTB if present)
  --qemu <path>      QEMU executable (default: qemu-system-aarch64)
  --smoke            Run to the CLI prompt and exit successfully when observed
  --timeout <secs>   Smoke-test timeout (default: 35)
  -h, --help         Show this help
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --kernel) KERNEL="$2"; shift 2 ;;
    --dtb) DTB="$2"; shift 2 ;;
    --qemu) QEMU_BIN="$2"; shift 2 ;;
    --smoke) SMOKE=1; shift ;;
    --timeout) TIMEOUT_SECONDS="$2"; shift 2 ;;
    -h|--help) usage; exit 0 ;;
    *) printf 'Unknown option: %s\n' "$1" >&2; usage >&2; exit 2 ;;
  esac
done

if [[ ! -f "${KERNEL}" ]]; then
  printf 'Kernel image not found: %s\nRun ./scripts/build_rpi4b_cli.sh --qemu first.\n' "${KERNEL}" >&2
  exit 2
fi

if [[ -n "${DTB}" && ! -f "${DTB}" ]]; then
  printf 'Device tree blob not found: %s\n' "${DTB}" >&2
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

MACHINE="raspi4b"
if [[ -n "${DTB}" ]]; then
  DTB="$(cd "$(dirname "${DTB}")" && pwd)/$(basename "${DTB}")"
  MACHINE="raspi4b,dtb=${DTB}"
fi

QEMU_ARGS=(
  -machine "${MACHINE}"
  -kernel "${KERNEL}"
  -smp 4
  -display none
  -serial stdio
  -monitor none
  -no-reboot
)
if [[ -n "${DTB}" ]]; then
  QEMU_ARGS+=(-device "loader,file=${DTB},addr=${DTB_LOAD_ADDRESS}")
fi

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
  printf 'ls /dev\r'
  sleep 0.2
  printf 'cat /dev/missing\r'
  sleep 0.2
  printf 'mkdir /device\r'
  sleep 0.2
  printf 'touch /device/file\r'
  sleep 0.2
  printf 'ls /device\r'
  sleep 0.2
  printf 'mkdir /treetest\r'
  sleep 0.2
  printf 'touch /treetest/top\r'
  sleep 0.2
  printf 'mkdir /treetest/empty\r'
  sleep 0.2
  printf 'mkdir /treetest/branch\r'
  sleep 0.2
  printf 'touch /treetest/branch/leaf\r'
  sleep 0.2
  printf 'mkdir /treetest/branch/subdir\r'
  sleep 0.2
  printf 'touch /treetest/.hidden\r'
  sleep 0.2
  printf 'tree /treetest\r'
  sleep 0.2
  printf 'tree /treetest/\r'
  sleep 0.2
  printf 'tree /treetest/empty\r'
  sleep 0.2
  printf 'tree /dev\r'
  sleep 0.2
  printf 'tree /missing-tree\r'
  sleep 0.2
  printf 'tree /treetest/top\r'
  sleep 0.2
  printf 'tree /treetest extra\r'
  sleep 0.2
  printf 'help tree\r'
  sleep 0.2
  printf 'mkdir /work\r'
  sleep 0.2
  printf 'cd /work\r'
  sleep 0.2
  printf 'tree\r'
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
  printf 'dtinfo --summary\r'
  sleep 1
  printf 'dtinfo /no-such-node\r'
  sleep 0.2
  printf 'help dtinfo\r'
  sleep 0.2
  printf 'echo "shell smoke"\r'
  sleep 0.2
  printf 'help cp\r'
  sleep 0.2
  printf 'cp --help\r'
  sleep 0.2
  printf 'exit\r'
  sleep 0.2
  printf 'echo shell-stays-active\r'
  sleep 0.2
  printf 'mkdir /history-first\r'
  sleep 0.2
  printf 'mkdir /history-second\r'
  sleep 0.2
  printf '\033[A\033[A\033[B\r'
  sleep 0.2
  printf 'echo history-draft'
  sleep 0.2
  printf '\033[A\033[B\r'
  sleep 0.2
  printf 'echo ac\033[Db\r'
  sleep 0.2
  printf 'echo abXy\033[D\033[D\033[3~\r'
  sleep 0.2
  printf 'echo abZq\033[D\177\r'
  sleep 0.2
  printf 'echo ab\033[D\033[Cc\r'
  sleep 0.2
  printf 'echo a\033[H\033[Fe\r'
  sleep 0.2
  printf 'echo b\001\005c\r'
  sleep 0.2
  printf 'cat /dev/console\r'
  sleep 0.2
  printf 'console-vfs-read-ok'
  sleep 0.2
} | timeout "${TIMEOUT_SECONDS}s" "${QEMU_BIN}" "${QEMU_ARGS[@]}" \
  >"${LOG_FILE}" 2>&1
QEMU_STATUS=$?
set -e

cat "${LOG_FILE}"
if [[ "${QEMU_STATUS}" -ne 124 ]]; then
  printf '\nQEMU smoke test exited unexpectedly with status %s.\n' \
    "${QEMU_STATUS}" >&2
  exit 1
fi

for expected in \
  'sinxos-rpi4b>' \
  'Available commands:' \
  '  help      List commands or show detailed command help' \
  '  version   Show the SinxOS shell banner' \
  "Use 'help COMMAND' or 'COMMAND --help' for details." \
  'Command: cp' \
  '  Usage:       cp [--] SOURCE DESTINATION' \
  '  Details:     Copy one non-directory file' \
  '               the destination contents if it exists. Directory copies,' \
  'SinxOS shell' \
  'System:  sinxos' \
  'Uptime: ' \
  'note.txt' \
  'cat: /dev/missing: No such file or directory' \
  'moved.txt' \
  'basename /work/moved.txt' \
  'dirname /work/moved.txt' \
  'basename /work/moved.txt .txt' \
  'dirname file' \
  'cat: note.txt: No such file or directory' \
  'cat: /missing:' \
  'Heap total: ' \
  'Command: dtinfo' \
  'shell smoke' \
  'Unknown command: exit.' \
  'shell-stays-active' \
  'mkdir: /history-second: File exists' \
  'history-draft'
do
  if ! grep -Fq "${expected}" "${LOG_FILE}"; then
    printf '\nShell smoke test did not observe expected output: %s\n' \
      "${expected}" >&2
    printf 'QEMU exit status: %s\n' "${QEMU_STATUS}" >&2
    exit 1
  fi
done

SMOKE_OUTPUT="$(<"${LOG_FILE}")"
if [[ "${SMOKE_OUTPUT}" != *$'sinxos-rpi4b> tree\r\n.\r\n\r\n0 directories, 0 files\r\nsinxos-rpi4b> pwd\r\n/work\r\n'* ]]; then
  printf '\nShell smoke test did not verify tree in the working directory.\n' >&2
  exit 1
fi

if [[ -n "${DTB}" ]] && ! grep -Fq 'DTB: registered (' "${LOG_FILE}"; then
  printf '\nQEMU smoke test did not observe a registered DTB.\n' >&2
  exit 1
fi
if [[ -n "${DTB}" ]]; then
  if ! grep -Fq 'console: PL011 DTB address ' "${LOG_FILE}"; then
    printf '\nQEMU smoke test did not observe DTB console selection.\n' >&2
    exit 1
  fi
  for expected in \
    'Device tree (describes supplied DTB, not detected hardware)' \
    'CPU nodes: ' \
    'Memory (root address space):' \
    'dtinfo: FDT_ERR_NOTFOUND'
  do
    if ! grep -Fq "${expected}" "${LOG_FILE}"; then
      printf '\nDevice tree smoke test did not observe: %s\n' "${expected}" >&2
      exit 1
    fi
  done
elif ! grep -Fq 'dtinfo: no DTB registered' "${LOG_FILE}"; then
  printf '\nDevice tree smoke test did not report the missing DTB.\n' >&2
  exit 1
fi

for unexpected in \
  'touch:' \
  'ls:' \
  'cp:' \
  'mv:' \
  'rm:' \
  'rmdir:' \
  'basename:' \
  'dirname:'
do
  if grep -Eq "^(\\r)?${unexpected}" "${LOG_FILE}"; then
    printf '\nShell smoke test observed an unexpected command error: %s\n' \
      "${unexpected}" >&2
    exit 1
  fi
done

mkdir_error_count="$(grep -Ec '^(\\r)?mkdir:' "${LOG_FILE}" || true)"
if [[ "${mkdir_error_count}" -ne 1 ]] ||
   ! grep -Fq 'mkdir: /history-second: File exists' "${LOG_FILE}"; then
  printf '\nShell smoke test did not replay the selected history command.\n' >&2
  exit 1
fi

if [[ "${SMOKE_OUTPUT}" != *$'\r\nnote.txt\r\n'* ]]; then
  printf '\nShell smoke test did not list the created file.\n' >&2
  exit 1
fi
tree_contents=$'|-- branch\r\n|   |-- subdir\r\n|   `-- leaf\r\n|-- empty\r\n`-- top\r\n\r\n3 directories, 2 files\r\n'
if [[ "${SMOKE_OUTPUT}" != *$'tree /treetest\r\n/treetest\r\n'"${tree_contents}"* ]] ||
   [[ "${SMOKE_OUTPUT}" != *$'tree /treetest/\r\n/treetest/\r\n'"${tree_contents}"* ]] ||
   [[ "${SMOKE_OUTPUT}" != *$'tree /treetest/empty\r\n/treetest/empty\r\n\r\n0 directories, 0 files\r\n'* ]] ||
   [[ "${SMOKE_OUTPUT}" != *$'tree /dev\r\n/dev\r\n`-- console\r\n\r\n0 directories, 1 file\r\n'* ]] ||
   [[ "${SMOKE_OUTPUT}" != *$'tree\r\n.\r\n\r\n0 directories, 0 files\r\n'* ]]; then
  printf '\nShell tree test did not produce the expected directory hierarchy.\n' >&2
  exit 1
fi
for expected in \
  'tree: /missing-tree: No such file or directory' \
  'tree: /treetest/top: Not a directory' \
  'Usage: tree [DIRECTORY]' \
  'Command: tree'
do
  if ! grep -Fq "${expected}" "${LOG_FILE}"; then
    printf '\nShell tree test did not observe: %s\n' "${expected}" >&2
    exit 1
  fi
done
if [[ "${SMOKE_OUTPUT}" != *$'\r\ndev\r\n'* ]] ||
   [[ "${SMOKE_OUTPUT}" != *$'\r\nconsole\r\n'* ]] ||
   [[ "${SMOKE_OUTPUT}" != *$'\r\nfile\r\n'* ]]; then
  printf '\nShell smoke test did not list /dev/console or the /device file.\n' >&2
  exit 1
fi
if [[ "${SMOKE_OUTPUT}" != *$'cat /dev/console\r\nconsole-vfs-read-ok'* ]]; then
  printf '\nShell smoke test did not read from a second console open.\n' >&2
  exit 1
fi
if [[ "${SMOKE_OUTPUT}" != *$'\r\nmoved.txt\r\n'* ]]; then
  printf '\nShell smoke test did not list the renamed file.\n' >&2
  exit 1
fi
if [[ "${SMOKE_OUTPUT}" != *$'sinxos-rpi4b> basename /work/moved.txt\r\nmoved.txt\r\n'* ]] ||
   [[ "${SMOKE_OUTPUT}" != *$'sinxos-rpi4b> basename /work/moved.txt .txt\r\nmoved\r\n'* ]] ||
   [[ "${SMOKE_OUTPUT}" != *$'sinxos-rpi4b> basename /\r\n/\r\n'* ]] ||
   [[ "${SMOKE_OUTPUT}" != *$'sinxos-rpi4b> dirname /work/moved.txt\r\n/work\r\n'* ]] ||
   [[ "${SMOKE_OUTPUT}" != *$'sinxos-rpi4b> dirname file\r\n.\r\n'* ]]; then
  printf '\nShell smoke test did not validate path utility output.\n' >&2
  exit 1
fi
if [[ "${SMOKE_OUTPUT}" != *$'\r\nhistory-draft\r\n'* ]]; then
  printf '\nShell smoke test did not restore the edited command-line draft.\n' >&2
  exit 1
fi
for edited_output in abc aby abq ae bc; do
  if [[ "${SMOKE_OUTPUT}" != *$'\r\n'"${edited_output}"$'\r\n'* ]]; then
    printf '\nShell smoke test did not observe line editing output: %s\n' \
      "${edited_output}" >&2
    exit 1
  fi
done

mapfile -t UPTIME_VALUES < <(
  grep -Eo 'Uptime: [0-9]+ ms' "${LOG_FILE}" | grep -Eo '[0-9]+'
)
if [[ "${#UPTIME_VALUES[@]}" -lt 2 ]] ||
   (( UPTIME_VALUES[1] <= UPTIME_VALUES[0] )); then
  printf '\nUptime did not advance between readings.\n' >&2
  exit 1
fi

if [[ "${SMOKE_OUTPUT}" != *$'\r\n/\r\n'* ]] ||
   [[ "${SMOKE_OUTPUT}" != *$'\r\n/work\r\n'* ]]; then
  printf '\nShell pwd/cd smoke test did not report /work.\n' >&2
  exit 1
fi

printf '\nRaspberry Pi 4B QEMU shell smoke test passed.\n'
