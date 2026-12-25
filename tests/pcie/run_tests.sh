#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
trap 'rm -f -- "${binary}"' EXIT
gcc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_brcmstb.c" \
  "${root}/drivers/pci/pcie_brcmstb.c" \
  "${root}/drivers/pci/pcie_capabilities.c" \
  "${root}/drivers/pci/pcie_msi_endpoint.c" -o "${binary}"
"${binary}"

gcc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/libs/libc/fdt/dtc/libfdt" \
  -I"${root}/drivers/pci" -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/pcie/test_raspi4b_pcie_msi_board.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pcie_msi.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pcie.c" \
  "${root}/drivers/pci/pcie_msi_session.c" \
  "${root}/drivers/pci/pcie_brcmstb.c" \
  "${root}/drivers/pci/pcie_capabilities.c" \
  "${root}/drivers/pci/pcie_msi_endpoint.c" \
  "${root}/drivers/pci/bcm2711_pcie_msi_irq.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_ro.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_wip.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_sw.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_rw.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_strerror.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_empty_tree.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_addresses.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_overlay.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_check.c" -o "${binary}"
"${binary}"

gcc -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -DCONFIG_DEVICEIO_BASEADDR=0xfe000000u \
  -DCONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST=1 \
  -DCONFIG_RASPI4B_PCIE_MSI_BOARD=1 \
  -DRASPI4B_PCIE_MMIO_BASE=0xfd500000u \
  -DRASPI4B_PCIE_MMIO_SIZE=0x10000u \
  -DRASPI4B_PCIE_CPU_WINDOW_BASE=0x600000000ull \
  -DRASPI4B_PCIE_CPU_WINDOW_SIZE=0x10000u \
  -I"${root}/tests/genet/include" -I"${root}/tests/clock/include" \
  -I"${root}" -I"${root}/drivers/pci" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  -I"${root}/libs/libc/fdt/dtc/libfdt" \
  "${root}/tests/pcie/test_raspi4b_pcie_bringup_msi_order.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_pcie.c" \
  "${root}/drivers/pci/pcie_capabilities.c" \
  "${root}/drivers/pci/pcie_intx_state.c" \
  "${root}/drivers/pci/pcie_msi_endpoint.c" \
  "${root}/drivers/pci/pcie_msi_session.c" \
  "${root}/libs/libc/fdt/dt_access.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_ro.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_wip.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_sw.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_rw.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_strerror.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_empty_tree.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_addresses.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_overlay.c" \
  "${root}/libs/libc/fdt/dtc/libfdt/fdt_check.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_intx_session.c" \
  "${root}/drivers/pci/pcie_intx_session.c" \
  "${root}/drivers/pci/pcie_intx_state.c" \
  "${root}/drivers/pci/pcie_capabilities.c" -o "${binary}"
"${binary}"

