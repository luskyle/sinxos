#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "$0")/../.." && pwd)"
TEST_BIN="$(mktemp "${ROOT_DIR}/tests/sched/.test_ticks.XXXXXX")"
trap 'rm -f -- "${TEST_BIN}"' EXIT
cd "${ROOT_DIR}"
for variant in fast fast64 hook cpuload; do
  options=()
  if [[ "${variant}" == hook ]]; then
    options+=(-DCONFIG_SYSTEMTICK_HOOK=1 -DTEST_SINGLE_TICKS=1)
  elif [[ "${variant}" == fast64 ]]; then
    options+=(-DCONFIG_SYSTEM_TIME64=1 -DCONFIG_HAVE_LONG_LONG=1)
  elif [[ "${variant}" == cpuload ]]; then
    options+=(-UCONFIG_SCHED_CPULOAD_NONE -DTEST_SINGLE_TICKS=1)
  fi
  cc -std=c11 -Wall -Wextra -Werror \
    -DCONFIG_ARCH_X86_64=1 -DCONFIG_ARCH_INTEL64=1 \
    -DCONFIG_RR_INTERVAL=0 -DCONFIG_SCHED_CPULOAD_NONE=1 \
    -DCONFIG_NFILE_DESCRIPTORS_PER_BLOCK=8 \
    -DCONFIG_LIBC_MAX_EXITFUNS=0 \
    -DCONFIG_STREAM_OUT_BUFFER_SIZE=128 \
    -DCONFIG_STREAM_HEXDUMP_BUFFER_SIZE=64 \
    -DCONFIG_STREAM_BASE64_BUFFER_SIZE=128 \
    "${options[@]}" -I. tests/sched/test_ticks.c -o "${TEST_BIN}"
  "${TEST_BIN}"
done
