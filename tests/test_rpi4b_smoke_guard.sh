#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
WORK_DIR="$(mktemp -d)"
trap 'rm -f -- "${WORK_DIR}/qemu" "${WORK_DIR}/good.log" "${WORK_DIR}/bad.log"; rmdir -- "${WORK_DIR}"' EXIT

if ! "${ROOT_DIR}/scripts/run_rpi4b_cli.sh" --smoke >"${WORK_DIR}/good.log" 2>&1; then
  cat "${WORK_DIR}/good.log"
  exit 1
fi

cat >"${WORK_DIR}/qemu" <<'EOF'
#!/usr/bin/env bash
if [[ "$1" == -machine && "$2" == help ]]; then
  printf 'raspi4b\n'
  exit 0
fi

if [[ "${REPLAY_MODE}" == bad-tree ]]; then
  sed 's/|   `-- leaf/|   `-- incorrect/' "${REPLAY_LOG}"
  exit 124
fi

cat "${REPLAY_LOG}"
exit 7
EOF
chmod +x "${WORK_DIR}/qemu"

export REPLAY_LOG="${WORK_DIR}/good.log"
for REPLAY_MODE in bad-tree bad-exit; do
  export REPLAY_MODE
  if "${ROOT_DIR}/scripts/run_rpi4b_cli.sh" --smoke --qemu "${WORK_DIR}/qemu" \
      >"${WORK_DIR}/bad.log" 2>&1; then
    printf 'Smoke test accepted injected failure: %s\n' "${REPLAY_MODE}" >&2
    exit 1
  fi

  if [[ "${REPLAY_MODE}" == bad-tree ]]; then
    expected='Shell tree test did not produce the expected directory hierarchy.'
  else
    expected='QEMU smoke test exited unexpectedly with status 7.'
  fi
  if ! grep -Fq "${expected}" "${WORK_DIR}/bad.log"; then
    cat "${WORK_DIR}/bad.log"
    printf 'Injected failure was not detected as expected: %s\n' \
      "${REPLAY_MODE}" >&2
    exit 1
  fi
done

printf 'Raspberry Pi 4B QEMU smoke guard tests passed.\n'
