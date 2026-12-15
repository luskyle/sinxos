#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_BIN="$(mktemp "${ROOT_DIR}/tests/fs/.test_identity.XXXXXX")"
trap 'rm -f -- "${TEST_BIN}"' EXIT

cd "${ROOT_DIR}"
for variant in mounted noref pseudofs; do
  options=()
  if [[ "${variant}" != noref ]]; then
    options+=(-DCONFIG_FS_REFCOUNT=1)
  fi
  if [[ "${variant}" == pseudofs ]]; then
    options+=(-DCONFIG_DISABLE_MOUNTPOINT=1)
  fi
  cc -std=c11 -Wall -Wextra -Werror \
    -DCONFIG_ARCH_X86_64=1 -DCONFIG_ARCH_INTEL64=1 \
    -DCONFIG_NFILE_DESCRIPTORS_PER_BLOCK=8 \
    "${options[@]}" -I. \
    tests/fs/test_samefile.c libs/fs/vfs/fs_samefile.c -o "${TEST_BIN}"
  if ! "${TEST_BIN}"; then
    printf 'VFS file identity tests failed: %s\n' "${variant}" >&2
    exit 1
  fi
done
printf 'VFS file identity host tests passed.\n'
