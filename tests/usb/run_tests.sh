#!/usr/bin/env bash
set -euo pipefail

# Keep host SDK headers out of the system compiler's model includes.
unset CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH OBJC_INCLUDE_PATH

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
hub_binary="$(mktemp)"
board_binary="$(mktemp)"
port_binary="$(mktemp)"
child_binary="$(mktemp)"
reset_binary="$(mktemp)"
close_binary="$(mktemp)"
interrupt_binary="$(mktemp)"
interrupt_cancel_binary="$(mktemp)"
interrupt_stall_binary="$(mktemp)"
config_binary="$(mktemp)"
config_xhci_binary="$(mktemp)"
hid_config_binary="$(mktemp)"
hid_boot_binary="$(mktemp)"
ep0_binary="$(mktemp)"
quiesce_binary="$(mktemp)"
bot_binary="$(mktemp)"
msc_binary="$(mktemp)"
block_binary="$(mktemp)"
owner_binary="$(mktemp)"
trap 'rm -f -- "${binary}" "${hub_binary}" "${board_binary}" "${port_binary}" "${child_binary}" "${reset_binary}" "${close_binary}" "${interrupt_binary}" "${interrupt_cancel_binary}" "${interrupt_stall_binary}" "${config_binary}" "${config_xhci_binary}" "${hid_config_binary}" "${hid_boot_binary}" "${ep0_binary}" "${quiesce_binary}" "${bot_binary}" "${msc_binary}" "${block_binary}" "${owner_binary}"' EXIT
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_xhci.c" \
  "${root}/drivers/usb/xhci.c" -o "${binary}"
"${binary}"

