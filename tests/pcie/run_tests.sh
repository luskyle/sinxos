#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
trap 'rm -f -- "${binary}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/pcie/test_brcmstb.c" \
  "${root}/drivers/pci/pcie_brcmstb.c" \
  "${root}/drivers/pci/pcie_capabilities.c" \
  "${root}/drivers/pci/pcie_msi_endpoint.c" -o "${binary}"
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
