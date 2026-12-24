#!/usr/bin/env bash
set -euo pipefail
unset CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH OBJC_INCLUDE_PATH

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
trap 'rm -f -- "${binary}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_bcmf_sdio_bus.c" \
  "${root}/drivers/wireless/bcmf_sdio_bus.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_bcmf_sdio_interrupt.c" \
  "${root}/drivers/wireless/bcmf_sdio_interrupt.c" -o "${binary}"
python3 - "${root}" <<'PY'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'drivers/wireless/bcmf_sdio_interrupt.c').read_text()
mutations = {
    'sdio-interrupt-ignores-function-pending': (
        '  if ((pending & ((1u << BCMF_SDIO_IRQ_FUNC1) |\n'
        '                  (1u << BCMF_SDIO_IRQ_FUNC2))) != 0 &&\n'
        '      (status & mask) != 0)\n',
        '  if ((status & mask) != 0)\n',
    ),
    'sdio-interrupt-ignores-device-status': (
        '  if ((pending & ((1u << BCMF_SDIO_IRQ_FUNC1) |\n'
        '                  (1u << BCMF_SDIO_IRQ_FUNC2))) != 0 &&\n'
        '      (status & mask) != 0)\n',
        '  if ((pending & ((1u << BCMF_SDIO_IRQ_FUNC1) |\n'
        '                  (1u << BCMF_SDIO_IRQ_FUNC2))) != 0)\n',
    ),
    'sdio-interrupt-ack-clears-all': (
        '                          interrupt->pending);\n',
        '                          0xffffffffu);\n',
    ),
    'sdio-interrupt-latches-unqualified-status': (
        '  if ((pending & ((1u << BCMF_SDIO_IRQ_FUNC1) |\n'
        '                  (1u << BCMF_SDIO_IRQ_FUNC2))) != 0 &&\n'
        '      (status & mask) != 0)\n'
        '    {\n'
        '      interrupt->pending = status & mask;\n'
        '      *function_pending = true;\n'
        '      return 1;\n'
        '    }\n'
        '  interrupt->pending = 0;\n'
        '  *function_pending = false;\n'
        '  return 0;\n',
        '  interrupt->pending = status;\n'
        '  *function_pending = (pending & ((1u << BCMF_SDIO_IRQ_FUNC1) |\n'
        '                      (1u << BCMF_SDIO_IRQ_FUNC2))) != 0 &&\n'
        '                      (status & mask) != 0;\n'
        '  return *function_pending ? 1 : 0;\n',
    ),
    'sdio-interrupt-rearms-host-before-device-clear': (
        '  ret = bcmf_sdio_write32(interrupt->bus, interrupt->status_address,\n'
        '                          interrupt->pending);\n',
        '  if (sdhci_sdio_function_irq_ack(interrupt->bus->host) < 0)\n'
        '    {\n'
        '      return -EUCLEAN;\n'
        '    }\n'
        '  ret = bcmf_sdio_write32(interrupt->bus, interrupt->status_address,\n'
        '                          interrupt->pending);\n',
    ),
    'sdio-interrupt-ignores-host-mask': (
        '  if ((pending & ((1u << BCMF_SDIO_IRQ_FUNC1) |\n'
        '                  (1u << BCMF_SDIO_IRQ_FUNC2))) != 0 &&\n'
        '      (status & mask) != 0)\n'
        '    {\n'
        '      interrupt->pending = status & mask;\n',
        '  if ((pending & ((1u << BCMF_SDIO_IRQ_FUNC1) |\n'
        '                  (1u << BCMF_SDIO_IRQ_FUNC2))) != 0 && status != 0)\n'
        '    {\n'
        '      interrupt->pending = status;\n',
    ),
    'sdio-stop-leaves-partial-mask-armable': (
        '  if (!interrupt->armed && !interrupt->enabled)\n',
        '  if (!interrupt->armed)\n',
    ),
    'sdio-stop-disables-cccr-without-armed-state': (
        '  if (interrupt->armed)\n'
        '    {\n'
        '      ret = sdhci_sdio_disable_function_irq(interrupt->bus->host,\n'
        '                                            BCMF_SDIO_IRQ_FUNC2);\n'
        '      if (ret == 0)\n'
        '        {\n'
        '          ret = sdhci_sdio_disable_function_irq(interrupt->bus->host,\n'
        '                                                BCMF_SDIO_IRQ_FUNC1);\n'
        '        }\n'
        '    }\n',
        '  ret = sdhci_sdio_disable_function_irq(interrupt->bus->host, 2u);\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-bcmf-sdio-intr-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing BCMF interrupt mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
             '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
             '-I', str(root / 'tests/genet/include'), '-I', str(root),
             '-I', str(root / 'drivers/wireless'),
             str(root / 'tests/wireless/test_bcmf_sdio_interrupt.c'),
             str(changed), '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'BCMF interrupt mutation compile failed: {name}')
        result = subprocess.run(
            [str(binary)], stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if result.returncode == 0:
            raise SystemExit(f'BCMF interrupt mutation not rejected: {name}')
print(f'BCMF SDIO interrupt reverse controls rejected: {len(mutations)}')
PY
"${binary}"
for guard in 0 1; do
options=()
if [[ "${guard}" == 1 ]]; then options+=(-DCONFIG_BCM2835_PM_WDT_GUARD); fi
gcc -std=c11 -Wall -Wextra -Werror -g "${options[@]}" \
  -DCONFIG_RASPI4B_SD_DMA \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/wireless/runtime_include" \
  -I"${root}/tests/watchdog/include" -I"${root}/tests/thermal/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_raspi4b_wifi_transport.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_wifi_transport.c" -o "${binary}"
"${binary}"
done
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/wireless/netdev_include" \
  -I"${root}/tests/genet/netdev_include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  "${root}/tests/wireless/test_raspi4b_wifi.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_wifi.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_bdc.c" \
  "${root}/drivers/wireless/bcmf_bdc.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_firmware.c" \
  "${root}/drivers/wireless/bcmf_firmware.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_sdpcm.c" \
  "${root}/drivers/wireless/bcmf_sdpcm.c" \
  "${root}/drivers/wireless/bcmf_bdc.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_clm.c" \
  "${root}/drivers/wireless/bcmf_clm.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_scan.c" \
  "${root}/drivers/wireless/bcmf_scan.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/wireless/test_station.c" \
  "${root}/drivers/wireless/bcmf_station.c" -o "${binary}"
"${binary}"
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/wireless/netdev_include" \
  -I"${root}/tests/genet/netdev_include" -I"${root}/tests/genet/include" \
  -I"${root}" \
  "${root}/tests/wireless/test_netdev.c" \
  "${root}/drivers/wireless/bcmf_netdev.c" \
  "${root}/drivers/wireless/bcmf_station.c" -o "${binary}"
"${binary}"
python3 - "${root}" <<'PY'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'drivers/wireless/bcmf_netdev.c').read_text()
mutations = {
    'worker-skips-stale-irq-rearm': (
        '      bool woke = false;\n'
        '      irqstate_t irqflags = enter_critical_section();\n'
        '      if (priv->irq_wake)\n'
        '        {\n'
        '          woke = true;\n'
        '        }\n'
        '      leave_critical_section(irqflags);\n',
        '      bool woke = false;\n'
        '      (void)woke;\n',
    ),
    'worker-always-rearms-without-irq': (
        '      if (ret == 0 && woke && !interrupt_pending &&\n'
        '          priv->config.irq.rearm != NULL)\n',
        '      if (ret == 0 && (woke || true) && !interrupt_pending &&\n'
        '          priv->config.irq.rearm != NULL)\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-bcmf-netdev-irq-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing BCMF netdev mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
             '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
             '-I', str(root / 'tests/wireless/netdev_include'),
             '-I', str(root / 'tests/genet/netdev_include'),
             '-I', str(root / 'tests/genet/include'),
             '-I', str(root),
             '-I', str(root / 'drivers/wireless'),
             str(root / 'tests/wireless/test_netdev.c'),
             str(root / 'drivers/wireless/bcmf_station.c'), str(changed),
             '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'BCMF netdev mutation compile failed: {name}')
        result = subprocess.run([str(binary)], stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL)
        if result.returncode == 0:
            raise SystemExit(f'BCMF netdev mutation not rejected: {name}')
print(f'BCMF netdev interrupt reverse controls rejected: {len(mutations)}')
PY
