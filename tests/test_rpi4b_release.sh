#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
DEBUG="${ROOT_DIR}/_build/raspi4b-qemu-cli"
RELEASE="${ROOT_DIR}/_build/raspi4b-qemu-cli-release"
LOG="$(mktemp)"
DTB="$(mktemp)"
trap 'rm -f -- "${LOG}" "${DTB}"' EXIT

for tool in dtc stat; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    printf 'Missing release test tool: %s\n' "${tool}" >&2
    exit 127
  fi
done

for path in "${DEBUG}/sinxos-rpi4b.img" "${RELEASE}/sinxos-rpi4b.img" \
  "${RELEASE}/sinxos-init" "${RELEASE}/CMakeCache.txt"; do
  if [[ ! -f "${path}" ]]; then
    printf 'Missing release comparison input: %s\n' "${path}" >&2
    printf 'Build --qemu and --qemu --release first.\n' >&2
    exit 2
  fi
done

debug_size="$(stat -c %s "${DEBUG}/sinxos-rpi4b.img")"
release_size="$(stat -c %s "${RELEASE}/sinxos-rpi4b.img")"
if ! grep -Fxq 'CMAKE_BUILD_TYPE:STRING=MinSizeRel' "${RELEASE}/CMakeCache.txt" ||
   ! grep -Fxq 'SINXOS_DEBUG_LIBS:BOOL=OFF' "${RELEASE}/CMakeCache.txt" ||
   [[ "${release_size}" -le 0 || "${release_size}" -ge "${debug_size}" ]]; then
  printf 'Release profile or image size check failed: debug=%s release=%s\n' \
    "${debug_size}" "${release_size}" >&2
  exit 1
fi

dtc -I dts -O dtb -o "${DTB}" "${ROOT_DIR}/tests/dtinfo/fixture.dts"
for image in sinxos-init sinxos-rpi4b.img; do
  if ! "${ROOT_DIR}/scripts/run_rpi4b_cli.sh" \
       --kernel "${RELEASE}/${image}" --dtb "${DTB}" --smoke >"${LOG}" 2>&1; then
    cat "${LOG}"
    printf 'Release image CLI test failed: %s\n' "${image}" >&2
    exit 1
  fi
done

printf 'RELEASETEST PASS debug_bytes=%s release_bytes=%s saved_bytes=%s\n' \
  "${debug_size}" "${release_size}" "$((debug_size - release_size))"
