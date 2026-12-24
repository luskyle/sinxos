#!/usr/bin/env bash
# Negative-control test for tests/test_arm64_stack_frame.sh: a fake objdump
# that reports a large stack frame must be rejected; a small one must pass.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf -- "${WORK}"' EXIT

mkdir -p "${WORK}/build"
: > "${WORK}/build/sinxos-init"

cat > "${WORK}/objdump-large" <<'SH'
#!/usr/bin/env bash
cat <<'OUT'
0000000000000000 <bad_selftest>:
   0:   d288060c        mov     x12, #0x4030
   4:   cb2c63ff        sub     sp, sp, x12
OUT
SH
cat > "${WORK}/objdump-small" <<'SH'
#!/usr/bin/env bash
cat <<'OUT'
0000000000000000 <ok_selftest>:
   0:   d10083ff        sub     sp, sp, #0x20
OUT
SH
chmod +x "${WORK}/objdump-large" "${WORK}/objdump-small"

if OBJDUMP="${WORK}/objdump-large" \
   bash "${ROOT_DIR}/tests/test_arm64_stack_frame.sh" "${WORK}/build" \
   >"${WORK}/large.log" 2>&1; then
  printf 'Large stack frame was not rejected.\n' >&2
  cat "${WORK}/large.log" >&2
  exit 1
fi
grep -Fq 'stack frame too large' "${WORK}/large.log"

if ! OBJDUMP="${WORK}/objdump-small" \
     bash "${ROOT_DIR}/tests/test_arm64_stack_frame.sh" "${WORK}/build" \
     >"${WORK}/small.log" 2>&1; then
  printf 'Small stack frame was incorrectly rejected.\n' >&2
  cat "${WORK}/small.log" >&2
  exit 1
fi
printf 'ARM64 stack-frame guard negative control passed.\n'
