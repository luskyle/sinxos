#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
adapter_binary="$(mktemp)"
board_binary="$(mktemp)"
bus_binary="$(mktemp)"
dev_binary="$(mktemp)"
audio_binary="$(mktemp)"
tone_binary="$(mktemp)"
shell_binary="$(mktemp)"
shell_source="$(mktemp /tmp/rpivid-i2s-shell.XXXXXX.c)"
fixture="$(mktemp)"
trap 'rm -f -- "${binary}" "${adapter_binary}" "${board_binary}" "${bus_binary}" "${dev_binary}" "${audio_binary}" "${tone_binary}" "${shell_binary}" "${shell_source}" "${fixture}"' EXIT
cp "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_shell.c" "${shell_source}"
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/i2s/test_i2s.c" \
  "${root}/drivers/i2s/bcm2835_i2s.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/i2s/test_clock_adapter.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_clock.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" -o "${adapter_binary}"
"${adapter_binary}"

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
  -o "${fixture}" "${root}/tests/i2s/fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/i2s/test_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_resources.c" \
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
  -I"${root}/tests/spi/include" -I"${root}/tests/gpio/include" \
  -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  "${root}/tests/i2s/test_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_clock.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_device.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/drivers/i2s/bcm2835_i2s.c" \
  "${root}/drivers/clock/bcm2711_cprman.c" \
  "${root}/drivers/gpio/bcm2711_gpio.c" \
  "${root}/drivers/pinctrl/bcm2711_pinctrl.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${bus_binary}"
"${bus_binary}" "${fixture}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${root}/drivers/i2s" \
  "${root}/tests/i2s/test_dev.c" \
  "${root}/drivers/i2s/bcm2835_i2s_dev.c" -o "${dev_binary}"
"${dev_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/video/dev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/i2s" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/i2s/test_audio.c" \
  "${root}/drivers/i2s/bcm2835_i2s_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_audio.c" \
  -o "${audio_binary}"
"${audio_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/drivers/i2s" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/i2s/test_tone.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_i2s_tone.c" \
  -o "${tone_binary}"
"${tone_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/i2s/shell_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/i2s/test_shell.c" \
  "${shell_source}" \
  -o "${shell_binary}"
"${shell_binary}"

python3 - "${root}" "${shell_binary}.mutations" <<'PY'
import subprocess
import sys
from pathlib import Path

root = Path(sys.argv[1])
out = Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
source = (root / 'bsp/arm64/raspi4b/src/raspi4b_i2s_shell.c').read_text()
mutations = {
    'accept-invalid-i2s-source': (
        '  if (g_opened || (source != 1u && source != 6u))',
        '  if (g_opened)',
    ),
    'accept-invalid-i2s-rate': (
        '  if (rate < 8000u || rate > 384000u ||\n'
        '      (bits != 16u && bits != 24u && bits != 32u) ||\n'
        '      (direction != BCM2835_I2S_TX && direction != BCM2835_I2S_RX) ||\n'
        '      timeout < 1u || timeout > 1000000u)',
        '  if ((bits != 16u && bits != 24u && bits != 32u) ||\n'
        '      (direction != BCM2835_I2S_TX && direction != BCM2835_I2S_RX) ||\n'
        '      timeout < 1u || timeout > 1000000u)',
    ),
    'accept-invalid-i2s-bits': (
        '      (bits != 16u && bits != 24u && bits != 32u) ||',
        '      (bits < 1000u) ||',
    ),
    'accept-invalid-i2s-direction': (
        '      (direction != BCM2835_I2S_TX && direction != BCM2835_I2S_RX) ||',
        '      false ||',
    ),
    'accept-unaligned-i2s-frame': (
        '  if (ret < 0 || count == 0u || count > I2S_SHELL_MAX_BYTES ||\n      (count & 3u) != 0u)',
        '  if (ret < 0 || count == 0u || count > I2S_SHELL_MAX_BYTES)',
    ),
    'skip-i2s-restore-before-close': (
        '      ret = file_ioctl(&g_file, BCM2835_I2SIOC_RESTORE, 0);',
        '      ret = 0;',
    ),
    'skip-i2s-close-service': (
        '      ret = recover ? raspi4b_i2s_audio_recover_close(&g_audio) :\n'
        '                      raspi4b_i2s_audio_close(&g_audio);',
        '      ret = recover ? 0 : 0;',
    ),
}
for name, (old, new) in mutations.items():
    if source.count(old) != 1:
        raise SystemExit(f'missing I2S shell mutation anchor: {name}')
    mutated = out / f'{name}.c'
    binary = out / name
    mutated.write_text(source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/i2s/shell_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/i2s/test_shell.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'I2S shell mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'I2S shell mutation was not rejected: {name}')
print(f'I2S shell reverse controls rejected: {len(mutations)}')
PY
