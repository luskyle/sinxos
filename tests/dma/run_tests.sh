#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
binary="$(mktemp)"
trap 'rm -f -- "${binary}"' EXIT

gcc -std=c11 -Wall -Wextra -Werror -g \
  -fsanitize=address,undefined -fno-omit-frame-pointer \
  -I"${root}/tests/genet/include" -I"${root}" \
  "${root}/tests/dma/test_dma.c" \
  "${root}/drivers/dma/bcm2835_dma.c" -o "${binary}"
"${binary}"

python3 - "${root}" <<'PY2'
import pathlib
import subprocess
import sys
import tempfile

root = pathlib.Path(sys.argv[1])
source = (root / 'drivers/dma/bcm2835_dma.c').read_text()
mutations = {
    'dma-irq-forgets-notify': (
        '  channel->irq_count++;\n'
        '  ret = channel->event.notify(channel->event.context);\n',
        '  channel->irq_count++;\n'
        '  ret = 0;\n',
    ),
    'dma-irq-trusts-incomplete-address': (
        '  channel->irq_complete = channel->last_addr == 0;\n',
        '  channel->irq_complete = true;\n',
    ),
    'dma-wait-skips-reset': (
        '    {\n'
        '      int reset = bcm2835_dma_channel_reset(channel);\n',
        '    {\n'
        '      int reset = 0; (void)channel;\n',
    ),
    'dma-reset-skips-event-lock': (
        '      flags = channel->event.lock(channel->event.context);\n'
        '      ret = dma_channel_reset_locked(channel);\n',
        '      flags = 0;\n'
        '      ret = dma_channel_reset_locked(channel);\n',
    ),
    'dma-start-skips-event-lock': (
        '  flags = channel->event.lock(channel->event.context);\n'
        '  putreg32(control_block_dma, channel->base + DMA_ADDR);\n',
        '  flags = 0;\n'
        '  putreg32(control_block_dma, channel->base + DMA_ADDR);\n',
    ),
    'dma-sg-links-final-block': (
        '      control_blocks[i].next = i + 1u == count ? 0u :\n',
        '      control_blocks[i].next = i + 1u == count ? first_control_block_dma :\n',
    ),
    'dma-sg-enables-each-block-irq': (
        '      if (i + 1u == count)\n'
        '        {\n'
        '          control_blocks[i].info |= DMA_TI_INT_EN;\n'
        '        }\n',
        '      control_blocks[i].info |= DMA_TI_INT_EN;\n',
    ),
    'dma-sg-skips-destination-invalidate': (
        '          for (unsigned int i = 0; i < count; i++)\n'
        '            {\n'
        '              up_invalidate_dcache(\n'
        '                (uintptr_t)segments[i].destination,\n'
        '                (uintptr_t)segments[i].destination + segments[i].length);\n'
        '            }\n'
        '          return 0;\n',
        '          return 0;\n',
    ),
    'dma-sg-accepts-overlapping-destinations': (
        '              dma_ranges_overlap(segments[i].destination_dma,\n'
        '                                 segments[i].length,\n'
        '                                 segments[j].destination_dma,\n'
        '                                 segments[j].length))\n',
        '              0)\n',
    ),
}
with tempfile.TemporaryDirectory(prefix='sinxos-bcm2835-dma-') as work:
    for name, (old, new) in mutations.items():
        if source.count(old) != 1:
            raise SystemExit(f'missing DMA mutation anchor: {name}')
        changed = pathlib.Path(work) / f'{name}.c'
        binary = pathlib.Path(work) / name
        changed.write_text(source.replace(old, new, 1))
        build = subprocess.run(
            ['gcc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-g',
             '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
             '-I', str(root / 'tests/genet/include'), '-I', str(root),
             '-I', str(root / 'drivers/dma'),
             str(root / 'tests/dma/test_dma.c'), str(changed),
             '-o', str(binary)],
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if build.returncode != 0:
            sys.stdout.buffer.write(build.stdout)
            raise SystemExit(f'DMA mutation compile failed: {name}')
        result = subprocess.run([str(binary)], stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL)
        if result.returncode == 0:
            raise SystemExit(f'DMA mutation not rejected: {name}')
print(f'BCM2835 DMA reverse controls rejected: {len(mutations)}')
PY2
