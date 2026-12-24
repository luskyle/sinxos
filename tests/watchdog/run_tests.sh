#!/usr/bin/env bash
set -euo pipefail
unset CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH OBJC_INCLUDE_PATH

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
pm_binary="$(mktemp)"
device_binary="$(mktemp)"
watchdog_shell_binary="$(mktemp)"
trap 'rm -f -- "${binary}" "${pm_binary}" "${device_binary}" "${watchdog_shell_binary}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/watchdog/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/watchdog/test_bcm_pm_reset.c" \
  "${root}/drivers/watchdog/bcm_pm_reset.c" -o "${binary}"
"${binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/watchdog/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/watchdog/test_pm_wdt.c" \
  "${root}/drivers/watchdog/bcm2835_pm_wdt.c" -o "${pm_binary}"
"${pm_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/watchdog/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/watchdog/test_pm_wdt_device.c" \
  "${root}/drivers/watchdog/bcm2835_pm_wdt.c" \
  "${root}/drivers/watchdog/bcm2835_pm_wdt_dev.c" -o "${device_binary}"
"${device_binary}"

gcc -std=c11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
  -fno-omit-frame-pointer -I"${root}/tests/watchdog/shell_include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  -I"${root}/bsp/arm64/raspi4b/src" \
  "${root}/tests/watchdog/test_watchdog_shell.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_watchdog_shell.c" \
  -o "${watchdog_shell_binary}"
"${watchdog_shell_binary}"

python3 - "${root}" "${watchdog_shell_binary}.mutations" <<'PY'
import subprocess
import sys
from pathlib import Path
root = Path(sys.argv[1])
out = Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
source = (root / 'bsp/arm64/raspi4b/src/raspi4b_watchdog_shell.c').read_text()
mutations = {
    'accept-watchdog-timeout-below-one-second': (
        '  if (ret < 0 || timeout < 1000u || timeout > WDT_SHELL_MAX_TIMEOUT_MS)',
        '  if (ret < 0 || timeout > WDT_SHELL_MAX_TIMEOUT_MS)',
    ),
    'accept-too-many-watchdog-feeds': (
        '  if (parse_u32(argv[2], &count) < 0 || count == 0u ||\n      count > WDT_SHELL_MAX_FEEDS)',
        '  if (parse_u32(argv[2], &count) < 0 || count == 0u)',
    ),
    'skip-watchdog-stop-on-close': (
        '      ret = file_ioctl(&g_file, WDIOC_STOP, 0);',
        '      ret = 0;',
    ),
    'skip-watchdog-feed': (
        '      ret = file_ioctl(&g_file, WDIOC_KEEPALIVE, 0);',
        '      ret = 0;',
    ),
}
for name, (old, new) in mutations.items():
    if source.count(old) != 1:
        raise SystemExit(f'missing watchdog shell mutation anchor: {name}')
    mutated = out / f'{name}.c'
    binary = out / name
    mutated.write_text(source.replace(old, new, 1))
    build = subprocess.run(
        ['gcc', '-std=c11', '-g', '-Wall', '-Wextra', '-Werror',
         '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
         '-I', str(root / 'tests/watchdog/shell_include'),
         '-I', str(root / 'tests/genet/include'), '-I', str(root),
         '-I', str(root / 'bsp/arm64/raspi4b/src'),
         str(root / 'tests/watchdog/test_watchdog_shell.c'),
         str(mutated), '-o', str(binary)],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if build.returncode != 0:
        sys.stdout.buffer.write(build.stdout)
        raise SystemExit(f'watchdog shell mutation compile failed: {name}')
    result = subprocess.run([str(binary)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if result.returncode == 0:
        raise SystemExit(f'watchdog shell mutation was not rejected: {name}')
print(f'Watchdog shell reverse controls rejected: {len(mutations)}')
PY

gcc -std=c11 -Wall -Wextra -Werror -g \
  -DCONFIG_BCM2835_PM_WDT_GUARD \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/watchdog/guard_include" \
  -I"${root}/tests/watchdog/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/watchdog/test_pm_guard.c" \
  "${root}/drivers/watchdog/bcm2835_pm_guard.c" \
  "${root}/drivers/watchdog/bcm2835_pm_wdt.c" \
  "${root}/drivers/watchdog/bcm_pm_reset.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_watchdog_test.c" \
  "${root}/drivers/watchdog/bcm2835_pm_wdt_dev.c" -o "${device_binary}"
"${device_binary}"
