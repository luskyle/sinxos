#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
block_binary="$(mktemp)"
trap 'rm -f -- "${binary}" "${block_binary}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/storage/test_scsi.c" \
  "${root}/drivers/storage/scsi.c" -o "${binary}"
"${binary}"

for large in 0 1; do
  for pseudofs in 0 1; do
    options=()
    if [[ "${large}" == 1 ]]; then options+=(-DTEST_FS_LARGEFILE); fi
    if [[ "${pseudofs}" == 1 ]]; then options+=(-DCONFIG_DISABLE_PSEUDOFS_OPERATIONS); fi
    gcc -std=c11 -Wall -Wextra -Werror -g \
      -fsanitize=address,undefined -fno-omit-frame-pointer \
      "${options[@]}" -I"${root}/tests/storage/include" \
      -I"${root}/tests/genet/include" -I"${root}" \
      "${root}/tests/storage/test_scsi_block.c" \
      "${root}/drivers/storage/scsi.c" \
      "${root}/drivers/storage/scsi_block.c" -o "${block_binary}"
    "${block_binary}"
  done
done
