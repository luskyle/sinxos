#!/usr/bin/env bash
# Reject ARM64 functions whose stack frame is large enough to overflow the
# small fixed-size init task stack (CONFIG_INIT_STACKSIZE=8192 by default).
# A 16 KiB frame in raspi4b_rpivid_command_selftest silently overflowed the
# 8 KiB init stack on Pi 4B hardware; this check makes that class of bug
# a build-time failure.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${1:-${ROOT_DIR}/_build/raspi4b-cli}"
MAX_BYTES="${2:-6144}"
OBJDUMP="${OBJDUMP:-aarch64-none-elf-objdump}"
ELF="${BUILD_DIR}/sinxos-init"

if ! command -v "${OBJDUMP}" >/dev/null 2>&1; then
  printf 'Missing objdump: %s\n' "${OBJDUMP}" >&2
  exit 127
fi
if [[ ! -f "${ELF}" ]]; then
  printf 'Missing image: %s\n' "${ELF}" >&2
  exit 2
fi
if ! [[ "${MAX_BYTES}" =~ ^[0-9]+$ ]] || (( MAX_BYTES < 64 )); then
  printf 'MAX_BYTES must be an integer >= 64: %s\n' "${MAX_BYTES}" >&2
  exit 2
fi

"${OBJDUMP}" -d "${ELF}" | python3 -c '
import re, sys
limit = int(sys.argv[1])
name = None
pending = None
bad = False
frames = {}
calls = {}
current = None
for line in sys.stdin:
    m = re.match(r"^[0-9a-f]+ <(.+)>:", line)
    if m:
        name = m.group(1)
        current = name
        frames.setdefault(name, 0)
        calls.setdefault(name, set())
        pending = None
        continue
    if current is not None:
        m = re.search(r"\bbl\s+[0-9a-f]+\s+<([^>]+)>", line)
        if m:
            calls[current].add(m.group(1))
    m = re.search(r"mov\s+x\d+,\s+#0x([0-9a-f]+)", line)
    if m:
        pending = int(m.group(1), 16)
        continue
    m = re.search(r"sub\s+sp,\s+sp,\s+#0x([0-9a-f]+)", line)
    if m:
        frame = int(m.group(1), 16)
        pending = None
    else:
        m = re.search(r"sub\s+sp,\s+sp,\s+x\d+", line)
        if not m or pending is None:
            pending = None
            continue
        frame = pending
        pending = None
    if frame > limit:
        print("stack frame too large: %s: %d bytes (limit %d)" %
              (name, frame, limit), file=sys.stderr)
        bad = True
    if current is not None:
        frames[current] = max(frames.get(current, 0), frame)
limit_path = int(sys.argv[2])
memo = {}
def longest_path(function, visiting):
    if function in memo:
        return memo[function]
    frame = frames.get(function, 0)
    best = (frame, [function])
    if function not in visiting:
        for callee in calls.get(function, ()):
            if callee not in frames:
                continue
            depth, path = longest_path(callee, visiting | {function})
            if frame + depth > best[0]:
                best = (frame + depth, [function] + path)
    memo[function] = best
    return best
for root in ("sinxos_shell_main", "main"):
    if root not in frames:
        continue
    depth, path = longest_path(root, frozenset())
    if depth > limit_path:
        print("stack call path too deep: %s: %d bytes (limit %d): %s" %
              (root, depth, limit_path, " -> ".join(path)),
              file=sys.stderr)
        bad = True
sys.exit(1 if bad else 0)
' "${MAX_BYTES}" "${STACK_PATH_MAX_BYTES:-7680}"
printf 'ARM64 stack-frame limit verified (%d bytes max): %s\n' \
  "${MAX_BYTES}" "${BUILD_DIR}"
