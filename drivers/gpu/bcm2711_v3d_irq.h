/****************************************************************************
 * drivers/gpu/bcm2711_v3d_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/arch/irq.h"
#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#define BCM2711_V3D_IRQ_NUMBER     106u
#define BCM2711_V3D_CORE_IRQ_OWNED UINT32_C(0x000000a7)
#define BCM2711_V3D_HUB_IRQ_OWNED  UINT32_C(0x0000003a)

struct bcm2711_v3d_irq_ops_s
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

/* BCM2711 V3D 4.2 exposes one shared level interrupt for hub and core0.
 * initialize is read-only and does not attach GIC. start attaches the exact
 * exclusive IRQ, masks all status sources, clears only owned pending bits,
 * unmasks the owned set, then enables GIC last. stop reverses GIC first and
 * leaves all device sources masked. No pending unowned bit is ever cleared. */
struct bcm2711_v3d_irq_s
{
  struct bcm2711_v3d_irq_s *identity;
  const struct bcm2711_v3d_irq_ops_s *ops;
  void *context;
  uintptr_t hub_base;
  uintptr_t core_base;
  unsigned int irq;
  uint32_t core_seen;
  uint32_t hub_seen;
  uint64_t dispatches;
  uint64_t errors;
  int last_error;
  bool ready;
  bool attached;
  bool active;
  bool fault;
};

int bcm2711_v3d_irq_initialize(struct bcm2711_v3d_irq_s *session,
                               const struct bcm2711_v3d_irq_ops_s *ops,
                               void *context, uintptr_t hub_base,
                               uintptr_t core_base, unsigned int irq);
int bcm2711_v3d_irq_start(struct bcm2711_v3d_irq_s *session);
int bcm2711_v3d_irq_restore(struct bcm2711_v3d_irq_s *session);
int bcm2711_v3d_irq_close(struct bcm2711_v3d_irq_s *session);
int bcm2711_v3d_irq_recover_close(struct bcm2711_v3d_irq_s *session);

/* Diagnostic-only software trigger through V3D INT_SET. Bits must be a
 * non-zero subset of the owned hub/core sets. The registered handler still
 * acknowledges only observed owned status bits. */
int bcm2711_v3d_irq_raise(struct bcm2711_v3d_irq_s *session,
                          uint32_t core_bits, uint32_t hub_bits);

/* Atomically consume observed core/hub bits accumulated by the ISR. Bits not
 * selected by mask remain pending for another owner. */
uint32_t bcm2711_v3d_irq_take_core(struct bcm2711_v3d_irq_s *session,
                                   uint32_t mask);
uint32_t bcm2711_v3d_irq_take_hub(struct bcm2711_v3d_irq_s *session,
                                  uint32_t mask);
uint32_t bcm2711_v3d_irq_peek_core(const struct bcm2711_v3d_irq_s *session,
                                   uint32_t mask);
uint32_t bcm2711_v3d_irq_peek_hub(const struct bcm2711_v3d_irq_s *session,
                                  uint32_t mask);
