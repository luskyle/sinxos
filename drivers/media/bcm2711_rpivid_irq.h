/****************************************************************************
 * drivers/media/bcm2711_rpivid_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/arch/irq.h"
#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "bcm2711_rpivid.h"

struct bcm2711_rpivid_irq_ops_s
{
  int (*read32)(void *context, uintptr_t address, uint32_t *value);
  int (*write32)(void *context, uintptr_t address, uint32_t value);
  int (*attach)(void *context, unsigned int irq, xcpt_t handler,
                void *argument);
  int (*detach)(void *context, unsigned int irq, xcpt_t handler,
                void *argument);
  int (*enable)(void *context, unsigned int irq);
  int (*disable)(void *context, unsigned int irq);
};

/* Exclusive RPiVid GIC IRQ130 owner. The single ICTRL register contains
 * write-one-to-clear active1/active2/H264/VP9 interrupt latches and persistent
 * edge/enable bits. Initialization is read-only. start attaches the exclusive
 * GIC line, clears owned latches with active1/active2 output disabled, enables
 * only those two outputs, verifies readback, then enables GIC last. ISR clears
 * only latched bits observed in the owned mask and records them. Persistent
 * non-owned configuration bits are preserved; active1/active2 outputs remain
 * disabled after stop. */
struct bcm2711_rpivid_irq_s
{
  struct bcm2711_rpivid_irq_s *identity;
  const struct bcm2711_rpivid_irq_ops_s *ops;
  void *context;
  uintptr_t intc_base;
  unsigned int irq;
  uint32_t original_ictrl;
  uint32_t observed_mask;
  uint32_t active1_dispatches;
  uint32_t active2_dispatches;
  uint32_t other_dispatches;
  uint64_t dispatches;
  uint64_t errors;
  int last_error;
  bool ready;
  bool attached;
  bool active;
  bool fault;
};

int bcm2711_rpivid_irq_initialize(struct bcm2711_rpivid_irq_s *session,
                                  const struct bcm2711_rpivid_irq_ops_s *ops,
                                  void *context, uintptr_t intc_base,
                                  unsigned int irq);
int bcm2711_rpivid_irq_start(struct bcm2711_rpivid_irq_s *session);
int bcm2711_rpivid_irq_restore(struct bcm2711_rpivid_irq_s *session);
int bcm2711_rpivid_irq_close(struct bcm2711_rpivid_irq_s *session);
int bcm2711_rpivid_irq_recover_close(struct bcm2711_rpivid_irq_s *session);
