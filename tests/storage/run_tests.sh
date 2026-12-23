#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
block_binary="$(mktemp)"
sd_shell_binary="$(mktemp)"
trap 'rm -f -- "${binary}" "${block_binary}" "${sd_shell_binary}"' EXIT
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

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/sd/shell_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/sd/test_sd_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_sd_shell.c" \
  -o "${sd_shell_binary}"
"${sd_shell_binary}"

for write in 0 1; do
  options=()
  if [[ "${write}" == 1 ]]; then
    options+=(-DCONFIG_RASPI4B_SD_WRITE)
  fi
  gcc -std=c11 "${options[@]}" -g -Wall -Wextra -Werror \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I"${root}/tests/sd/shell_include" \
    -I"${root}/tests/genet/include" -I"${root}" \
    -I"${root}/bsp/arm64/raspi4b/src" \
    "${root}/tests/sd/test_sd_shell.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_sd_shell.c" \
    -o "${sd_shell_binary}"
  "${sd_shell_binary}"
done
