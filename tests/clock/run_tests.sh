#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
cprman_binary="$(mktemp)"
gate_binary="$(mktemp)"
aux_gate_binary="$(mktemp)"
dvp_binary="$(mktemp)"
firmware_binary="$(mktemp)"
session_binary="$(mktemp)"
state_binary="$(mktemp)"
cpu_frequency_binary="$(mktemp)"
board_binary="$(mktemp)"
observe_binary="$(mktemp)"
pcm_binary="$(mktemp)"
lease_binary="$(mktemp)"
group_binary="$(mktemp)"
dsi_clock_binary="$(mktemp)"
fixture="$(mktemp)"
state_dir="$(mktemp -d)"
trap 'rm -f -- "${cprman_binary}" "${gate_binary}" "${aux_gate_binary}" "${firmware_binary}" "${session_binary}" "${state_binary}" "${cpu_frequency_binary}" "${board_binary}" "${observe_binary}" "${pcm_binary}" "${lease_binary}" "${group_binary}" "${dsi_clock_binary}" "${dvp_binary}" "${fixture}"; rm -rf -- "${state_dir}"' EXIT

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_cprman.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${cprman_binary}"
"${cprman_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_cprman_gate.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${gate_binary}"
"${gate_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_aux_gate.c" \
  "${root}/drivers/clock/bcm2835_aux_gate.c" -o "${aux_gate_binary}"
"${aux_gate_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_bcm2711_dvp.c" \
  "${root}/drivers/clock/bcm2711_dvp.c" -o "${dvp_binary}"
"${dvp_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_cprman_pcm.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${pcm_binary}"
"${pcm_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_cprman_lease.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${lease_binary}"
"${lease_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/clock" \
  "${root}/tests/clock/test_cprman_group.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${group_binary}"
"${group_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_cprman_dsi_clock.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${dsi_clock_binary}"
"${dsi_clock_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/clock/test_firmware_clock.c" \
  "${root}/drivers/clock/firmware_clock.c" \
  "${root}/drivers/reset/firmware_reset.c" -o "${firmware_binary}"
"${firmware_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/clock" \
  "${root}/tests/clock/test_firmware_clock_session.c" \
  "${root}/drivers/clock/firmware_clock.c" -o "${session_binary}"
"${session_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/clock" \
  "${root}/tests/clock/test_firmware_clock_state.c" \
  "${root}/drivers/clock/firmware_clock.c" -o "${state_binary}"
"${state_binary}"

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

