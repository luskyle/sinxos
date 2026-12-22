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
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}/drivers/media"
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

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid.c" \
  "${root}/drivers/media/bcm2711_rpivid.c" -o "${tmp}/rpivid-core"
"${tmp}/rpivid-core"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_device.c" \
  "${root}/drivers/media/bcm2711_rpivid_device.c" \
  -o "${tmp}/rpivid-device"
"${tmp}/rpivid-device"

"${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_irq.c" \
  "${root}/drivers/media/bcm2711_rpivid_irq.c" \
  -o "${tmp}/rpivid-irq"
"${tmp}/rpivid-irq"

"${cc}" "${common[@]}" "${root}/tests/media/test_raspi4b_rpivid.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_rpivid.c" \
  "${root}/drivers/media/bcm2711_rpivid.c" \
  -o "${tmp}/rpivid-board"
"${tmp}/rpivid-board"

python3 - "${root}/drivers/media/bcm2711_rpivid.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "accept-all-ones-version": (
        "if (local.version == UINT32_MAX)",
        "if (false)",
    ),
    "drop-active2-status": (
        "(local.ictrl & RPIVID_ICTRL_ACTIVE2_STS) != 0;",
        "false;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in accept-all-ones-version drop-active2-status; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid.c" \
    "${tmp}/rpivid-${mutation}.c" -o "${tmp}/rpivid-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-${mutation}" \
       "${tmp}/rpivid-${mutation}.log"; then
    printf 'RPiVid reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_irq.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "omit-mask-before-gic": (
        "  ret = rpivid_irq_quiesce(session);\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = rpivid_irq_enable_active(session);\n"
        "    }",
        "  ret = rpivid_irq_enable_active(session);",
    ),
    "omit-clear-on-handler": (
        "  ret = rpivid_irq_write(session, value & ~RPIVID_ICTRL_RESERVED_ZERO);",
        "  ret = 0;",
    ),
    "clear-preserved-config": (
        "value & ~RPIVID_ICTRL_RESERVED_ZERO);",
        "value & UINT32_C(0x22000077));",
    ),
    "omit-disable-before-clear": (
        "  ret = session->ops->disable(session->context, session->irq);\n"
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = rpivid_irq_quiesce(session);\n"
        "    }",
        "  ret = rpivid_irq_quiesce(session);",
    ),
    "ignore-spurious": (
        "  if (observed == 0)",
        "  if (false)",
    ),
    "skip-gic-enable": (
        "      ret = session->ops->enable(session->context, session->irq);",
        "      ret = 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) >= 1, (name, source.count(old))
    (out / f"rpivid-irq-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in omit-mask-before-gic omit-clear-on-handler \
  clear-preserved-config omit-disable-before-clear ignore-spurious \
  skip-gic-enable; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_irq.c" \
    "${tmp}/rpivid-irq-${mutation}.c" -o "${tmp}/rpivid-irq-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-irq-${mutation}" \
       "${tmp}/rpivid-irq-${mutation}.log"; then
    printf 'RPiVid IRQ reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/drivers/media/bcm2711_rpivid_device.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "skip-clock-enable": (
        "      ret = session->ops->clock_set(session->context, true);\n"
        "      if (ret == 0)\n"
        "        {\n"
        "          ret = rpivid_device_read_clock(session, &enabled);\n"
        "        }",
        "      ret = 0;\n"
        "      enabled = true;",
    ),
    "skip-restore-drift": (
        "if (ret == 0 && enabled != session->clock_current_enabled)",
        "if (false)",
    ),
    "drop-owner-on-set-failure": (
        "  if (ret < 0)\n"
        "    {\n"
        "      return rpivid_device_fault(session, ret);\n"
        "    }\n"
        "\n"
        "  session->started = true;",
        "  if (ret < 0)\n"
        "    {\n"
        "      session->clock_owned = false;\n"
        "      return rpivid_device_fault(session, ret);\n"
        "    }\n"
        "\n"
        "  session->started = true;",
    ),
    "skip-post-read-clock": (
        "  if (ret == 0)\n"
        "    {\n"
        "      ret = rpivid_device_read_clock(session, &enabled);\n"
        "      if (ret == 0 && !enabled)\n"
        "        {\n"
        "          ret = -EUCLEAN;\n"
        "        }\n"
        "    }",
        "",
    ),
    "omit-clock-restore": (
        "      ret = session->ops->clock_restore(session->context);",
        "      ret = 0;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-device-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in skip-clock-enable skip-restore-drift drop-owner-on-set-failure \
  skip-post-read-clock omit-clock-restore; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_bcm2711_rpivid_device.c" \
    "${tmp}/rpivid-device-${mutation}.c" -o "${tmp}/rpivid-device-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-device-${mutation}" \
       "${tmp}/rpivid-device-${mutation}.log"; then
    printf 'RPiVid device reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

python3 - "${root}/bsp/arm64/raspi4b/src/raspi4b_rpivid.c" "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "skip-post-clock-check": (
        "ret = rpivid_clock_snapshot(ops, context, &local.clock_enabled_after);",
        "ret = 0;\n  local.clock_enabled_after = true;",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-board-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in skip-post-clock-check; do
  "${cc}" "${common[@]}" "${root}/tests/media/test_raspi4b_rpivid.c" \
    "${tmp}/rpivid-board-${mutation}.c" \
    "${root}/drivers/media/bcm2711_rpivid.c" \
    -o "${tmp}/rpivid-board-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-board-${mutation}" \
       "${tmp}/rpivid-board-${mutation}.log"; then
    printf 'RPiVid board reverse control was not rejected: %s\n' \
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
dtc -Wno-unit_address_vs_reg -Wno-simple_bus_reg -I dts -O dtb \
  -o "${tmp}/rpivid-fixture.dtb" "${root}/tests/media/rpivid_fixture.dts"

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
  "${root}/tests/media/test_raspi4b_rpivid_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_rpivid_resources.c" \
  "${fdt_support[@]}" -o "${tmp}/rpivid-resources"
args=("${tmp}/rpivid-fixture.dtb")
actual="${root}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb"
if [[ -f "${actual}" ]]; then
  args+=("${actual}")
fi
"${tmp}/rpivid-resources" "${args[@]}"

python3 - "${root}/bsp/arm64/raspi4b/src/raspi4b_rpivid_resources.c" \
  "${tmp}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "accept-disabled-node": (
        "dtb_node_available_recursive(fdt, node) != 1)",
        "dtb_node_available_recursive(fdt, node) < 0)",
    ),
    "ignore-clock-cell": (
        "rpivid_be32(property + 4) != RASPI4B_RPIVID_CLOCK_ID)",
        "rpivid_be32(property + 4) == UINT32_MAX)",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"rpivid-resources-{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in accept-disabled-node ignore-clock-cell; do
  "${cc}" "${fdt_common[@]}" \
    "${root}/tests/media/test_raspi4b_rpivid_resources.c" \
    "${tmp}/rpivid-resources-${mutation}.c" "${fdt_support[@]}" \
    -o "${tmp}/rpivid-resources-${mutation}"
  if ! expect_assert_failure "${tmp}/rpivid-resources-${mutation}" \
       "${args[@]}" "${tmp}/rpivid-resources-${mutation}.log"; then
    printf 'RPiVid resource reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

printf 'BCM2711 RPiVid HEVC identification, clock/IRQ transaction and resource host tests passed.\n'
