#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
uart_binary="$(mktemp)"
clock_binary="$(mktemp)"
bus_binary="$(mktemp)"
board_device_binary="$(mktemp)"
irq_binary="$(mktemp)"
rx_irq_binary="$(mktemp)"
dev_binary="$(mktemp)"
manager_binary="$(mktemp)"
boot_binary="$(mktemp)"
uart_shell_binary="$(mktemp)"
board_binary="$(mktemp)"
fixture="$(mktemp)"
trap 'rm -f -- "${binary}" "${uart_binary}" "${clock_binary}" "${bus_binary}" "${board_device_binary}" "${irq_binary}" "${rx_irq_binary}" "${dev_binary}" "${manager_binary}" "${boot_binary}" "${uart_shell_binary}" "${board_binary}" "${fixture}"' EXIT
gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/serial/test_pl011_rx.c" \
  "${root}/drivers/serial/pl011_rx.c" -o "${binary}"
"${binary}"

python3 - "${root}" "${binary}.mutations" <<'PY'
import subprocess
import sys
from pathlib import Path

root = Path(sys.argv[1])
out = Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
source = (root / 'drivers/serial/pl011_rx.c').read_text()
mutations = {
    'rx_error_pending_consumes_mask': (
        '  *mask = rx->error_mask;\n',
        '  *mask = rx->error_mask;\n'
        '  ((struct pl011_rx_s *)rx)->error_mask = 0;\n',
    ),
    'rx_error_pop_preserves_mask': (
        '      rx->error_mask = 0;\n'
        '      leave_critical_section(flags);\n',
        '      leave_critical_section(flags);\n',
    ),
    'rx_error_drained_ignores_bytes': (
        '  int clear = rx->error == 0 && rx->error_mask == 0 &&\n'
        '              rx->head == rx->tail ? 0 : -EBUSY;\n',
        '  int clear = rx->error == 0 && rx->error_mask == 0 ? 0 : -EBUSY;\n',
    ),
    'rx_flush_preserves_error_mask': (
        '      rx->tail = 0;\n'
        '      rx->error = 0;\n'
        '      rx->error_mask = 0;\n',
        '      rx->tail = 0;\n'
        '      rx->error = 0;\n',
    ),
    'rx_error_take_ignores_extra_mask': (
        '  int ret = rx->error != 0 && rx->error_mask != 0 &&\n'
        '            (rx->error_mask & ~allowed_mask) == 0 ? 0 : -EBUSY;\n',
        '  (void)allowed_mask;\n'
        '  int ret = rx->error != 0 && rx->error_mask != 0 ? 0 : -EBUSY;\n',
    ),
    'rx_error_take_preserves_latch': (
        '      rx->error = 0;\n'
        '      rx->error_mask = 0;\n'
        '    }\n'
        '  leave_critical_section(flags);',
        '      rx->error_mask = 0;\n'
        '    }\n'
        '  leave_critical_section(flags);',
    ),
}
for name, (old, new) in mutations.items():
    if source.count(old) != 1:
        raise SystemExit(f'missing PL011 RX mutation anchor: {name}')
    mutated = out / f'{name}.c'
    binary = out / name
    mutated.write_text(source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'drivers/serial'),
            str(root / 'tests/serial/test_pl011_rx.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'PL011 RX mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'PL011 RX mutation was not rejected: {name}')
print(f'PL011 RX reverse controls rejected: {len(mutations)}')
PY

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/serial/test_pl011_uart.c" \
  "${root}/drivers/serial/pl011_uart.c" -o "${uart_binary}"
"${uart_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/serial/test_uart_clock.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_clock.c" \
  -o "${clock_binary}"
"${clock_binary}"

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
  -o "${fixture}" "${root}/tests/serial/uart-fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/serial/test_uart_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${board_binary}"
"${board_binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" -I"${libfdt}" \
  "${root}/tests/serial/test_uart_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/drivers/serial/pl011_uart.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${bus_binary}"
"${bus_binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_RASPI4B_UART_BOARD \
  -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${libfdt}" \
  "${root}/tests/serial/test_uart_board_device.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_bus.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_clock.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/drivers/serial/pl011_uart.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${board_device_binary}"
"${board_device_binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/clock/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${root}/bsp/arm64/raspi4b/src" -I"${libfdt}" \
  "${root}/tests/serial/test_uart_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${irq_binary}"
"${irq_binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${libfdt}" \
  "${root}/tests/serial/test_uart_rx_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_rx.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_irq.c" \
  "${root}/drivers/serial/pl011_rx.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${rx_irq_binary}"
"${rx_irq_binary}" "${fixture}" "$@"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g -Wall -Wextra -Werror \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  "${root}/tests/serial/test_pl011_uart_dev.c" \
  "${root}/drivers/serial/pl011_uart_dev.c" -o "${dev_binary}"
"${dev_binary}"

