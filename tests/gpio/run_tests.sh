#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
board_binary="$(mktemp)"
pinctrl_binary="$(mktemp)"
pinctrl_board_binary="$(mktemp)"
window_binary="$(mktemp)"
irq_binary="$(mktemp)"
irq_resources_binary="$(mktemp)"
irq_board_binary="$(mktemp)"
irq_board_bind_binary="$(mktemp)"
dev_binary="$(mktemp)"
dev_signal_binary="$(mktemp)"
node_binary="$(mktemp)"
node_irq_binary="$(mktemp)"
gpio_shell_binary="$(mktemp)"
gpio_shell_noirq_binary="$(mktemp)"
window_fixture="$(mktemp)"
irq_fixture="$(mktemp)"
fixture="$(mktemp)"
trap 'rm -f -- "${binary}" "${board_binary}" "${pinctrl_binary}" "${pinctrl_board_binary}" "${window_binary}" "${irq_binary}" "${irq_resources_binary}" "${irq_board_binary}" "${irq_board_bind_binary}" "${dev_binary}" "${dev_signal_binary}" "${node_binary}" "${node_irq_binary}" "${gpio_shell_binary}" "${gpio_shell_noirq_binary}" "${window_fixture}" "${irq_fixture}" "${fixture}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/gpio/test_bcm2711.c" \
  "${root}/drivers/gpio/bcm2711_gpio.c" -o "${binary}"
"${binary}"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_DEV_GPIO \
  -Wall -Wextra -Werror -g -fsanitize=address,undefined \
  -fno-omit-frame-pointer -pthread \
  -I"${root}/tests/gpio/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  "${root}/tests/gpio/test_gpio_dev.c" \
  "${root}/drivers/gpio/gpio_dev.c" -o "${dev_binary}"
"${dev_binary}"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_DEV_GPIO \
  -DCONFIG_DEV_GPIO_NSIGNALS=4 \
  -Wall -Wextra -Werror -g -fsanitize=address,undefined \
  -fno-omit-frame-pointer -pthread \
  -I"${root}/tests/gpio/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  "${root}/tests/gpio/test_gpio_dev.c" \
  "${root}/drivers/gpio/gpio_dev.c" -o "${dev_signal_binary}"
"${dev_signal_binary}"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_DEV_GPIO \
  -Wall -Wextra -Werror -g -fsanitize=address,undefined \
  -fno-omit-frame-pointer -pthread \
  -I"${root}/tests/gpio/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}" \
  "${root}/tests/gpio/test_gpio_node.c" \
  "${root}/drivers/gpio/gpio_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio_node.c" \
  -o "${node_binary}"
"${node_binary}"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -DCONFIG_DEV_GPIO \
  -DCONFIG_RASPI4B_GPIO_NODE_IRQ -DCONFIG_DEV_GPIO_NSIGNALS=4 \
  -Wall -Wextra -Werror -g -fsanitize=address,undefined \
  -fno-omit-frame-pointer -pthread \
  -I"${root}/tests/gpio/dev_include" -I"${root}/tests/genet/include" \
  -I"${root}/bsp/arm64/raspi4b/src" -I"${root}" \
  "${root}/tests/gpio/test_gpio_node.c" \
  "${root}/drivers/gpio/gpio_dev.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio_node.c" \
  -o "${node_irq_binary}"
"${node_irq_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
  -fno-omit-frame-pointer -DCONFIG_DEV_GPIO -DCONFIG_RASPI4B_GPIO_CLI \
  -DCONFIG_RASPI4B_GPIO_NODE_IRQ \
  -I"${root}/tests/gpio/dev_include" -I"${root}/tests/gpio/include" \
  -I"${root}/tests/genet/include" -I"${root}/bsp/arm64/raspi4b/src" \
  -I"${root}" \
  "${root}/tests/gpio/test_gpio_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio_shell.c" \
  -o "${gpio_shell_binary}"
