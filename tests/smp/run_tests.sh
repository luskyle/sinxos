#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf -- "${tmp}"' EXIT
ulimit -c 0

cc="${CC:-cc}"
source="${root}/kernel/arch/arm64/qemu/qemu_raspi4b_smp.c"
common=(
  -std=c11 -Wall -Wextra -Werror -g
  -fsanitize=address,undefined -fno-omit-frame-pointer
  -I"${root}/tests/smp/include" -I"${root}"
  -I"${root}/kernel/arch/arm64/qemu"
)

expect_assert_failure()
{
  python3 - "$1" "$2" <<'PY'
import subprocess
import sys

with open(sys.argv[2], "wb") as log:
    result = subprocess.run([sys.argv[1]], stdout=log, stderr=subprocess.STDOUT)
sys.exit(1 if result.returncode == 0 else 0)
PY
}

"${cc}" "${common[@]}" \
  "${source}" "${root}/tests/smp/test_qemu_raspi4b_smp.c" \
  -o "${tmp}/smp-test"
"${tmp}/smp-test"

sed 's/base + offset/base + offset * 2u/' "${source}" \
  >"${tmp}/wrong-offset.c"
if cmp -s "${source}" "${tmp}/wrong-offset.c"; then
  printf 'Slot-offset reverse control was not generated.\n' >&2
  exit 1
fi
"${cc}" "${common[@]}" \
  "${tmp}/wrong-offset.c" "${root}/tests/smp/test_qemu_raspi4b_smp.c" \
  -o "${tmp}/wrong-offset"
if ! expect_assert_failure "${tmp}/wrong-offset" \
     "${tmp}/wrong-offset.log"; then
  printf 'Wrong spin-table slot offset was not rejected.\n' >&2
  exit 1
fi

sed 's/cpu >= configured_cpus/cpu > configured_cpus/' "${source}" \
  >"${tmp}/wrong-configuration.c"
if cmp -s "${source}" "${tmp}/wrong-configuration.c"; then
  printf 'Configuration-bound reverse control was not generated.\n' >&2
  exit 1
fi
"${cc}" "${common[@]}" \
  "${tmp}/wrong-configuration.c" \
  "${root}/tests/smp/test_qemu_raspi4b_smp.c" \
  -o "${tmp}/wrong-configuration"
if ! expect_assert_failure "${tmp}/wrong-configuration" \
     "${tmp}/wrong-configuration.log"; then
  printf 'Out-of-configuration CPU was not rejected.\n' >&2
  exit 1
fi

printf 'Raspberry Pi 4B spin-table host tests passed.\n'
