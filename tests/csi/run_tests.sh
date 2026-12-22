#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp /tmp/rpivid-csi-resources-test.XXXXXX)"
fixture="$(mktemp /tmp/rpivid-csi-fixture.XXXXXX)"
trap 'rm -f -- "${binary}" "${fixture}"' EXIT

if [[ ${SINXOS_DTINFO_LIBFDT_DIR+x} ]]; then
  libfdt="${SINXOS_DTINFO_LIBFDT_DIR}"
elif [[ -f "${root}/libs/libc/fdt/dtc/libfdt/fdt.c" ]]; then
  libfdt="${root}/libs/libc/fdt/dtc/libfdt"
else
  libfdt="${root}/_build/raspi4b-cli/_deps/dtc-src/libfdt"
fi
for file in "${libfdt}/libfdt.h" "${libfdt}/fdt.c"; do
  if [[ ! -f "${file}" ]]; then
    printf 'Missing libfdt source: %s\n' "${file}" >&2
    exit 2
  fi
done

dtc -q -Wno-unit_address_vs_reg -Wno-simple_bus_reg -I dts -O dtb \
  -o "${fixture}" "${root}/tests/csi/fixture.dts"
gcc -std=c11 -D_GNU_SOURCE -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}" -I"${root}/tests/genet/include" -I"${libfdt}" \
  "${root}/tests/csi/test_csi_dsi_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_csi_dsi_resources.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" "${libfdt}/fdt_strerror.c" \
  "${libfdt}/fdt_empty_tree.c" "${libfdt}/fdt_addresses.c" \
  "${libfdt}/fdt_overlay.c" "${libfdt}/fdt_check.c" \
  -o "${binary}"

base_dtb="${1:-${root}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb}"
if [[ -f "${base_dtb}" ]]; then
  "${binary}" "${fixture}" "${base_dtb}"
else
  "${binary}" "${fixture}"
fi

echo "CSI/DSI resource validation tests passed."
