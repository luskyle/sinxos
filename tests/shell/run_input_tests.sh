#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_BIN="$(mktemp "${ROOT_DIR}/tests/shell/.test_input.XXXXXX")"
trap 'rm -f -- "${TEST_BIN}"' EXIT

cd "${ROOT_DIR}"
TMPDIR="${ROOT_DIR}/tests/shell" cc -std=c11 -Wall -Wextra -Werror \
  -DCONFIG_ARCH_X86_64=1 -DCONFIG_ARCH_INTEL64=1 \
  -I. -Ilibs/shell \
  tests/shell/test_input.c \
  libs/shell/shell.c \
  libs/shell/shell_history.c \
  libs/shell/shell_line_edit.c \
  libs/shell/shell_io.c \
  -o "${TEST_BIN}"

if ! "${TEST_BIN}"; then
  printf 'Shell input host tests failed.\n' >&2
  exit 1
fi
printf 'Shell input host tests passed.\n'
