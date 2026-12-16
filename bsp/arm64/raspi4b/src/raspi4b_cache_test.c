/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_cache_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/arm64/arm64_mmu.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/cache.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#if !defined(CONFIG_ARCH_DCACHE) || !defined(CONFIG_ARCH_ICACHE)
#  error "Cache diagnostic requires ARM64 cache maintenance support"
#endif

#define CACHE_TEST_SIZE 2048u

static volatile unsigned char g_cache_test[CACHE_TEST_SIZE]
  __attribute__((aligned(CACHE_TEST_SIZE)));

int raspi4b_cache_geometry_selftest(unsigned long *expected,
                                    unsigned long *observed)
{
  irqstate_t flags;
  uint64_t saved;
  uint64_t ccsidr;
  uint64_t selected;
  unsigned long size;
  unsigned long result;

  if (expected == NULL || observed == NULL)
    {
      return -EINVAL;
    }

  flags = up_irq_save();
  saved = read_sysreg(csselr_el1);
  write_sysreg(0, csselr_el1);
  ARM64_ISB();
  ccsidr = read_sysreg(ccsidr_el1);
  size = (((ccsidr >> CCSIDR_EL1_SETS_SHIFT) & CCSIDR_EL1_SETS_MASK) + 1) *
         (((ccsidr >> CCSIDR_EL1_WAYS_SHIFT) & CCSIDR_EL1_WAYS_MASK) + 1) *
         (1ul << ((ccsidr & CCSIDR_EL1_LN_SZ_MASK) + 4));
  write_sysreg(2, csselr_el1);
  ARM64_ISB();
  result = up_get_dcache_size();
  selected = read_sysreg(csselr_el1);
  write_sysreg(saved, csselr_el1);
  ARM64_ISB();
  up_irq_restore(flags);

  *expected = size;
  *observed = result;
  return result == size && selected == 2 ? 0 : -EIO;
}

int raspi4b_cache_selftest(unsigned int *line_size, uintptr_t *address,
                           size_t *length)
{
  size_t size;
  size_t i;
  uintptr_t start = (uintptr_t)g_cache_test;

  if (line_size == NULL || address == NULL || length == NULL)
    {
      return -EINVAL;
    }

  if ((read_sysreg(sctlr_el1) & SCTLR_C_BIT) == 0)
    {
      return -ENODEV;
    }

  size = up_get_dcache_linesize();
  if (size == 0 || size > CACHE_TEST_SIZE || (size & (size - 1)) != 0 ||
      CACHE_TEST_SIZE % size != 0)
    {
      return -ENOTSUP;
    }

  for (i = 0; i < CACHE_TEST_SIZE; i++)
    {
      g_cache_test[i] = (unsigned char)(i ^ 0xa5u);
    }

  up_clean_dcache(start, start + CACHE_TEST_SIZE);
  up_invalidate_dcache(start, start + CACHE_TEST_SIZE);
  for (i = 0; i < CACHE_TEST_SIZE; i++)
    {
      if (g_cache_test[i] != (unsigned char)(i ^ 0xa5u))
        {
          return -EIO;
        }
    }

  up_flush_dcache(start, start + CACHE_TEST_SIZE);
  for (i = 0; i < CACHE_TEST_SIZE; i++)
    {
      if (g_cache_test[i] != (unsigned char)(i ^ 0xa5u))
        {
          return -EIO;
        }
    }

  *line_size = (unsigned int)size;
  *address = start;
  *length = CACHE_TEST_SIZE;
  return 0;
}
