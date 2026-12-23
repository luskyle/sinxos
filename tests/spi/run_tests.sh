#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
aux_binary="$(mktemp)"
aux_board_binary="$(mktemp)"
aux_bus_binary="$(mktemp)"
board_binary="$(mktemp)"
master_binary="$(mktemp)"
dev_binary="$(mktemp)"
node_binary="$(mktemp)"
boot_binary="$(mktemp)"
spi_shell_binary="$(mktemp)"
aux_node_binary="$(mktemp)"
bus_binary="$(mktemp)"
vpu_clock_binary="$(mktemp)"
bsp_board_binary="$(mktemp)"
aux_bsp_board_binary="$(mktemp)"
fixture="$(mktemp)"
aux_fixture="$(mktemp)"
trap 'rm -f -- "${binary}" "${aux_binary}" "${aux_board_binary}" "${aux_bus_binary}" "${board_binary}" "${master_binary}" "${dev_binary}" "${node_binary}" "${boot_binary}" "${spi_shell_binary}" "${aux_node_binary}" "${bus_binary}" "${vpu_clock_binary}" "${bsp_board_binary}" "${aux_bsp_board_binary}" "${fixture}" "${aux_fixture}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/spi/test_aux.c" \
  "${root}/drivers/spi/bcm2711_aux_spi.c" -o "${aux_binary}"
"${aux_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/spi/test_bcm2711_spi.c" \
  "${root}/drivers/spi/bcm2711_spi.c" -o "${binary}"
"${binary}"

for optional in 0 1; do
  options=()
  if [[ "${optional}" == 1 ]]; then
    options+=(-DCONFIG_SPI_DELAY_CONTROL -DCONFIG_SPI_HWFEATURES -DCONFIG_SPI_CMDDATA)
  fi
  gcc -std=c11 -D_DEFAULT_SOURCE -DCONFIG_SPI_EXCHANGE \
    "${options[@]}" -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I"${root}/tests/spi/include" -I"${root}/tests/i2c/include" \
    -I"${root}/tests/genet/include" -I"${root}" \
    "${root}/tests/spi/test_master.c" \
    "${root}/drivers/spi/bcm2711_spi_master.c" \
    "${root}/drivers/spi/bcm2711_spi.c" -o "${master_binary}"
  "${master_binary}"
done

