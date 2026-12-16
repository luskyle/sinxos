/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_exception_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/arm64/arm64_fatal.h"
#include "sinxos/arch/arm64/irq.h"
#include "sinxos/errno.h"
#include "sinxos/stdint.h"

extern char raspi4b_brk_test_instruction[];

static volatile unsigned int g_brk_count;
static volatile int g_brk_active;

static int raspi4b_brk_handler(uint64_t *regs, uint64_t far, uint64_t esr)
{
  (void)far;
  if (!g_brk_active || (esr & 0xffffu) != 0x5a5au ||
      regs[REG_ELR] != (uintptr_t)raspi4b_brk_test_instruction)
    {
      return -EINVAL;
    }

  g_brk_count++;
  regs[REG_ELR] += 4;
  return 0;
}

int raspi4b_exception_selftest(void)
{
  irqstate_t flags;
  uint64_t depth;
  uint64_t after;
  unsigned int i;
  int ret;

  flags = up_irq_save();
  arm64_register_debug_hook(DBG_ESR_EVT_BRK, raspi4b_brk_handler);
  g_brk_count = 0;
  g_brk_active = 1;
  depth = read_sysreg(tpidrro_el0);

  for (i = 0; i < 2; i++)
    {
      __asm__ volatile (
        ".global raspi4b_brk_test_instruction\n"
        "raspi4b_brk_test_instruction:\n"
        "brk #0x5a5a\n" ::: "memory");
    }

  after = read_sysreg(tpidrro_el0);
  g_brk_active = 0;
  ret = g_brk_count == 2 && depth == 0 && after == depth ? 0 : -EIO;
  up_irq_restore(flags);
  return ret;
}
