/****************************************************************************
 * kernel/arch/arm64/common/arm64_gicv2_decode.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements. See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/stdint.h"
#include "sinxos/assert.h"

#include "arch/irq.h"
#include <arch/chip/chip.h>

#include "arm64_arch.h"
#include "arm64_internal.h"

#define GIC_ICCIAR                 (CONFIG_GICR_BASE + 0x000c)
#define GIC_ICCEOIR                (CONFIG_GICR_BASE + 0x0010)
#define GIC_ICCDIR                 (CONFIG_GICR_BASE + 0x1000)
#define GIC_ICCIAR_INTID_MASK      0x3ff

static uint64_t *arm64_gicv2_decode(uint64_t *regs)
{
  uint32_t regval;
  int irq;

  regval = getreg32(GIC_ICCIAR);
  irq = regval & GIC_ICCIAR_INTID_MASK;

  /* Special IDs do not identify an active interrupt to end or deactivate. */

  if (irq >= 1020)
    {
      return regs;
    }

#ifdef CONFIG_ARM_GIC_EOIMODE
  putreg32(regval, GIC_ICCEOIR);
#endif

  DEBUGASSERT(irq < NR_IRQS);
  if (irq < NR_IRQS)
    {
      regs = arm64_doirq(irq, regs);
    }

#ifdef CONFIG_ARM_GIC_EOIMODE
  putreg32(regval, GIC_ICCDIR);
#else
  putreg32(regval, GIC_ICCEOIR);
#endif
  return regs;
}

uint64_t *arm64_decodeirq(uint64_t *regs)
{
  return arm64_gicv2_decode(regs);
}

uint64_t *arm64_decodefiq(uint64_t *regs)
{
  return arm64_gicv2_decode(regs);
}
