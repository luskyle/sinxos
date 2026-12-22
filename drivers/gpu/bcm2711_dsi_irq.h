/****************************************************************************
 * drivers/gpu/bcm2711_dsi_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "bcm2711_dsi.h"

/* Bits defined by the pinned Linux v6.6 vc4_dsi.c register contract. Each
 * mask combines INTERRUPTS_ALWAYS_ENABLED with the controller FIFO error. */
#define BCM2711_DSI_IRQ0_ERRORS UINT32_C(0x020007f8)
#define BCM2711_DSI_IRQ1_ERRORS UINT32_C(0x00403fc0)
#define BCM2711_DSI_IRQ0_TIMEOUTS UINT32_C(0x00000780)
#define BCM2711_DSI_IRQ1_TIMEOUTS UINT32_C(0x00003c00)

typedef int (*bcm2711_dsi_irq_handler_t)(int irq, void *context,
                                         void *argument);

struct bcm2711_dsi_irq_gic_ops_s
{
  int (*attach)(void *context, unsigned int irq,
                bcm2711_dsi_irq_handler_t handler, void *argument);
  int (*detach)(void *context, unsigned int irq,
                bcm2711_dsi_irq_handler_t handler, void *argument);
  int (*enable)(void *context, unsigned int irq);
  int (*disable)(void *context, unsigned int irq);
};

/* One error-interrupt owner excludes DCS transfers and stop/recovery while
 * armed. Start attaches, masks the controller, clears only owned stale bits,
 * enables only the exact error mask, verifies it and raises GIC last. The ISR
 * clears only observed owned bits, disables GIC and latches an error; it never
 * programs display timing or releases clocks/power. */
struct bcm2711_dsi_irq_s
{
  struct bcm2711_dsi_irq_s *identity;
  struct bcm2711_dsi_s *dsi;
  const struct bcm2711_dsi_irq_gic_ops_s *gic;
  void *gic_context;
  unsigned int irq;
  uint32_t saved_inten;
  uint32_t owned_errors;
  uint32_t timeout_errors;
  uint32_t pending_errors;
  uint32_t observed_errors;
  uint64_t dispatches;
  uint64_t errors;
  int last_error;
  void (*notify)(void *context, uint32_t errors);
  void *notify_context;
  bool ready;
  bool attached;
  bool active;
  bool fault;
};

/* Initialization performs no MMIO or GIC operation. dsi must already be
 * initialized by the generic controller, but need not yet be active. */
int bcm2711_dsi_irq_initialize(
  struct bcm2711_dsi_irq_s *session, struct bcm2711_dsi_s *dsi,
  unsigned int irq, const struct bcm2711_dsi_irq_gic_ops_s *gic,
  void *gic_context);

int bcm2711_dsi_irq_start(struct bcm2711_dsi_irq_s *session);
int bcm2711_dsi_irq_stop(struct bcm2711_dsi_irq_s *session);
int bcm2711_dsi_irq_close(struct bcm2711_dsi_irq_s *session);
int bcm2711_dsi_irq_recover_close(struct bcm2711_dsi_irq_s *session);

void bcm2711_dsi_irq_set_notify(
  struct bcm2711_dsi_irq_s *session,
  void (*notify)(void *context, uint32_t errors), void *context);
uint32_t bcm2711_dsi_irq_take(struct bcm2711_dsi_irq_s *session,
                               uint32_t mask);
uint32_t bcm2711_dsi_irq_peek(const struct bcm2711_dsi_irq_s *session,
                               uint32_t mask);
