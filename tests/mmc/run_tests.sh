#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
trap 'rm -f -- "${binary}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/mmc/test_sdhci_sdio.c" \
  "${root}/drivers/mmc/sdhci_sdio.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/tests/mmc" -I"${root}/drivers/mmc" \
  "${root}/tests/mmc/test_sdhci_sdio_irq_close.c" \
  "${root}/drivers/mmc/sdhci_sdio.c" \
  "${root}/drivers/mmc/sdhci_sdio_irq_close.c" -o "${binary}"
"${binary}"

python3 - "${root}" <<'PY'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'drivers/mmc/sdhci_sdio.c').read_text()
mutations = {
    'recover-close-keeps-irq-after-cccr-failure': (
        '  if (ret == 0)\n'
        '    {\n'
        '      host->card_irq_signal = 0;\n'
        '      host->function_irq_enabled = false;\n'
        '      host->card_irq_pending = false;\n'
        '      host->irq_enabled = false;\n'
        '    }\n'
        '  else if (ret > 0)\n'
        '    {\n'
        '      ret = -EIO;\n'
        '    }\n',
        '  host->card_irq_signal = 0;\n'
        '  host->function_irq_enabled = false;\n'
        '  host->card_irq_pending = false;\n'
        '  host->irq_enabled = false;\n',
    ),
    'recover-close-skips-cccr-readback': (
        '          if (ret == 0 && (flags8 != 0 || enabled != 0))\n'
        '            {\n'
        '              ret = -EIO;\n'
        '            }\n',
        '',
    ),
    'recover-close-skips-irq-mask-check': (
        '      if ((signal & SDHCI_INT_CARD_INT) != 0 ||\n'
        '          (status_enable & SDHCI_INT_CARD_INT) != 0)\n'
        '        {\n'
        '          ret = -EIO;\n'
        '        }\n',
        '      (void)signal;\n',
    ),
    'card-interrupt-isr-leaves-signal-enabled': (
        '      masked &= ~SDHCI_INT_CARD_INT;\n'
        '      host->card_irq_pending = true;\n',
        '      host->card_irq_pending = true;\n',
    ),
    'function-ack-skips-signal-readback': (
        '      sdhci_write(host, SDHCI_SIGNAL_ENABLE, armed);\n'
        '      if ((sdhci_read(host, SDHCI_SIGNAL_ENABLE) &\n'
        '           SDHCI_INT_CARD_INT) != 0)\n',
        '      sdhci_write(host, SDHCI_SIGNAL_ENABLE, armed);\n'
        '      if (1)\n',
    ),
    'card-interrupt-skips-function-wake': (
        '  if (function_notify && host->event.function_notify != NULL)\n',
        '  if (function_notify && host->event.function_notify != NULL && 0)\n',
    ),
    'command-completion-calls-function-wake': (
        '  if (notify && !host->irq_notified)\n'
        '    {\n'
        '      host->irq_notified = true;\n'
        '      ret = host->event.notify(host->event.context);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          host->irq_error = ret;\n'
        '        }\n'
        '    }\n'
        '  if (function_notify && host->event.function_notify != NULL)\n',
        '  if (notify && !host->irq_notified)\n'
        '    {\n'
        '      host->irq_notified = true;\n'
        '      ret = host->event.notify(host->event.context);\n'
        '      if (ret < 0)\n'
        '        {\n'
        '          host->irq_error = ret;\n'
        '        }\n'
        '    }\n'
        '  if (notify || function_notify)\n'
        '    {\n'
        '      if (host->event.function_notify != NULL)\n'
        '        {\n'
        '          ret = host->event.function_notify(host->event.context);\n'
        '          if (ret < 0 && host->irq_error == 0)\n'
        '            {\n'
        '              host->irq_error = ret;\n'
        '            }\n'
        '        }\n'
        '    }\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-sdhci-sdio-close-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing SDHCI SDIO mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
             '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
             '-I', str(root / 'tests/genet/include'), '-I', str(root),
             '-I', str(root / 'drivers/mmc'),
             str(root / 'tests/mmc/test_sdhci_sdio.c'), str(changed),
             '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'SDHCI SDIO mutation compile failed: {name}')
        result = subprocess.run(
            [str(binary)], stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if result.returncode == 0:
            raise SystemExit(f'SDHCI SDIO mutation not rejected: {name}')
print(f'SDHCI SDIO reverse controls rejected: {len(mutations)}')
PY

python3 - "${root}" <<'PY'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'drivers/mmc/sdhci_sdio_irq_close.c').read_text()
mutations = {
    'irq-close-unregisters-after-close-failure': (
        '  if (ret < 0)\n    {\n      return ret;\n    }\n  ret = unregister(context);',
        '  ret = unregister(context);',
    ),
    'irq-close-swaps-order': (
        '  int ret = host->irq_enabled ?\n'
        '            sdhci_sdio_recover_close(host) : 0;\n'
        '  if (ret < 0)\n'
        '    {\n'
        '      return ret;\n'
        '    }\n'
        '  ret = unregister(context);\n',
        '  int ret = unregister(context);\n'
        '  if (ret >= 0)\n'
        '    {\n'
        '      ret = sdhci_sdio_recover_close(host);\n'
        '    }\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-sdhci-irq-close-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing SDHCI IRQ close mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
             '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
             '-I', str(root / 'tests/genet/include'), '-I', str(root),
             '-I', str(root / 'tests/mmc'), '-I', str(root / 'drivers/mmc'),
             str(root / 'tests/mmc/test_sdhci_sdio_irq_close.c'),
             str(root / 'drivers/mmc/sdhci_sdio.c'), str(changed),
             '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'SDHCI IRQ close mutation compile failed: {name}')
        result = subprocess.run(
            [str(binary)], stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if result.returncode == 0:
            raise SystemExit(f'SDHCI IRQ close mutation not rejected: {name}')
print(f'SDHCI IRQ close reverse controls rejected: {len(mutations)}')
PY

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/netdev_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/mmc/test_shared_irq.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_mmc_irq.c" -o "${binary}"
"${binary}"