python3 - "${root}" <<'PY'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'drivers/serial/pl011_uart_dev.c').read_text()
mutations = {
    'uart-igncr-mapping': (
        '          if ((dev->termios.c_iflag & IGNCR) != 0 && byte == \'\\r\')\n'
        '            {\n'
        '              continue;\n'
        '            }\n',
        '',
    ),
    'uart-icrnl-mapping': (
        '          byte = (dev->termios.c_iflag & ICRNL) != 0 && byte == \'\\r\' ?\n'
        '                 \'\\n\' : byte;\n',
        '',
    ),
    'uart-inlcr-mapping': (
        '          byte = (dev->termios.c_iflag & INLCR) != 0 && byte == \'\\n\' ?\n'
        '                 \'\\r\' : byte;\n',
        '',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-uart-dev-mutations-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing UART device mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            ['gcc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-g',
             '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
             '-fno-omit-frame-pointer',
             '-I', str(root / 'tests/video/dev_include'),
             '-I', str(root / 'tests/genet/include'), '-I', str(root),
             '-I', str(root / 'drivers/serial'),
             str(root / 'tests/serial/test_pl011_uart_dev.c'), str(changed),
             '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'UART device mutation compile failed: {name}')
        result = subprocess.run(
            [str(binary)], stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if result.returncode == 0:
            raise SystemExit(f'UART device mutation not rejected: {name}')
print(f'UART input-map reverse controls rejected: {len(mutations)}')
PY

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_RASPI4B_UART_MANAGER \
  -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}/tests/clock/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/serial/test_uart_manager.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_manager.c" \
  -o "${manager_binary}"
"${manager_binary}"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_RASPI4B_UART_MANAGER \
  -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer \
  -I"${root}/tests/video/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}/tests/clock/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/serial/test_uart_manager_boot.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_manager_boot.c" \
  -o "${boot_binary}"
"${boot_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/serial/uart_shell_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/serial/test_uart_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_uart_shell.c" \
  -o "${uart_shell_binary}"
"${uart_shell_binary}"

python3 - "${root}" "${uart_shell_binary}.mutations" <<'PY'
import subprocess
import sys
from pathlib import Path

root = Path(sys.argv[1])
out = Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
source = (root / 'bsp/arm64/raspi4b/src/raspi4b_uart_shell.c').read_text()
mutations = {
    'accept-console-uart': (
        '  if (ret < 0 || port < 2u || port > 5u)',
        '  if (ret < 0)',
    ),
    'accept-invalid-uart-baud': (
        '  if (baud < 50u || baud > 4000000u ||',
        '  if (baud > 4000000u ||',
    ),
    'accept-invalid-uart-parity': (
        '      parity > 2u || stop < 1u || stop > 2u || flow > 1u ||',
        '      stop < 1u || stop > 2u || flow > 1u ||',
    ),
    'accept-long-uart-break': (
        '  if (ret < 0 || duration < 1u || duration > 400u)',
        '  if (ret < 0 || duration < 1u)',
    ),
    'omit-uart-read-bound': (
        '  if (ret < 0 || count == 0u || count > UART_SHELL_MAX_XFER)',
        '  if (ret < 0 || count == 0u)',
    ),
    'skip-uart-restore-before-close': (
        '      ret = file_ioctl(&g_file, PL011_UARTIOC_RESTORE, 0);',
        '      ret = 0;',
    ),
    'accept-invalid-modem-wait': (
        '  if (strcmp(argv[2], "cts") != 0)\n'
        '    {\n'
        '      return reply(io, "wait", -ENOTSUP);\n'
        '    }',
        '  if (false)\n'
        '    {\n'
        '      return reply(io, "wait", argv == NULL ? -ENOTSUP : -ENOTSUP);\n'
        '    }',
    ),
    'skip-uart-counters-ioctl': (
        '  ret = file_ioctl(&g_file, TIOCGICOUNT,\n'
        '                   (unsigned long)(uintptr_t)&counters);',
        '  ret = 0;',
    ),
    'skip-uart-errors-ioctl': (
        '  ret = file_ioctl(&g_file, PL011_UARTIOC_RX_ERRORS,\n'
        '                   (unsigned long)(uintptr_t)&mask);',
        '  ret = 0;',
    ),
}
for name, (old, new) in mutations.items():
    if source.count(old) != 1:
        raise SystemExit(f'missing UART shell mutation anchor: {name}')
    mutated = out / f'{name}.c'
    binary = out / name
    mutated.write_text(source.replace(old, new, 1))
    build = subprocess.run(
        [
            'gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
            '-I', str(root / 'tests/serial/uart_shell_include'),
            '-I', str(root / 'tests/genet/include'), '-I', str(root),
            '-I', str(root / 'bsp/arm64/raspi4b/src'),
            str(root / 'tests/serial/test_uart_shell.c'),
            str(mutated), '-o', str(binary),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'UART shell mutation compile failed: {name}')
    result = subprocess.run(
        [str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    if result.returncode == 0:
        raise SystemExit(f'UART shell mutation was not rejected: {name}')
print(f'UART shell reverse controls rejected: {len(mutations)}')
PY