python3 - "${root}" "${state_dir}" <<'PY'
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1])
out = Path(sys.argv[2])
source = (root / 'drivers/clock/bcm2711_cprman.c').read_text()
mutations = {
    'omit-group-reservation': (
        'group->controller->reservation = group;',
        'group->controller->reservation = NULL;',
    ),
    'skip-group-failure-rollback': (
        'ret = clock_group_release(group);\n'
        '          return ret < 0 ? ret : failure;',
        'ret = failure;\n'
        '          return ret;',
    ),
    'keep-group-reservation-after-release': (
        'group->controller->reservation = NULL;\n'
        '  group->fault = false;',
        '(void)group->controller;\n'
        '  group->fault = false;',
    ),
    'allow-nested-group-acquire': (
        'if (group->controller->reservation != NULL)\n'
        '    {\n'
        '      return group->controller->reservation == group && group->fault ?\n'
        '             -EUCLEAN : -EBUSY;\n'
        '    }',
        'if (false)\n'
        '    {\n'
        '      return -EBUSY;\n'
        '    }',
    ),
}
for name, (old, new) in mutations.items():
    if source.count(old) != 1:
        raise SystemExit(f'missing CPRMAN group mutation anchor: {name}')
    mutated = out / f'cprman-group-{name}.c'
    binary = out / f'cprman-group-{name}'
    mutated.write_text(source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/clock'),
            str(root / 'tests/clock/test_cprman_group.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'CPRMAN group mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'CPRMAN group mutation was not rejected: {name}')
print(f'CPRMAN group reverse controls rejected: {len(mutations)}')
PY

python3 - "${root}" "${state_dir}" <<'PY'
from pathlib import Path
import subprocess
import sys

root = Path(sys.argv[1])
out = Path(sys.argv[2])
source = (root / 'drivers/clock/bcm2711_cprman.c').read_text()
mutations = {
    'ignore-plld-parent-drift': (
        'if (ret < 0 || parent != clock->parent_hz)',
        'if (ret < 0)',
    ),
    'retune-enabled-dsi-channel': (
        'if ((channel & A2W_PLL_CHANNEL_DISABLE) == 0u)',
        'if (false)',
    ),
    'omit-plld-dsi-load-pulse': (
        'ret = gate_write(controller, CM_PLLD, cm | load, 0u);',
        'ret = gate_write(controller, CM_PLLD, cm | (load & 0u), 0u);',
    ),
    'keep-reservation-after-dsi-release': (
        'controller->reservation = NULL;\n  clock->leased = false;',
        '(void)controller;\n  clock->leased = false;',
    ),
    'accept-running-dsi-cm-clock': (
        '(pixel_ctl & (CM_ENABLE | CM_BUSY | CM_KILL)) != 0u',
        'false',
    ),
    'ignore-dsi-escape-rate-range': (
        'if (ret == 0 &&\n'
        '          (escape_hz < escape_minimum_hz ||\n'
        '           escape_hz > escape_maximum_hz))',
        'if (false)',
    ),
    'ignore-dsi-cm-release-drift': (
        'if (ret == 0 &&\n'
        '          (((ctl ^ programmed_ctl) & ~CM_STATUS) != 0u ||\n'
        '           div != programmed_div))',
        'if (false && ret == 0 &&\n'
        '          (((ctl ^ programmed_ctl) & ~CM_STATUS) != 0u ||\n'
        '           div != programmed_div))',
    ),
    'skip-dsi-cm-release': (
        'if (clock->cm_leased)\n'
        '    {\n'
        '      int ret = dsi_cm_restore(clock, true);',
        'if (false && clock->cm_leased)\n'
        '    {\n'
        '      int ret = dsi_cm_restore(clock, true);',
    ),
}
for name, (old, new) in mutations.items():
    if source.count(old) != 1:
        raise SystemExit(f'missing PLLD DSI mutation anchor: {name}')
    mutated = out / f'cprman-dsi-{name}.c'
    binary = out / f'cprman-dsi-{name}'
    mutated.write_text(source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/clock'),
            str(root / 'tests/clock/test_cprman_dsi_clock.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'PLLD DSI mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'PLLD DSI mutation was not rejected: {name}')
print(f'PLLD DSI clock reverse controls rejected: {len(mutations)}')
PY

python3 - "${root}/drivers/clock/firmware_clock.c" "${state_dir}" <<'PY'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
out = Path(sys.argv[2])
mutations = {
    "accept-nonexistent-clock": (
        "if ((state & 2u) != 0)",
        "if (false)",
    ),
    "omit-set-confirmation": (
        "ret = firmware_clock_get_state(clock, clock_id, &observed);",
        "ret = 0;\n  observed = enabled;",
    ),
    "skip-session-drift-check": (
        "if (ret == 0 && observed != session->current_enabled)\n"
        "    {\n"
        "      ret = -EUCLEAN;\n"
        "    }\n"
        "  if (ret == 0 && observed != enabled)",
        "if (false)\n"
        "    {\n"
        "      ret = -EUCLEAN;\n"
        "    }\n"
        "  if (ret == 0 && observed != enabled)",
    ),
    "ignore-restore-drift": (
        "if (ret == 0 && !recover && observed != session->current_enabled)\n"
        "    {\n"
        "      ret = -EUCLEAN;\n"
        "    }\n"
        "  if (ret == 0 && observed != session->original_enabled)",
        "if (ret == 0 && recover && !recover &&\n"
        "      observed != session->current_enabled)\n"
        "    {\n"
        "      ret = -EUCLEAN;\n"
        "    }\n"
        "  if (ret == 0 && observed != session->original_enabled)",
    ),
    "ignore-set-state-mismatch": (
        "if (((reported & 1u) != 0) != enabled)",
        "if (false)",
    ),
    "release-without-restore": (
        "if (ret == 0 && observed != session->original_enabled)\n"
        "    {\n"
        "      ret = firmware_clock_set_state(&clock, clock_id,\n"
        "                                     session->original_enabled, &observed);",
        "if (false)\n"
        "    {\n"
        "      ret = firmware_clock_set_state(&clock, clock_id,\n"
        "                                     session->original_enabled, &observed);",
    ),
}
for name, (old, new) in mutations.items():
    assert source.count(old) == 1, (name, source.count(old))
    (out / f"{name}.c").write_text(source.replace(old, new, 1))
PY
for mutation in accept-nonexistent-clock omit-set-confirmation \
  skip-session-drift-check ignore-restore-drift ignore-set-state-mismatch \
  release-without-restore; do
  gcc -std=c11 -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/clock" \
    "${root}/tests/clock/test_firmware_clock_state.c" \
    "${state_dir}/${mutation}.c" \
    -o "${state_dir}/${mutation}"
  if ! expect_assert_failure "${state_dir}/${mutation}" \
       "${state_dir}/${mutation}.log"; then
    printf 'Firmware clock state reverse control was not rejected: %s\n' \
      "${mutation}" >&2
    exit 1
  fi
done

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/clock" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/clock/test_cpu_frequency.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_cpu_frequency.c" \
  "${root}/drivers/clock/firmware_clock.c" -o "${cpu_frequency_binary}"
"${cpu_frequency_binary}"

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
dtc -I dts -O dtb -o "${fixture}" "${root}/tests/firmware/fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/clock/test_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_clock.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" \
  "${root}/drivers/clock/firmware_clock.c" \
  "${root}/drivers/reset/firmware_reset.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${board_binary}"
"${board_binary}" "${fixture}"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/clock/test_bsc_observe.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_clock.c" \
  "${root}/drivers/clock/firmware_clock.c" \
  "${root}/drivers/reset/firmware_reset.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${observe_binary}"
"${observe_binary}" "${fixture}"
