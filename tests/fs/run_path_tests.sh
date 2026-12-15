#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_BIN="$(mktemp "${ROOT_DIR}/tests/fs/.test_path.XXXXXX")"
trap 'rm -f -- "${TEST_BIN}"' EXIT

cd "${ROOT_DIR}"
for variant in plain softlinks; do
  options=()
  if [[ "${variant}" == softlinks ]]; then
    options+=(-DCONFIG_PSEUDOFS_SOFTLINKS=1)
  fi
  cc -std=c11 -Wall -Wextra -Werror \
    -DCONFIG_ARCH_X86_64=1 -DCONFIG_ARCH_INTEL64=1 \
    -DCONFIG_NFILE_DESCRIPTORS_PER_BLOCK=8 -DCONFIG_MM_KERNEL_HEAP=1 \
    -DCONFIG_STREAM_OUT_BUFFER_SIZE=128 \
    -DCONFIG_STREAM_HEXDUMP_BUFFER_SIZE=64 \
    -DCONFIG_STREAM_BASE64_BUFFER_SIZE=128 \
    "${options[@]}" -I. \
    tests/fs/test_path.c libs/fs/inode/fs_inodepath.c \
    libs/fs/inode/fs_inodefind.c libs/libc/stdlib/lib_realpath.c \
    -o "${TEST_BIN}"
  if ! "${TEST_BIN}"; then
    printf 'VFS path host tests failed: %s\n' "${variant}" >&2
    exit 1
  fi
done
printf 'VFS path host tests passed.\n'