python3 - "${root}" <<'PY'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source_path = root / 'drivers/spi/bcm2711_spi_master.c'
source = source_path.read_text()
compiler = [
    'gcc', '-std=c11', '-D_DEFAULT_SOURCE', '-DCONFIG_SPI_EXCHANGE',
    '-Wall', '-Wextra', '-Werror', '-g',
    '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
    '-I', str(root / 'tests/spi/include'),
    '-I', str(root / 'tests/i2c/include'),
    '-I', str(root / 'tests/genet/include'), '-I', str(root),
    '-I', str(root / 'drivers/spi'),
]
mutations = {
    'allow-group-internal-delay': (
        '      if (t->delay && !t->deselect) { return -ENOTSUP; }',
        '      if (false) { return -ENOTSUP; }',
    ),
    'skip-final-delay-wait': (
        '          ret = wait_after(m, began, p[end].transfer.delay);',
        '          (void)wait_after(m, began, 0u);',
    ),
    'ignore-wait-clock-rollback': (
        '      if (m->clock_fault || now < began)\n'
        '        {\n'
        '          return -EIO;\n'
        '        }\n'
        '      if (now - began >= m->timeout_us)',
        '      if (false)\n'
        '        {\n'
        '          return -EIO;\n'
        '        }\n'
        '      if (now - began >= m->timeout_us)',
    ),
    'treat-frozen-budget-exhaustion-as-success': (
        '      if (++polls > m->timeout_us)\n'
        '        {\n'
        '          return -ETIMEDOUT;\n'
        '        }',
        '      if (++polls > m->timeout_us)\n'
        '        {\n'
        '          return 0;\n'
        '        }',
    ),
    'skip-total-delay-preflight': (
        '          if (t->delay > m->timeout_us ||\n'
        '              delays > m->timeout_us - t->delay)\n'
        '            {\n'
        '              return -ETIMEDOUT;\n'
        '            }',
        '          if (false)\n'
        '            {\n'
        '              return -ETIMEDOUT;\n'
        '            }',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-spi-delay-mutation-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing SPI delay mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            compiler + [
                str(root / 'tests/spi/test_master.c'), str(changed),
                str(root / 'drivers/spi/bcm2711_spi.c'), '-o', str(binary),
            ],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'SPI delay mutation compile failed: {name}')
        try:
            result = subprocess.run(
                [str(binary)], stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL, timeout=10,
            )
        except subprocess.TimeoutExpired:
            raise SystemExit(f'SPI delay mutation timed out: {name}')
        if result.returncode == 0:
            raise SystemExit(f'SPI delay mutation not rejected: {name}')
print(f'SPI delay reverse controls rejected: {len(mutations)}')
PY

for optional in 0 1; do
  options=()
  if [[ "${optional}" == 1 ]]; then
    options+=(-DCONFIG_SPI_DELAY_CONTROL -DCONFIG_SPI_HWFEATURES -DCONFIG_SPI_CMDDATA)
  fi
  gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_SPI_EXCHANGE \
    -DCONFIG_SPI_DRIVER "${options[@]}" -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer -pthread \
    -I"${root}/tests/spi/dev_include" -I"${root}/tests/genet/include" \
    -I"${root}" \
    "${root}/tests/spi/test_spi_dev.c" \
    "${root}/drivers/spi/spi_dev.c" -o "${dev_binary}"
  "${dev_binary}"
done

python3 - "${root}" <<'PY'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source_path = root / 'drivers/spi/spi_dev.c'
source = source_path.read_text()
compiler = [
    'gcc', '-std=c11', '-D_POSIX_C_SOURCE=200809L',
    '-DCONFIG_SPI_EXCHANGE', '-DCONFIG_SPI_DRIVER',
    '-Wall', '-Wextra', '-Werror', '-g', '-pthread',
    '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
    '-I', str(root / 'tests/spi/dev_include'),
    '-I', str(root / 'tests/genet/include'), '-I', str(root),
]
mutations = {
    'reject-final-delay': (
        '      if (transfer->delay != 0 && !transfer->deselect)\n'
        '        {\n'
        '          return -ENOTSUP;\n'
        '        }',
        '      if (transfer->delay != 0)\n'
        '        {\n'
        '          return -ENOTSUP;\n'
        '        }',
    ),
    'accept-group-internal-delay': (
        '      if (transfer->delay != 0 && !transfer->deselect)\n'
        '        {\n'
        '          return -ENOTSUP;\n'
        '        }',
        '      if (false)\n'
        '        {\n'
        '          return -ENOTSUP;\n'
        '        }',
    ),
    'rewrite-final-delay-to-zero': (
        '      const struct spi_trans_s *transfer = &sequence->trans[i];\n'
        '      if (transfer->nwords == 0)\n',
        '      const struct spi_trans_s *transfer = &sequence->trans[i];\n'
        '      ((struct spi_trans_s *)sequence->trans)[i].delay = 0;\n'
        '      if (transfer->nwords == 0)\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-spi-dev-delay-mutation-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing SPI device delay mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            compiler + [
                str(root / 'tests/spi/test_spi_dev.c'), str(changed),
                '-o', str(binary),
            ],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'SPI device delay mutation compile failed: {name}')
        result = subprocess.run(
            [str(binary)], stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if result.returncode == 0:
            raise SystemExit(f'SPI device delay mutation not rejected: {name}')
print(f'SPI device delay reverse controls rejected: {len(mutations)}')
PY

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_SPI_EXCHANGE \
  -DCONFIG_SPI_DRIVER -DCONFIG_RASPI4B_SPI_BOARD \
  -Wall -Wextra -Werror -g -fsanitize=address,undefined \
  -fno-omit-frame-pointer -pthread \
  -I"${root}/tests/spi/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}" \
  "${root}/tests/spi/test_spi_node.c" "${root}/drivers/spi/spi_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_spi_node.c" -o "${node_binary}"
"${node_binary}"

gcc -std=c11 -DCONFIG_SPI_EXCHANGE -DCONFIG_SPI_DRIVER \
  -DCONFIG_RASPI4B_SPI_BOARD -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/spi/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}" \
  "${root}/tests/spi/test_spi_boot.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_spi_boot.c" -o "${boot_binary}"
"${boot_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/spi/shell_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/spi/test_spi_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_spi_shell.c" \
  -o "${spi_shell_binary}"
"${spi_shell_binary}"

python3 - "${root}" "${spi_shell_binary}.mutations" <<'PY'
import subprocess
import sys
from pathlib import Path

root = Path(sys.argv[1])
out = Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
source = (root / 'bsp/arm64/raspi4b/src/raspi4b_spi_shell.c').read_text()
mutations = {
    'accept-dedicated-spi2-as-normal': (
        '  return bus <= 6u && bus != 2u;',
        '  return bus <= 6u;',
    ),
    'accept-spi-chip-select-above-one': (
        '  if (g_open || !supported_bus(bus) || cs > 1u || mode > 3u ||',
        '  if (g_open || !supported_bus(bus) || false || mode > 3u ||',
    ),
    'accept-spi-mode-above-three': (
        '  if (g_open || !supported_bus(bus) || cs > 1u || mode > 3u ||',
        '  if (g_open || !supported_bus(bus) || cs > 1u || false ||',
    ),
    'accept-spi-frequency-above-ceiling': (
        '      frequency > SPI_SHELL_MAX_FREQUENCY)',
        '      false)',
    ),
    'accept-spi-frame-above-32': (
        '  if (ret < 0 || count == 0u || count > SPI_SHELL_MAX_FRAME)',
        '  if (ret < 0 || count == 0u)',
    ),
    'leave-spi-device-selected': (
        '  descriptor.deselect = true;',
        '  descriptor.deselect = false;',
    ),
    'omit-spi-exchange-rx-buffer': (
        '      ret = transfer(tx, receive ? rx : NULL, length);',
        '      ret = transfer(tx, NULL, length);',
    ),
    'skip-spi-close-file': (
        '  ret = file_close(&g_file);',
        '  ret = 0;',
    ),
}
for name, (old, new) in mutations.items():
    if source.count(old) != 1:
        raise SystemExit(f'missing SPI shell mutation anchor: {name}')
    mutated = out / f'{name}.c'
    binary = out / name
    mutated.write_text(source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/spi/shell_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/spi/test_spi_shell.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'SPI shell mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'SPI shell mutation was not rejected: {name}')
print(f'SPI shell reverse controls rejected: {len(mutations)}')
PY

for optional in 0 1; do
  options=()
  if [[ "${optional}" == 1 ]]; then
    options+=(-DCONFIG_SPI_DELAY_CONTROL -DCONFIG_SPI_HWFEATURES -DCONFIG_SPI_CMDDATA)
  fi
  gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_SPI_EXCHANGE \
    -DCONFIG_SPI_DRIVER -DCONFIG_RASPI4B_AUX_SPI_BOARD \
    "${options[@]}" -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer -pthread \
    -I"${root}/tests/spi/dev_include" -I"${root}/tests/genet/include" \
    -I"${root}/bsp/arm64/raspi4b/src" -I"${root}" \
    "${root}/tests/spi/test_aux_spi_node.c" \
    "${root}/drivers/spi/spi_dev.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_aux_spi_node.c" \
    -o "${aux_node_binary}"
  "${aux_node_binary}"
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
    printf 'Missing libfdt source: %s\n' "${file}" >&2; exit 2
  fi
done
dtc -Wno-gpios_property -Wno-unit_address_vs_reg -I dts -O dtb \
  -o "${fixture}" "${root}/tests/spi/fixture.dts"
dtc -Wno-gpios_property -Wno-unit_address_vs_reg -I dts -O dtb \
  -o "${aux_fixture}" "${root}/tests/spi/aux_fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/spi/test_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_spi_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${board_binary}"
"${board_binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/spi/test_aux_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_aux_spi_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${aux_board_binary}"
"${aux_board_binary}" "${aux_fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/spi/include" -I"${root}/tests/gpio/include" \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/spi/test_aux_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_aux_spi_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_aux_spi_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/drivers/spi/bcm2711_aux_spi.c" \
  "${root}/drivers/gpio/bcm2711_gpio.c" \
  "${root}/drivers/pinctrl/bcm2711_pinctrl.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${aux_bus_binary}"
"${aux_bus_binary}" "${aux_fixture}"

for optional in 0 1; do
  options=()
  if [[ "${optional}" == 1 ]]; then
    options+=(-DCONFIG_SPI_DELAY_CONTROL -DCONFIG_SPI_HWFEATURES -DCONFIG_SPI_CMDDATA)
  fi
  gcc -std=c11 -D_DEFAULT_SOURCE -DCONFIG_SPI_EXCHANGE \
    "${options[@]}" -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I"${root}/tests/spi/include" -I"${root}/tests/gpio/include" \
    -I"${root}/tests/i2c/include" -I"${root}/tests/clock/include" \
    -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
    "${root}/tests/spi/test_bus.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_spi_bus.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_spi_resources.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
    "${root}/drivers/spi/bcm2711_spi_master.c" \
    "${root}/drivers/spi/bcm2711_spi.c" \
    "${root}/drivers/gpio/bcm2711_gpio.c" \
    "${root}/drivers/pinctrl/bcm2711_pinctrl.c" \
    "${root}/libs/libc/fdt/dt_access.c" \
    "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
    "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
    "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
    "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
    "${libfdt}/fdt_check.c" -o "${bus_binary}"
  "${bus_binary}" "${fixture}"
done

gcc -std=c11 -D_DEFAULT_SOURCE -DCONFIG_SPI_EXCHANGE \
  -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/spi/include" -I"${root}/tests/i2c/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/spi/test_vpu_clock.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_vpu_range.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_spi_vpu_clock.c" \
  -o "${vpu_clock_binary}"
"${vpu_clock_binary}"

gcc -std=c11 -D_DEFAULT_SOURCE -DCONFIG_SPI_EXCHANGE \
  -DCONFIG_RASPI4B_SPI_BOARD -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/spi/include" -I"${root}/tests/gpio/include" \
  -I"${root}/tests/i2c/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/spi/test_bsp_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_vpu_range.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_spi_vpu_clock.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_spi_board.c" \
  -o "${bsp_board_binary}"
"${bsp_board_binary}"

gcc -std=c11 -D_DEFAULT_SOURCE -DCONFIG_SPI_EXCHANGE \
  -DCONFIG_RASPI4B_AUX_SPI_BOARD -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/spi/include" -I"${root}/tests/gpio/include" \
  -I"${root}/tests/i2c/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}/drivers/clock" \
  "${root}/tests/spi/test_aux_bsp_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_vpu_range.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_aux_spi_board.c" \
  "${root}/drivers/clock/bcm2835_aux_gate.c" \
  -o "${aux_bsp_board_binary}"
"${aux_bsp_board_binary}"