"${gpio_shell_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
  -fno-omit-frame-pointer -DCONFIG_DEV_GPIO -DCONFIG_RASPI4B_GPIO_CLI \
  -I"${root}/tests/gpio/dev_include" -I"${root}/tests/gpio/include" \
  -I"${root}/tests/genet/include" -I"${root}/bsp/arm64/raspi4b/src" \
  -I"${root}" \
  "${root}/tests/gpio/test_gpio_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio_shell.c" \
  -o "${gpio_shell_noirq_binary}"
"${gpio_shell_noirq_binary}"

python3 - "${root}" "${gpio_shell_binary}" <<'PY'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
test_source = root / 'tests/gpio/test_gpio_shell.c'
shell_source = root / 'bsp/arm64/raspi4b/src/raspi4b_gpio_shell.c'
compiler = [
    'gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
    '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
    '-DCONFIG_DEV_GPIO', '-DCONFIG_RASPI4B_GPIO_CLI',
    '-DCONFIG_RASPI4B_GPIO_NODE_IRQ',
    '-I', str(root / 'tests/gpio/dev_include'),
    '-I', str(root / 'tests/gpio/include'),
    '-I', str(root / 'tests/genet/include'),
    '-I', str(root / 'bsp/arm64/raspi4b/src'),
    '-I', str(root),
]
mutations = {
    'read-while-closed': (
        '  if (!g_file_open)\n    {\n      return reply(io, "read", -EBUSY);\n    }',
        '  if (false)\n    {\n      return reply(io, "read", -EBUSY);\n    }',
    ),
    'write-while-closed': (
        '  if (argc != 3 || !g_file_open)\n    {\n      return reply(io, "write", !g_file_open ? -EBUSY : -EINVAL);\n    }',
        '  if (argc != 3)\n    {\n      return reply(io, "write", -EINVAL);\n    }',
    ),
    'accept-invalid-output': (
        '  if (ret < 0 || value > 1u)\n    {\n      return reply(io, "write", ret < 0 ? ret : -EINVAL);\n    }',
        '  if (ret < 0)\n    {\n      return reply(io, "write", ret);\n    }',
    ),
    'skip-close-before-node': (
        '  if (g_file_open)\n'
        '    {\n'
        '      ret = normal(file_close(&g_file));\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return reply(io, "close", ret);\n'
        '        }\n'
        '      g_file_open = false;\n'
        '    }\n',
        '  if (false)\n'
        '    {\n'
        '      ret = normal(file_close(&g_file));\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          return reply(io, "close", ret);\n'
        '        }\n'
        '      g_file_open = false;\n'
        '    }\n',
    ),
    'skip-node-cleanup-after-open-failure': (
        '              int cleanup = normal(raspi4b_gpio_node_close(&g_node));\n',
        '              int cleanup = 0;\n',
    ),
    'accept-zero-signal': (
        '  if (ret < 0 || signal == 0u || signal > GPIO_SIGNAL_MAX)\n',
        '  if (ret < 0 || signal > GPIO_SIGNAL_MAX)\n',
    ),
    'accept-oversize-signal': (
        '  if (ret < 0 || signal == 0u || signal > GPIO_SIGNAL_MAX)\n',
        '  if (ret < 0 || signal == 0u)\n',
    ),
    'skip-signal-register': (
        '  ret = normal(file_ioctl(&g_file, GPIOC_REGISTER, signal));\n',
        '  ret = 0;\n',
    ),
    'skip-signal-unregister': (
        '  ret = normal(file_ioctl(&g_file, GPIOC_UNREGISTER, 0));\n',
        '  ret = 0;\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-gpio-shell-mutation-') as work:
    for name, (old, new) in mutations.items():
        source = shell_source.read_text()
        if source.count(old) != 1:
            raise SystemExit(f'missing GPIO shell mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            compiler + [str(test_source), str(changed), '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'GPIO shell mutation compile failed: {name}')
        result = subprocess.run(
            [str(binary)], stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if result.returncode == 0:
            raise SystemExit(f'GPIO shell mutation not rejected: {name}')
print(f'GPIO shell reverse controls rejected: {len(mutations)}')
PY

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/gpio/test_irq.c" \
  "${root}/drivers/gpio/bcm2711_gpio.c" \
  "${root}/drivers/gpio/bcm2711_gpio_irq.c" -o "${irq_binary}"
"${irq_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/gpio/test_pinctrl.c" \
  "${root}/drivers/gpio/bcm2711_gpio.c" \
  "${root}/drivers/pinctrl/bcm2711_pinctrl.c" -o "${pinctrl_binary}"
"${pinctrl_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/gpio/test_pinctrl_board.c" \
  "${root}/drivers/gpio/bcm2711_gpio.c" \
  "${root}/drivers/pinctrl/bcm2711_pinctrl.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pinctrl.c" -o "${pinctrl_board_binary}"
"${pinctrl_board_binary}"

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
dtc -Wno-unit_address_vs_reg -Wno-simple_bus_reg -Wno-gpios_property \
  -I dts -O dtb -o "${irq_fixture}" \
  "${root}/tests/gpio/irq-fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -DCONFIG_DEVICE_TREE -DCONFIG_LIBC_FDT \
  -DCONFIG_DEVICEIO_BASEADDR=0xfe000000u \
  -DCONFIG_DEVICEIO_SIZE=0x02000000u \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/gpio/test_irq_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio_irq_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio_window.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${irq_resources_binary}"
"${irq_resources_binary}" "${irq_fixture}"

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -DCONFIG_DEVICE_TREE -DCONFIG_LIBC_FDT \
  -DCONFIG_DEVICEIO_BASEADDR=0xfe000000u \
  -DCONFIG_DEVICEIO_SIZE=0x02000000u \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/genet/include" \
  -I"${root}" -I"${libfdt}" \
  "${root}/tests/gpio/test_irq_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio_event.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio_irq_resources.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio_window.c" \
  "${root}/drivers/gpio/bcm2711_gpio.c" \
  "${root}/drivers/gpio/bcm2711_gpio_irq.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${irq_board_binary}"
"${irq_board_binary}" "${irq_fixture}"

gcc -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/gpio/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/gpio/test_gpio_irq_board_bind.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio_irq_board.c" \
  -o "${irq_board_bind_binary}"
"${irq_board_bind_binary}"

dtc -I dts -O dtb -o "${fixture}" "${root}/tests/dtinfo/fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -g \
  -DCONFIG_DEVICE_TREE -DCONFIG_LIBC_FDT \
  -DCONFIG_DEVICEIO_BASEADDR=0xfe000000u -DCONFIG_DEVICEIO_SIZE=0x02000000u \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/rng200/include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  "${root}/tests/gpio/test_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${board_binary}"
"${board_binary}" "${fixture}"

dtc -Wno-unit_address_vs_reg -Wno-unit_address_format -Wno-unique_unit_address \
  -I dts -O dtb -o "${window_fixture}" "${root}/tests/gpio/window-fixture.dts"
gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -g \
  -DCONFIG_DEVICE_TREE -DCONFIG_LIBC_FDT -DCONFIG_RASPI4B_PINCTRL \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/gpio/include" -I"${root}/tests/clock/include" \
  -I"${root}/tests/genet/include" -I"${root}" -I"${libfdt}" \
  "${root}/tests/gpio/test_gpio_window.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio_window.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_gpio.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pinctrl.c" \
  "${root}/drivers/gpio/bcm2711_gpio.c" \
  "${root}/drivers/pinctrl/bcm2711_pinctrl.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${libfdt}/fdt.c" "${libfdt}/fdt_ro.c" "${libfdt}/fdt_wip.c" \
  "${libfdt}/fdt_sw.c" "${libfdt}/fdt_rw.c" \
  "${libfdt}/fdt_strerror.c" "${libfdt}/fdt_empty_tree.c" \
  "${libfdt}/fdt_addresses.c" "${libfdt}/fdt_overlay.c" \
  "${libfdt}/fdt_check.c" -o "${window_binary}"
"${window_binary}" "${window_fixture}" "$@"
