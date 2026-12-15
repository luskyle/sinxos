/* SPDX-License-Identifier: Apache-2.0 */

#ifndef __SINXOS_ARCH_ARM64_LOCAL_IRQ_H
#define __SINXOS_ARCH_ARM64_LOCAL_IRQ_H

#include "sinxos-conf.h"

#ifdef CONFIG_ARM64_DECODEFIQ
#  define SINXOS_ARM64_LOCAL_IRQ_MASK 3
#else
#  define SINXOS_ARM64_LOCAL_IRQ_MASK 2
#endif

static inline unsigned long sinxos_arm64_irq_state(void)
{
  unsigned long state;

  __asm__ volatile ("mrs %0, daif" : "=r" (state) :: "memory");
  return state;
}

static inline unsigned long sinxos_arm64_irq_save(void)
{
  unsigned long state;

  __asm__ volatile ("mrs %0, daif\n"
                    "msr daifset, %1"
                    : "=r" (state)
                    : "i" (SINXOS_ARM64_LOCAL_IRQ_MASK)
                    : "memory");
  return state;
}

static inline unsigned long sinxos_arm64_irq_enable(void)
{
  unsigned long state;

  __asm__ volatile ("mrs %0, daif\n"
                    "msr daifclr, %1"
                    : "=r" (state)
                    : "i" (SINXOS_ARM64_LOCAL_IRQ_MASK)
                    : "memory");
  return state;
}

static inline void sinxos_arm64_irq_restore(unsigned long state)
{
  __asm__ volatile ("msr daif, %0" :: "r" (state) : "memory");
}

#endif