python3 - "${root}" <<'PY'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'drivers/usb/xhci.c').read_text()
compiler = [
    'gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
    '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
    '-I', str(root / 'tests/genet/include'), '-I', str(root),
    '-I', str(root / 'drivers/usb'),
]
mutations = {
    'interrupter-accept-no-ip': (
        '  if ((value & XHCI_IMAN_IP) == 0)\n'
        '    {\n'
        '      return -EAGAIN;\n'
        '    }\n',
        '',
    ),
    'interrupter-enable-skips-ie': (
        '  value = enable ? value | XHCI_IMAN_IE : value & ~XHCI_IMAN_IE;\n',
        '  value = value;\n',
    ),
    'interrupter-acknowledge-clears-ie': (
        '  xhci_write32(xhci, xhci->rt_base, XHCI_RT_IMAN,\n'
        '               value | XHCI_IMAN_IP);\n',
        '  xhci_write32(xhci, xhci->rt_base, XHCI_RT_IMAN,\n'
        '               (value | XHCI_IMAN_IP) & ~XHCI_IMAN_IE);\n',
    ),
    'interrupter-skip-readback': (
        '  return ((after & XHCI_IMAN_IE) != 0) == enable ? 0 : -EIO;\n',
        '  (void)after;\n'
        '  return 0;\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-xhci-intr-mutation-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing xHCI interrupter mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            compiler + [str(root / 'tests/usb/test_xhci.c'), str(changed),
                        '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'xHCI interrupter mutation compile failed: {name}')
        result = subprocess.run(
            [str(binary)], stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if result.returncode == 0:
            raise SystemExit(f'xHCI interrupter mutation not rejected: {name}')
print(f'xHCI interrupter reverse controls rejected: {len(mutations)}')
PY

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_xhci_interrupt.c" \
  "${root}/drivers/usb/xhci.c" -o "${interrupt_binary}"
"${interrupt_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_xhci_interrupt_cancel.c" \
  "${root}/drivers/usb/xhci.c" -o "${interrupt_cancel_binary}"
"${interrupt_cancel_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_xhci_interrupt_stall.c" \
  "${root}/drivers/usb/xhci.c" -o "${interrupt_stall_binary}"
"${interrupt_stall_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_xhci_port_power.c" \
  "${root}/drivers/usb/xhci.c" -o "${port_binary}"
"${port_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_xhci_port_change.c" \
  "${root}/drivers/usb/xhci.c" -o "${port_binary}"
"${port_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_xhci_bulk_reset.c" \
  "${root}/drivers/usb/xhci.c" -o "${reset_binary}"
"${reset_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_xhci_bulk_close.c" \
  "${root}/drivers/usb/xhci.c" -o "${close_binary}"
"${close_binary}"

python3 - "${root}" <<'PY'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
test = root / 'tests/usb/test_xhci_bulk_close.c'
source_path = root / 'drivers/usb/xhci.c'
source = source_path.read_text()
close_begin = source.index('int xhci_bulk_close(')
close_end = source.index('\nstatic int xhci_ep0_expect_stopped', close_begin)
close_source = source[close_begin:close_end]
compiler = [
    'gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
    '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
    '-I', str(root / 'tests/genet/include'), '-I', str(root),
    '-I', str(root / 'drivers/usb'),
]
mutations = {
    'skip-endpoint-ownership-check': (
        '  if (device == NULL || !xhci_device_owned(device) ||\n'
        '      endpoint->id < 2u || endpoint->id >= 32u ||\n'
        '      device->bulk[endpoint->id] != endpoint)\n'
        '    {\n'
        '      return -ENODEV;\n'
        '    }',
        '  if (device == NULL || !xhci_device_owned(device) ||\n'
        '      false)\n'
        '    {\n'
        '      return -ENODEV;\n'
        '    }',
    ),
    'skip-stopped-verification': (
        '      if (ret == 0)\n        {\n          ret = xhci_bulk_expect_state(endpoint, 3u);\n        }',
        '      if (ret == 0)\n        {\n          ret = 0;\n        }',
    ),
    'accept-disabled-before-drop': (
        '      ret = xhci_bulk_expect_state(endpoint, 0u);',
        '      ret = 0;',
    ),
    'retain-removed-endpoint': (
        '      device->bulk[endpoint->id] = NULL;\n      memset(endpoint, 0, sizeof(*endpoint));',
        '      memset(endpoint, 0, sizeof(*endpoint));',
    ),
    'clear-data-before-drop': (
        '  if (ret == 0)\n    {\n      ret = xhci_bulk_configure(endpoint, false);\n    }',
        '  if (ret == 0)\n    {\n      memset(&endpoint->retained_data, 0, sizeof(endpoint->retained_data));\n      ret = xhci_bulk_configure(endpoint, false);\n    }',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-xhci-close-mutation-') as work:
    for name, (old, new) in mutations.items():
        if close_source.count(old) != 1:
            raise SystemExit(f'missing xHCI close mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(
            source[:close_begin]
            + close_source.replace(old, new, 1)
            + source[close_end:]
        )
        build = subprocess.run(
            compiler + [str(test), str(changed), '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        )
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'xHCI close mutation compile failed: {name}')
        result = subprocess.run(
            [str(binary)], stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if result.returncode == 0:
            raise SystemExit(f'xHCI close mutation not rejected: {name}')
print(f'xHCI bulk close reverse controls rejected: {len(mutations)}')
PY

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_xhci_bulk_quiesce.c" \
  "${root}/drivers/usb/xhci.c" -o "${quiesce_binary}"
"${quiesce_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_xhci_ep0_stall.c" \
  "${root}/drivers/usb/xhci.c" -o "${ep0_binary}"
"${ep0_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_usb_config.c" \
  "${root}/drivers/usb/usb_config.c" -o "${config_binary}"
"${config_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_usb_hid_config.c" \
  "${root}/drivers/usb/usb_config.c" -o "${hid_config_binary}"
"${hid_config_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_usb_hid_boot.c" \
  "${root}/drivers/usb/usb_hid_boot.c" \
  "${root}/drivers/usb/usb_config.c" \
  "${root}/drivers/usb/xhci.c" -o "${hid_boot_binary}"
"${hid_boot_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/usb/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_raspi4b_usb_hid.c" \
  "${root}/tests/usb/owner_fixture.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_owner.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_dma.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_usb_hid.c" \
  "${root}/drivers/usb/usb_hid_boot.c" \
  "${root}/drivers/usb/usb_config.c" \
  "${root}/drivers/usb/xhci.c" -o "${hid_boot_binary}"
"${hid_boot_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_xhci_bulk_config.c" \
  "${root}/drivers/usb/xhci.c" \
  "${root}/drivers/usb/usb_config.c" -o "${config_xhci_binary}"
"${config_xhci_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_usb_bot.c" \
  "${root}/drivers/usb/xhci.c" \
  "${root}/drivers/usb/usb_config.c" \
  "${root}/drivers/usb/usb_bot.c" -o "${bot_binary}"
"${bot_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_usb_msc.c" \
  "${root}/drivers/usb/xhci.c" \
  "${root}/drivers/usb/usb_config.c" \
  "${root}/drivers/usb/usb_bot.c" \
  "${root}/drivers/usb/usb_msc.c" \
  "${root}/drivers/storage/scsi.c" -o "${msc_binary}"
"${msc_binary}"

for large in 0 1; do
  options=()
  if [[ "${large}" == 1 ]]; then options+=(-DTEST_FS_LARGEFILE); fi
  gcc -std=c11 -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    "${options[@]}" -I"${root}/tests/storage/include" \
    -I"${root}/tests/genet/include" -I"${root}" \
    "${root}/tests/usb/test_usb_msc_block.c" \
    "${root}/drivers/usb/xhci.c" \
    "${root}/drivers/usb/usb_config.c" \
    "${root}/drivers/usb/usb_bot.c" \
    "${root}/drivers/usb/usb_msc.c" \
    "${root}/drivers/storage/scsi.c" \
    "${root}/drivers/storage/scsi_block.c" -o "${block_binary}"
  "${block_binary}"
done

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_usb_hub.c" \
  "${root}/drivers/usb/usb_hub.c" -o "${hub_binary}"
"${hub_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_usb_hub_ports.c" \
  "${root}/drivers/usb/usb_hub.c" -o "${port_binary}"
"${port_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/usb/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_raspi4b_xhci_owner.c" \
  "${root}/tests/usb/owner_fixture.c" -o "${owner_binary}"
"${owner_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/usb/shell_include" -I"${root}/tests/thermal/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_raspi4b_hid_runtime_boot.c" -o "${owner_binary}"
"${owner_binary}"

for protocol in 1 2; do
  gcc -std=c11 -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    -DTEST_HID_PROTOCOL="${protocol}" -I"${root}/tests/usb/shell_include" \
    -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" -I"${root}" \
    "${root}/tests/usb/test_raspi4b_usb_hid_boot.c" -o "${owner_binary}"
  "${owner_binary}"
done

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -DCONFIG_DEVICEIO_BASEADDR=0xfe000000u \
  -DRASPI4B_PCIE_CPU_WINDOW_BASE=0x600000000ull \
  -DRASPI4B_PCIE_CPU_WINDOW_SIZE=0x10000u \
  -I"${root}/tests/usb/include" -I"${root}/tests/thermal/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_raspi4b_usb_hid_diagnostic.c" \
  "${root}/tests/usb/owner_fixture.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_owner.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_dma.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_usb_hid.c" \
  "${root}/drivers/usb/usb_hid_boot.c" \
  "${root}/drivers/usb/xhci.c" \
  "${root}/drivers/usb/usb_config.c" \
  "${root}/drivers/usb/usb_hub.c" -o "${owner_binary}"
"${owner_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -DCONFIG_BCM2835_PM_WDT_GUARD \
  -DCONFIG_DEVICEIO_BASEADDR=0xfe000000u \
  -DRASPI4B_PCIE_CPU_WINDOW_BASE=0x600000000ull \
  -DRASPI4B_PCIE_CPU_WINDOW_SIZE=0x10000u \
  -I"${root}/tests/usb/include" -I"${root}/tests/thermal/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_raspi4b_usb_hid_guard.c" \
  "${root}/tests/usb/owner_fixture.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_owner.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_dma.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_usb_hid.c" \
  "${root}/drivers/usb/usb_hid_boot.c" \
  "${root}/drivers/usb/xhci.c" \
  "${root}/drivers/usb/usb_config.c" \
  "${root}/drivers/usb/usb_hub.c" \
  "${root}/drivers/watchdog/bcm2835_pm_guard.c" \
  "${root}/drivers/watchdog/bcm2835_pm_wdt.c" -o "${owner_binary}"
"${owner_binary}"

for large in 0 1; do
  options=()
  if [[ "${large}" == 1 ]]; then options+=(-DTEST_FS_LARGEFILE); fi
  gcc -std=c11 -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    "${options[@]}" -I"${root}/tests/usb/include" \
    -I"${root}/tests/storage/include" -I"${root}/tests/genet/include" -I"${root}" \
    "${root}/tests/usb/test_raspi4b_xhci_owner_block.c" \
    "${root}/tests/usb/owner_fixture.c" \
    "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_owner.c" \
    "${root}/drivers/storage/scsi.c" \
    "${root}/drivers/storage/scsi_block.c" -o "${owner_binary}"
  "${owner_binary}"
done

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -DCONFIG_DEVICEIO_BASEADDR=0xfe000000u \
  -DRASPI4B_PCIE_CPU_WINDOW_BASE=0x600000000ull \
  -DRASPI4B_PCIE_CPU_WINDOW_SIZE=0x10000u \
  -I"${root}/tests/usb/include" -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_raspi4b_xhci.c" \
  "${root}/tests/usb/owner_fixture.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_owner.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_dma.c" \
  "${root}/drivers/usb/usb_hub.c" -o "${board_binary}"
"${board_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -DCONFIG_DEVICEIO_BASEADDR=0xfe000000u \
  -DRASPI4B_PCIE_CPU_WINDOW_BASE=0x600000000ull \
  -DRASPI4B_PCIE_CPU_WINDOW_SIZE=0x10000u \
  -I"${root}/tests/usb/include" -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_raspi4b_xhci_hub.c" \
  "${root}/tests/usb/owner_fixture.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_owner.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_dma.c" \
  "${root}/drivers/usb/usb_hub.c" -o "${child_binary}"
"${child_binary}"

# Pure BSP DMA aperture arithmetic, then the actual resident storage session
# through production SCSI/MSC/BOT/xHCI and the production BSP owner.
gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_raspi4b_xhci_dma.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_dma.c" -o "${owner_binary}"
"${owner_binary}"

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/usb/include" -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_raspi4b_usb_storage.c" \
  "${root}/tests/usb/owner_fixture.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_owner.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_dma.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_usb_storage.c" \
  "${root}/drivers/usb/xhci.c" \
  "${root}/drivers/usb/usb_config.c" \
  "${root}/drivers/usb/usb_bot.c" \
  "${root}/drivers/usb/usb_msc.c" \
  "${root}/drivers/storage/scsi.c" -o "${owner_binary}"
"${owner_binary}"

for crc in 0 1; do
  options=()
  if [[ "${crc}" == 1 ]]; then options+=(-DCONFIG_RASPI4B_USB_STORAGE_VERIFY_CRC=1); fi
  gcc -std=c11 -Wall -Wextra -Werror -g \
    -fsanitize=address,undefined -fno-omit-frame-pointer \
    "${options[@]}" -I"${root}/tests/usb/shell_include" \
    -I"${root}/tests/thermal/include" -I"${root}/tests/genet/include" -I"${root}" \
    "${root}/tests/usb/test_raspi4b_usb_storage_boot.c" -o "${owner_binary}"
  "${owner_binary}"
done

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -DCONFIG_DEVICEIO_BASEADDR=0xfe000000u \
  -DRASPI4B_PCIE_CPU_WINDOW_BASE=0x600000000ull \
  -DRASPI4B_PCIE_CPU_WINDOW_SIZE=0x10000u \
  -I"${root}/tests/usb/include" -I"${root}/tests/thermal/include" \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/usb/test_raspi4b_usb_storage_diagnostic.c" \
  "${root}/tests/usb/owner_fixture.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_owner.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_xhci_dma.c" \
  "${root}/bsp/arm64/raspi4b/src/raspi4b_usb_storage.c" \
  "${root}/drivers/usb/xhci.c" \
  "${root}/drivers/usb/usb_config.c" \
  "${root}/drivers/usb/usb_hub.c" \
  "${root}/drivers/usb/usb_bot.c" \
  "${root}/drivers/usb/usb_msc.c" \
  "${root}/drivers/storage/scsi.c" -o "${owner_binary}"
"${owner_binary}"
