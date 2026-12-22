#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf -- "${tmp}"' EXIT
ulimit -c 0

cc="${CC:-cc}"
common=(
  -std=c11 -Wall -Wextra -Werror -g
  -fsanitize=address,undefined -fno-omit-frame-pointer
  -I"${root}/tests/pmu/include" -I"${root}"
  -I"${root}/drivers/gpu" -I"${root}/bsp/arm64/raspi4b/src"
)

expect_assert_failure()
{
  python3 - "$@" <<'PY'
import subprocess
import sys

with open(sys.argv[-1], "wb") as log:
    result = subprocess.run(sys.argv[1:-1], stdout=log,
                            stderr=subprocess.STDOUT)
sys.exit(1 if result.returncode == 0 else 0)
PY
}

"${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d.c" \
  "${root}/drivers/gpu/bcm2711_v3d.c" -o "${tmp}/v3d-core"
"${tmp}/v3d-core"

"${cc}" "${common[@]}" "${root}/tests/gpu/test_raspi4b_v3d.c" \
  "${root}/drivers/gpu/bcm2711_v3d.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_v3d.c" \
  -o "${tmp}/v3d-probe"
"${tmp}/v3d-probe"

python3 - "${root}/drivers/gpu/bcm2711_v3d.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "accept-wrong-version": (
        "if (result.technology_version != BCM2711_V3D_TECH_VERSION)",
        "if (false)",
    ),
    "accept-invalid-core": (
        "if (result.cores != 1 || !result.has_mmu ||",
        "if (false ||",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, name
    (out / f"{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in accept-wrong-version accept-invalid-core; do
  "${cc}" "${common[@]}" "${root}/tests/gpu/test_bcm2711_v3d.c" \
    "${tmp}/${mutation}.c" -o "${tmp}/${mutation}"
  if ! expect_assert_failure "${tmp}/${mutation}" \
       "${tmp}/${mutation}.log"; then
    printf 'V3D identity reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/bsp/arm64/raspi4b/src/raspi4b_v3d.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "skip-power-recheck": (
        "ret = v3d_power_snapshot(ops, context, &local.power_on_after);",
        "ret = 0;\n  local.power_on_after = true;",
    ),
    "skip-clock-recheck": (
        "ret = v3d_clock_snapshot(ops, context,\n"
        "                           &local.clock_enabled_after);",
        "ret = 0;\n  local.clock_enabled_after = true;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, name
    (out / f"{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in skip-power-recheck skip-clock-recheck; do
  "${cc}" "${common[@]}" "${root}/tests/gpu/test_raspi4b_v3d.c" \
    "${root}/drivers/gpu/bcm2711_v3d.c" "${tmp}/${mutation}.c" \
    -o "${tmp}/${mutation}"
  if ! expect_assert_failure "${tmp}/${mutation}" \
       "${tmp}/${mutation}.log"; then
    printf 'V3D probe reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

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
dtc -q -I dts -O dtb -o "${tmp}/fixture.dtb" \
  "${root}/tests/gpu/v3d_fixture.dts"

fdt_common=(
  -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g
  -fsanitize=address,undefined -fno-omit-frame-pointer
  -I"${root}/tests/pmu/include" -I"${root}"
  -I"${root}/bsp/arm64/raspi4b/src" -I"${libfdt}"
)
fdt_support=(
  "${root}/libs/libc/fdt/dt_access.c"
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c"
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" "${libfdt}/fdt_strerror.c"
  "${libfdt}/fdt_empty_tree.c" "${libfdt}/fdt_addresses.c"
  "${libfdt}/fdt_overlay.c" "${libfdt}/fdt_check.c"
)
"${cc}" "${fdt_common[@]}" \
  "${root}/tests/gpu/test_raspi4b_v3d_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_v3d_resources.c" \
  "${fdt_support[@]}" -o "${tmp}/v3d-resources"
args=("${tmp}/fixture.dtb")
actual="${root}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb"
if [[ -f "${actual}" ]]; then
  args+=("${actual}")
fi
"${tmp}/v3d-resources" "${args[@]}"

python3 - "${root}/bsp/arm64/raspi4b/src/raspi4b_v3d_resources.c" \
  "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "accept-disabled-node": (
        "dtb_node_available_recursive(fdt, node) != 1",
        "dtb_node_available_recursive(fdt, node) < 0",
    ),
    "ignore-spec-cell": (
        "v3d_be32(property + 4) != cell",
        "(cell & 0u) != 0",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, name
    (out / f"{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in accept-disabled-node ignore-spec-cell; do
  "${cc}" "${fdt_common[@]}" \
    "${root}/tests/gpu/test_raspi4b_v3d_resources.c" \
    "${tmp}/${mutation}.c" "${fdt_support[@]}" \
    -o "${tmp}/${mutation}"
  if ! expect_assert_failure "${tmp}/${mutation}" "${args[@]}" \
       "${tmp}/${mutation}.log"; then
    printf 'V3D resource reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

printf 'BCM2711 V3D identification and Pi 4B resource host tests passed.\n'
