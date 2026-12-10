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
  -smp 1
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
timeout "${TIMEOUT_SECONDS}s" "${QEMU_BIN}" "${QEMU_ARGS[@]}" \
  </dev/null >"${LOG_FILE}" 2>&1
QEMU_STATUS=$?
set -e

cat "${LOG_FILE}"
if grep -Fq 'sinxos-rpi4b>' "${LOG_FILE}"; then
  printf '\nCLI prompt observed; Raspberry Pi 4B QEMU smoke test passed.\n'
  exit 0
fi

printf '\nCLI prompt was not observed (QEMU exit status: %s).\n' \
  "${QEMU_STATUS}" >&2
exit 1
