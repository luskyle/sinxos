/****************************************************************************
 * kernel/arch/arm64/qemu/qemu_raspi4b_smp.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/stdint.h"

#include <arch/chip/chip.h>

#include "qemu_raspi4b_smp.h"

/****************************************************************************
 * Public Functions
 ****************************************************************************/

int qemu_raspi4b_spin_table_slot(uint32_t cpu, uint32_t configured_cpus,
                                 uintptr_t base, uintptr_t *slot)
{
  uintptr_t offset;

  if (slot == 0 || cpu == 0 || cpu >= configured_cpus ||
      cpu >= RASPI4B_CPUS || (base & (sizeof(uint64_t) - 1u)) != 0)
    {
      return -EINVAL;
    }

  if ((uintptr_t)cpu > (UINTPTR_MAX - base) / sizeof(uint64_t))
    {
      return -EOVERFLOW;
    }

  offset = (uintptr_t)cpu * sizeof(uint64_t);
  *slot = base + offset;
  return 0;
}
