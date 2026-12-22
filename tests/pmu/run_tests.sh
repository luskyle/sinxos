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
  -I"${root}/drivers/perf"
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

"${cc}" "${common[@]}" \
  "${root}/tests/pmu/test_armv8_pmu.c" \
  "${root}/drivers/perf/armv8_pmu.c" -o "${tmp}/pmu-test"
"${tmp}/pmu-test"

sed 's/pmu->saved_pmcr | PMU_PMCR_E/PMU_PMCR_E/' \
  "${root}/drivers/perf/armv8_pmu.c" >"${tmp}/lost-pmcr.c"
if cmp -s "${root}/drivers/perf/armv8_pmu.c" "${tmp}/lost-pmcr.c"; then
  printf 'PMCR preservation reverse control was not generated.\n' >&2
  exit 1
fi
"${cc}" "${common[@]}" "${root}/tests/pmu/test_armv8_pmu.c" \
  "${tmp}/lost-pmcr.c" -o "${tmp}/lost-pmcr"
if ! expect_assert_failure "${tmp}/lost-pmcr" "${tmp}/lost-pmcr.log"; then
  printf 'Lost PMCR state was not rejected.\n' >&2
  exit 1
fi

python3 - "${root}/drivers/perf/armv8_pmu.c" "${tmp}/lost-counter.c" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
old = ("  ret = pmu->ops->write(pmu->context, "
       "ARMV8_PMU_REG_PMCCNTR,\n"
       "                        pmu->saved_pmccntr);")
new = ("  ret = pmu->ops->write(pmu->context, "
       "ARMV8_PMU_REG_PMCCNTR, 0);")
assert old in source
Path(sys.argv[2]).write_text(source.replace(old, new, 1))
PY
if cmp -s "${root}/drivers/perf/armv8_pmu.c" "${tmp}/lost-counter.c"; then
  printf 'Counter restore reverse control was not generated.\n' >&2
  exit 1
fi
"${cc}" "${common[@]}" "${root}/tests/pmu/test_armv8_pmu.c" \
  "${tmp}/lost-counter.c" -o "${tmp}/lost-counter"
if ! expect_assert_failure "${tmp}/lost-counter" \
     "${tmp}/lost-counter.log"; then
  printf 'Lost cycle counter was not rejected.\n' >&2
  exit 1
fi

python3 - "${root}/drivers/perf/armv8_pmu.c" "${tmp}/lost-event.c" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
old = ("  ret = pmu->ops->write(pmu->context, "
       "ARMV8_PMU_REG_PMXEVTYPER,\n"
       "                        pmu->saved_pmxevtyper);")
new = ("  ret = pmu->ops->write(pmu->context, "
       "ARMV8_PMU_REG_PMXEVTYPER, 0);")
assert old in source
Path(sys.argv[2]).write_text(source.replace(old, new, 1))
PY
if cmp -s "${root}/drivers/perf/armv8_pmu.c" "${tmp}/lost-event.c"; then
  printf 'Event type restore reverse control was not generated.\n' >&2
  exit 1
fi
"${cc}" "${common[@]}" "${root}/tests/pmu/test_armv8_pmu.c" \
  "${tmp}/lost-event.c" -o "${tmp}/lost-event"
if ! expect_assert_failure "${tmp}/lost-event" "${tmp}/lost-event.log"; then
  printf 'Lost event type was not rejected.\n' >&2
  exit 1
fi

sed 's/if (pmu->saved_overflow)/if (false)/' \
  "${root}/drivers/perf/armv8_pmu.c" >"${tmp}/lost-overflow.c"
if cmp -s "${root}/drivers/perf/armv8_pmu.c" "${tmp}/lost-overflow.c"; then
  printf 'Overflow restore reverse control was not generated.\n' >&2
  exit 1
fi
"${cc}" "${common[@]}" "${root}/tests/pmu/test_armv8_pmu.c" \
  "${tmp}/lost-overflow.c" -o "${tmp}/lost-overflow"
if ! expect_assert_failure "${tmp}/lost-overflow" \
     "${tmp}/lost-overflow.log"; then
  printf 'Lost overflow state was not rejected.\n' >&2
  exit 1
fi

python3 - "${root}/drivers/perf/armv8_pmu.c" "${tmp}/wrong-pmceid1.c" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
old = "(UINT64_C(1) << (event - 32u))"
new = "(UINT64_C(1) << (event - 64u))"
assert old in source
Path(sys.argv[2]).write_text(source.replace(old, new, 1))
PY
if cmp -s "${root}/drivers/perf/armv8_pmu.c" "${tmp}/wrong-pmceid1.c"; then
  printf 'PMCEID1 mapping reverse control was not generated.\n' >&2
  exit 1
fi
"${cc}" "${common[@]}" "${root}/tests/pmu/test_armv8_pmu.c" \
  "${tmp}/wrong-pmceid1.c" -o "${tmp}/wrong-pmceid1"
if ! expect_assert_failure "${tmp}/wrong-pmceid1" \
     "${tmp}/wrong-pmceid1.log"; then
  printf 'Wrong PMCEID1 mapping was not rejected.\n' >&2
  exit 1
fi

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
dtc -I dts -O dtb -o "${tmp}/fixture.dtb" \
  "${root}/tests/pmu/fixture.dts"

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
  "${root}/tests/pmu/test_raspi4b_pmu.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pmu.c" \
  "${fdt_support[@]}" -o "${tmp}/pmu-dtb-test"
args=("${tmp}/fixture.dtb")
actual="${root}/_build/raspi4b-cli/sd-root/bcm2711-rpi-4-b.dtb"
if [[ -f "${actual}" ]]; then
  args+=("${actual}")
fi
"${tmp}/pmu-dtb-test" "${args[@]}"

sed 's/interrupt != RASPI4B_PMU_INTERRUPT_BASE + i/interrupt != 0/' \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pmu.c" \
  >"${tmp}/wrong-irq.c"
if cmp -s "${root}/bsp/arm64/raspi4b/src/raspi4b_pmu.c" \
          "${tmp}/wrong-irq.c"; then
  printf 'Interrupt validation reverse control was not generated.\n' >&2
  exit 1
fi
"${cc}" "${fdt_common[@]}" "${root}/tests/pmu/test_raspi4b_pmu.c" \
  "${tmp}/wrong-irq.c" "${fdt_support[@]}" -o "${tmp}/wrong-irq"
if ! expect_assert_failure "${tmp}/wrong-irq" "${args[@]}" \
     "${tmp}/wrong-irq.log"; then
  printf 'Wrong PMU interrupt mapping was not rejected.\n' >&2
  exit 1
fi

printf 'ARMv8 PMU and Raspberry Pi 4B DTB host tests passed.\n'
