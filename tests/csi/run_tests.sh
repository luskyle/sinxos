#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp /tmp/rpivid-csi-resources-test.XXXXXX)"
fixture="$(mktemp /tmp/rpivid-csi-fixture.XXXXXX)"
unicam_binary="$(mktemp /tmp/rpivid-unicam-core-test.XXXXXX)"
mutation_dir="$(mktemp -d /tmp/rpivid-unicam-mutations.XXXXXX)"
trap 'rm -f -- "${binary}" "${fixture}" "${unicam_binary}"; rm -rf -- "${mutation_dir}"' EXIT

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

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}" -I"${root}/tests/pmu/include" \
  -I"${root}/drivers/media" "${root}/tests/csi/test_bcm2835_unicam.c" \
  "${root}/drivers/media/bcm2835_unicam.c" -o "${unicam_binary}"
"${unicam_binary}"

python3 - "${root}" "${mutation_dir}" <<'PY'
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1])
out = Path(sys.argv[2])
source = (root / "drivers/media/bcm2835_unicam.c").read_text()
mutations = {
    "ignore-gate-verify": (
        "return (ctrl & UNICAM_GATE_MASK) == expected_gate ? 0 : -EUCLEAN;",
        "return 0;",
    ),
    "allow-excess-lanes": (
        "c->data_lanes > session->maximum_lanes",
        "false",
    ),
    "ignore-overflow": (
        "return (status & UNICAM_STA_OVERFLOW) != 0 ? -ENOSPC : -EIO;",
        "return -EIO;",
    ),
    "drop-misc-preserve": (
        "misc = (session->programmed[SNAP_MISC] & ~UNICAM_MISC_FLAGS) |\n"
        "             UNICAM_MISC_FLAGS;",
        "misc = UNICAM_MISC_FLAGS;",
    ),
    "skip-start-drift": (
        "ret = unicam_matching(session, session->original);\n"
        "  if (ret < 0)",
        "ret = 0;\n  if (ret < 0)",
    ),
}
for name, (old, new) in mutations.items():
    if old not in source:
        raise SystemExit(f"missing mutation anchor: {name}")
    mutated = out / f"{name}.c"
    binary = out / name
    mutated.write_text(source.replace(old, new, 1))
    compile_result = subprocess.run(
        [
            "gcc", "-std=c11", "-I", str(root),
            "-I", str(root / "tests/pmu/include"),
            "-I", str(root / "drivers/media"),
            str(root / "tests/csi/test_bcm2835_unicam.c"),
            str(mutated), "-o", str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if compile_result.returncode != 0:
        sys.stdout.buffer.write(compile_result.stdout)
        raise SystemExit(f"mutation compile failed: {name}")
    run_result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if run_result.returncode == 0:
        raise SystemExit(f"mutation was not rejected: {name}")
print(f"Unicam reverse controls rejected: {len(mutations)}")
PY

echo "CSI/DSI resource validation tests passed."
