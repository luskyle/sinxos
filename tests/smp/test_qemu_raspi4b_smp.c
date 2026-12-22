/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>

#include <arch/chip/chip.h>
#include "qemu_raspi4b_smp.h"

static int release_cpu(uintptr_t base, uint32_t cpu, uint32_t configured,
                       uintptr_t value)
{
  uintptr_t address;
  int ret = qemu_raspi4b_spin_table_slot(cpu, configured, base, &address);

  if (ret == 0)
    {
      *(uint64_t *)address = value;
    }

  return ret;
}

int main(void)
{
  uint64_t table[4] = { 0x1111111111111111ull, 0x2222222222222222ull,
                        0x3333333333333333ull, 0x4444444444444444ull };
  uintptr_t slot = 0xdeadbeefu;
  uintptr_t base = (uintptr_t)table;
  uintptr_t unaligned;
  uint64_t expected[4];
  uint32_t cpu;

  assert(qemu_raspi4b_spin_table_slot(1, 4, base, &slot) == 0);
  assert(slot == base + 8u);
  assert(qemu_raspi4b_spin_table_slot(2, 4, base, &slot) == 0);
  assert(slot == base + 16u);
  assert(qemu_raspi4b_spin_table_slot(3, 4, base, &slot) == 0);
  assert(slot == base + 24u);
  assert(qemu_raspi4b_spin_table_slot(3, 5, base, &slot) == 0);
  assert(slot == base + 24u);

  assert(RASPI4B_CPUS == 4 && RASPI4B_SPIN_TABLE_BASE == 0xd8u);
  assert(qemu_raspi4b_spin_table_slot(1, 4, RASPI4B_SPIN_TABLE_BASE,
                                      &slot) == 0 && slot == 0xe0u);
  assert(qemu_raspi4b_spin_table_slot(2, 4, RASPI4B_SPIN_TABLE_BASE,
                                      &slot) == 0 && slot == 0xe8u);
  assert(qemu_raspi4b_spin_table_slot(3, 4, RASPI4B_SPIN_TABLE_BASE,
                                      &slot) == 0 && slot == 0xf0u);
  assert(release_cpu(base, 1, 4, 0xabc1u) == 0);
  assert(release_cpu(base, 2, 4, 0xabc2u) == 0);
  assert(release_cpu(base, 3, 4, 0xabc3u) == 0);
  assert(table[0] == 0x1111111111111111ull && table[1] == 0xabc1u &&
         table[2] == 0xabc2u && table[3] == 0xabc3u);

  for (cpu = 0; cpu < 4; cpu++)
    {
      expected[cpu] = table[cpu];
    }

  slot = 0xdeadbeefu;
  assert(qemu_raspi4b_spin_table_slot(0, 4, base, &slot) == -EINVAL);
  assert(slot == 0xdeadbeefu);
  assert(qemu_raspi4b_spin_table_slot(4, 4, base, &slot) == -EINVAL);
  assert(slot == 0xdeadbeefu);
  assert(qemu_raspi4b_spin_table_slot(5, 8, base, &slot) == -EINVAL);
  assert(slot == 0xdeadbeefu);
  assert(qemu_raspi4b_spin_table_slot(1, 1, base, &slot) == -EINVAL);
  assert(slot == 0xdeadbeefu);
  assert(qemu_raspi4b_spin_table_slot(2, 2, base, &slot) == -EINVAL);
  assert(slot == 0xdeadbeefu);
  assert(qemu_raspi4b_spin_table_slot(3, 0, base, &slot) == -EINVAL);
  assert(slot == 0xdeadbeefu);
  assert(qemu_raspi4b_spin_table_slot(1, 4, base, 0) == -EINVAL);
  assert(qemu_raspi4b_spin_table_slot(UINT32_MAX, UINT32_MAX,
                                      base, &slot) == -EINVAL);
  assert(slot == 0xdeadbeefu);

  unaligned = base + 1u;
  assert(qemu_raspi4b_spin_table_slot(1, 4, unaligned, &slot) == -EINVAL);
  assert(slot == 0xdeadbeefu);

  assert(qemu_raspi4b_spin_table_slot(1, 4, UINTPTR_MAX - 7u,
                                      &slot) == -EOVERFLOW);
  assert(slot == 0xdeadbeefu);

  assert(release_cpu(base, 0, 4, 0xdead0u) == -EINVAL);
  assert(release_cpu(base, 4, 4, 0xdead4u) == -EINVAL);
  assert(release_cpu(base, 2, 2, 0xdead2u) == -EINVAL);
  assert(release_cpu(unaligned, 1, 4, 0xdeadau) == -EINVAL);
  assert(release_cpu(UINTPTR_MAX - 7u, 1, 4, 0xdeadbu) ==
         -EOVERFLOW);
  for (cpu = 0; cpu < 4; cpu++)
    {
      assert(table[cpu] == expected[cpu]);
    }

  return 0;
}