python3 - "${root}" <<'PY'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'drivers/pci/pcie_intx_session.c').read_text()
mutations = {
    'intx-session-enables-device-before-gic': (
        '  ret = normalize(session->gic->attach(session->gic_context, session->irq,\n'
        '                                       session_handler, session));\n'
        '  if (ret != 0)\n'
        '    {\n'
        '      session->last_error = ret;\n'
        '      return ret;\n'
        '    }\n'
        '  session->attached = true;\n'
        '  ret = normalize(session->gic->enable(session->gic_context, session->irq));\n',
        '  ret = pcie_intx_state_enable(&session->state);\n'
        '  if (ret != 0)\n'
        '    {\n'
        '      return ret;\n'
        '    }\n'
        '  ret = normalize(session->gic->attach(session->gic_context, session->irq,\n'
        '                                       session_handler, session));\n',
    ),
    'intx-session-stop-leaves-gic-on-failure': (
        '      ret = normalize(session->gic->disable(session->gic_context,\n'
        '                                            session->irq));\n'
        '      if (ret != 0)\n'
        '        {\n'
        '          return ret;\n'
        '        }\n'
        '      session->gic_enabled = false;\n',
        '      session->gic_enabled = false;\n',
    ),
    'intx-session-stop-tears-gic-after-device-failure': (
        '  if (session->state.active)\n'
        '    {\n'
        '      ret = pcie_intx_state_restore(&session->state);\n'
        '      if (ret != 0)\n'
        '        {\n'
        '          return failed(session, ret);\n'
        '        }\n'
        '    }\n'
        '  ret = route_stop(session);\n',
        '  ret = route_stop(session);\n'
        '  if (session->state.active)\n'
        '    {\n'
        '      ret = pcie_intx_state_restore(&session->state);\n'
        '      if (ret != 0)\n'
        '        {\n'
        '          return failed(session, ret);\n'
        '        }\n'
        '    }\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-pci-intx-session-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing PCI INTx session mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
             '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
             '-I', str(root / 'tests/genet/include'), '-I', str(root),
             '-I', str(root / 'drivers/pci'),
             str(root / 'tests/pcie/test_intx_session.c'), str(changed),
             str(root / 'drivers/pci/pcie_intx_state.c'),
             str(root / 'drivers/pci/pcie_capabilities.c'),
             '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'PCI INTx session mutation compile failed: {name}')
        result = subprocess.run(
            [str(binary)], stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if result.returncode == 0:
            raise SystemExit(f'PCI INTx session mutation not rejected: {name}')
print(f'PCI INTx session reverse controls rejected: {len(mutations)}')
PY

python3 - "${root}" <<'PY'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'drivers/pci/pcie_intx_state.c').read_text()
mutations = {
    'intx-ignores-pin': (
        '      context == NULL || caps == NULL || caps->interrupt_pin < 1u ||\n'
        '      caps->interrupt_pin > 4u)',
        '      context == NULL || caps == NULL || false)',
    ),
    'intx-skips-command-snapshot': (
        '  if (command != caps->command)\n    {\n      return -EBUSY;\n    }',
        '',
    ),
    'intx-clear-wrong-bit': (
        '  uint16_t target = (uint16_t)(command & ~PCIE_COMMAND_INTX_DISABLE);',
        '  uint16_t target = command;',
    ),
    'intx-enable-skips-readback': (
        '  return ret < 0 ? ret : after == value ? 0 : -EIO;',
        '  (void)after;\n  return ret;',
    ),
    'intx-restore-keeps-active': (
        '  if (ret == 0)\n    {\n      state->active = false;\n    }',
        '  state->active = true;',
    ),
    'intx-prepare-skips-command-check': (
        '  uint16_t command = 0;\n'
        '  int ret;\n',
        '  uint16_t command = 0;\n'
        '  int ret;\n'
        '  (void)command;\n'
        '  (void)ret;\n'
        '  return 0;\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-pci-intx-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing PCI INTx mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
             '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
             '-I', str(root / 'tests/genet/include'), '-I', str(root),
             '-I', str(root / 'drivers/pci'),
             str(root / 'tests/pcie/test_intx_state.c'), str(changed),
             str(root / 'drivers/pci/pcie_capabilities.c'),
             '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'PCI INTx mutation compile failed: {name}')
        result = subprocess.run(
            [str(binary)], stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if result.returncode == 0:
            raise SystemExit(f'PCI INTx mutation not rejected: {name}')
print(f'PCI INTx reverse controls rejected: {len(mutations)}')
PY

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_intx_state.c" \
  "${root}/drivers/pci/pcie_intx_state.c" \
  "${root}/drivers/pci/pcie_capabilities.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_msi_session.c" \
  "${root}/drivers/pci/pcie_msi_session.c" \
  "${root}/drivers/pci/pcie_brcmstb.c" \
  "${root}/drivers/pci/pcie_capabilities.c" \
  "${root}/drivers/pci/pcie_msi_endpoint.c" \
  "${root}/drivers/pci/bcm2711_pcie_msi_irq.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_bcm2711_pcie_msi_irq.c" \
  "${root}/drivers/pci/bcm2711_pcie_msi_irq.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_msi_endpoint.c" \
  "${root}/drivers/pci/pcie_msi_endpoint.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_capabilities.c" \
  "${root}/drivers/pci/pcie_capabilities.c" -o "${binary}"
"${binary}"

python3 - "${root}" <<'PY3'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'bsp/arm64/raspi4b/src/raspi4b_pcie_msi.c').read_text()
mutations = {
    'pcie-msi-board-skips-detach': (
        '  int ret = irq_detach_exclusive((int)irq, handler, argument);\n'
        '  if (ret == 0)\n',
        '  int ret = 0; (void)handler; (void)argument;\n'
        '  if (ret == 0)\n',
    ),
    'pcie-msi-board-skips-disable': (
        '  up_disable_irq((int)irq);\n'
        '  board->gic_enabled = 0;\n',
        '  board->gic_enabled = 0;\n',
    ),
    'pcie-msi-board-close-allows-active': (
        '  if (!valid(board) || board->fault || board->active)\n'
        '    {\n'
        '      return -EINVAL;\n'
        '    }\n'
        '  ret = pcie_msi_session_close(&board->session);\n',
        '  if (!valid(board) || board->fault)\n'
        '    {\n'
        '      return -EINVAL;\n'
        '    }\n'
        '  ret = pcie_msi_session_close(&board->session);\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-pcie-msi-board-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing PCIe MSI board mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            ['gcc', '-std=c11', '-D_GNU_SOURCE', '-Wall', '-Wextra',
             '-Werror', '-g', '-fsanitize=address,undefined',
             '-fno-omit-frame-pointer', '-I', str(root / 'tests/genet/include'),
             '-I', str(root), '-I', str(root / 'libs/libc/fdt/dtc/libfdt'),
             '-I', str(root / 'drivers/pci'), '-I',
             str(root / 'bsp/arm64/raspi4b/src'),
             str(root / 'tests/pcie/test_raspi4b_pcie_msi_board.c'),
             str(changed),
             str(root / 'bsp/arm64/raspi4b/src/raspi4b_pcie.c'),
             str(root / 'drivers/pci/pcie_msi_session.c'),
             str(root / 'drivers/pci/pcie_brcmstb.c'),
             str(root / 'drivers/pci/pcie_capabilities.c'),
             str(root / 'drivers/pci/pcie_msi_endpoint.c'),
             str(root / 'drivers/pci/bcm2711_pcie_msi_irq.c'),
             str(root / 'libs/libc/fdt/dt_access.c'),
             *[str(root / 'libs/libc/fdt/dtc/libfdt' / n) for n in (
                 'fdt.c', 'fdt_ro.c', 'fdt_wip.c', 'fdt_sw.c',
                 'fdt_rw.c', 'fdt_strerror.c', 'fdt_empty_tree.c',
                 'fdt_addresses.c', 'fdt_overlay.c', 'fdt_check.c')],
             '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'PCIe MSI board mutation compile failed: {name}')
        result = subprocess.run([str(binary)], stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL)
        if result.returncode == 0:
            raise SystemExit(f'PCIe MSI board mutation not rejected: {name}')
print(f'Pi 4B PCIe MSI board reverse controls rejected: {len(mutations)}')
PY3

python3 - "${root}" <<'PY3'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'bsp/arm64/raspi4b/src/raspi4b_pcie.c').read_text()
mutations = {
    'pcie-bringup-constructs-msi-board-before-receiver': (
        '  if (resources.msi_controller)\n'
        '    {\n'
        '      uint32_t observed = 0;\n',
        '#ifdef CONFIG_RASPI4B_PCIE_MSI_BOARD\n'
        '  if (msi_offset != 0)\n'
        '    {\n'
        '      struct raspi4b_pcie_msi_board_s early;\n'
        '      int early_ret;\n'
        '      memset(&early, 0, sizeof(early));\n'
        '      early_ret = raspi4b_pcie_msi_board_initialize(\n'
        '        &early, &pcie, fdt_get(), fdt_get_size(), PCIE_BRIDGE_BUS,\n'
        '        PCIE_BRIDGE_DEVFN, msi_offset, 0,\n'
        '        raspi4b_pcie_msi_probe_handler, NULL);\n'
        '      local.msi_board_error = early_ret;\n'
        '    }\n'
        '#endif\n'
        '\n'
        '  if (resources.msi_controller)\n'
        '    {\n'
        '      uint32_t observed = 0;\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-pcie-bringup-order-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing PCIe bring-up mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            ['gcc', '-std=c11', '-D_GNU_SOURCE', '-Wall', '-Wextra',
             '-Werror', '-g', '-fsanitize=address,undefined',
             '-fno-omit-frame-pointer',
             '-DCONFIG_DEVICEIO_BASEADDR=0xfe000000u',
             '-DCONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST=1',
             '-DCONFIG_RASPI4B_PCIE_MSI_BOARD=1',
             '-DRASPI4B_PCIE_MMIO_BASE=0xfd500000u',
             '-DRASPI4B_PCIE_MMIO_SIZE=0x10000u',
             '-DRASPI4B_PCIE_CPU_WINDOW_BASE=0x600000000ull',
             '-DRASPI4B_PCIE_CPU_WINDOW_SIZE=0x10000u',
             '-I', str(root / 'tests/genet/include'),
             '-I', str(root / 'tests/clock/include'),
             '-I', str(root), '-I', str(root / 'drivers/pci'),
             '-I', str(root / 'bsp/arm64/raspi4b/src'),
             '-I', str(root / 'libs/libc/fdt/dtc/libfdt'),
             str(root / 'tests/pcie/test_raspi4b_pcie_bringup_msi_order.c'),
             str(changed),
             str(root / 'drivers/pci/pcie_capabilities.c'),
             str(root / 'drivers/pci/pcie_intx_state.c'),
             str(root / 'drivers/pci/pcie_msi_endpoint.c'),
             str(root / 'drivers/pci/pcie_msi_session.c'),
             str(root / 'libs/libc/fdt/dt_access.c'),
             *[str(root / 'libs/libc/fdt/dtc/libfdt' / n) for n in (
                 'fdt.c', 'fdt_ro.c', 'fdt_wip.c', 'fdt_sw.c',
                 'fdt_rw.c', 'fdt_strerror.c', 'fdt_empty_tree.c',
                 'fdt_addresses.c', 'fdt_overlay.c', 'fdt_check.c')],
             '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'PCIe bring-up mutation compile failed: {name}')
        result = subprocess.run([str(binary)], stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL)
        if result.returncode == 0:
            raise SystemExit(f'PCIe bring-up mutation not rejected: {name}')
print('Pi 4B PCIe bring-up MSI ordering reverse controls rejected: '
      f'{len(mutations)}')
PY3

python3 - "${root}" <<'PY3'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'drivers/pci/pcie_msi_endpoint.c').read_text()
mutations = {
    'msi-endpoint-64bit-rejects-capability': (
        '  if ((control & PCI_MSI_PER_VECTOR_MASK) != 0)\n',
        '  if ((control & (PCI_MSI_64BIT_CONTROL |\n'
        '                  PCI_MSI_PER_VECTOR_MASK)) != 0)\n',
    ),
    'msi-endpoint-64bit-skips-upper-zero': (
        '  if (endpoint->address64)\n'
        '    {\n'
        '      endpoint->active[2] = 0;\n'
        '    }\n',
        '',
    ),
    'msi-endpoint-64bit-writes-data-at-32bit-offset': (
        '  data_index = endpoint->address64 ? 3u : 2u;\n',
        '  data_index = 2u;\n',
    ),
    'msi-endpoint-64bit-restores-only-32bits': (
        '  uint32_t expected[4];\n'
        '  uint32_t observed[4];\n'
        '  unsigned int count = layout_words(endpoint);\n',
        '  uint32_t expected[4];\n'
        '  uint32_t observed[4];\n'
        '  unsigned int count = 3u;\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-pcie-msi-endpoint-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing MSI endpoint mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
             '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
             '-I', str(root / 'tests/genet/include'), '-I', str(root),
             '-I', str(root / 'drivers/pci'),
             str(root / 'tests/pcie/test_msi_endpoint.c'), str(changed),
             '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'MSI endpoint mutation compile failed: {name}')
        result = subprocess.run([str(binary)], stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL)
        if result.returncode == 0:
            raise SystemExit(f'MSI endpoint mutation not rejected: {name}')
print('PCI MSI endpoint 64-bit reverse controls rejected: '
      f'{len(mutations)}')
PY3
