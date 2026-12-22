/****************************************************************************
 * drivers/media/bcm2835_unicam_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "bcm2835_unicam.h"

#define BCM2835_UNICAM_IRQ_FS   (UINT32_C(1) << 0)
#define BCM2835_UNICAM_IRQ_FE   (UINT32_C(1) << 1)
#define BCM2835_UNICAM_IRQ_IBOB (UINT32_C(1) << 2)
#define BCM2835_UNICAM_IRQ_LIP  (UINT32_C(1) << 5)
#define BCM2835_UNICAM_IRQ_EVENTS \
  (BCM2835_UNICAM_IRQ_FS | BCM2835_UNICAM_IRQ_FE | \
   BCM2835_UNICAM_IRQ_IBOB | BCM2835_UNICAM_IRQ_LIP)

typedef int (*bcm2835_unicam_irq_handler_t)(int irq, void *context,
                                             void *argument);

struct bcm2835_unicam_irq_gic_ops_s
{
  int (*attach)(void *context, unsigned int irq,
                bcm2835_unicam_irq_handler_t handler, void *argument);
  int (*detach)(void *context, unsigned int irq,
                bcm2835_unicam_irq_handler_t handler, void *argument);
  int (*enable)(void *context, unsigned int irq);
  int (*disable)(void *context, unsigned int irq);
};

/* One controller owns its exact GIC line for the active capture interval.
 * initialize performs no MMIO and leaves GIC disabled. start attaches first,
 * masks all known interrupt enables, clears only stale pending bits owned by
 * this transaction, programs the requested events, verifies them, and enables
 * GIC last. The ISR acknowledges only observed enabled bits and never clears
 * unrelated pending status. stop disables GIC first, masks and clears, then
 * restores the controller value installed by the Unicam capture core so its
 * drift check can stop the receiver normally. recover_close never restores a
 * possibly inconsistent armed mask and detaches only after successful MMIO
 * quiescence. */
struct bcm2835_unicam_irq_s
{
  struct bcm2835_unicam_irq_s *identity;
  const struct bcm2835_unicam_ops_s *mmio;
  void *mmio_context;
  const struct bcm2835_unicam_irq_gic_ops_s *gic;
  void *gic_context;
  uintptr_t base;
  unsigned int irq;
  uint32_t configured_events;
  uint32_t event_mask;
  uint32_t saved_ictl;
  uint32_t pending_events;
  uint32_t observed_events;
  uint64_t dispatches;
  uint64_t errors;
  int last_error;
  void (*notify)(void *context, uint32_t events);
  void *notify_context;
  bool ready;
  bool attached;
  bool active;
  bool fault;
};

int bcm2835_unicam_irq_initialize(
  struct bcm2835_unicam_irq_s *session,
  const struct bcm2835_unicam_ops_s *mmio, void *mmio_context,
  uintptr_t base, unsigned int irq,
  const struct bcm2835_unicam_irq_gic_ops_s *gic, void *gic_context,
  uint32_t event_mask);

/* Called after the capture core is active and powered. */
int bcm2835_unicam_irq_start(struct bcm2835_unicam_irq_s *session);

/* Replace the enabled event set while active. This deliberately discards
 * stale pending bits for the newly enabled events before re-enabling GIC. */
int bcm2835_unicam_irq_arm(struct bcm2835_unicam_irq_s *session,
                           uint32_t event_mask);

/* Healthy stop restores the core-programmed ICTL with GIC disabled. Call
 * bcm2835_unicam_stop_capture next so the core's drift check can succeed. */
int bcm2835_unicam_irq_stop(struct bcm2835_unicam_irq_s *session);
int bcm2835_unicam_irq_close(struct bcm2835_unicam_irq_s *session);
int bcm2835_unicam_irq_recover_close(struct bcm2835_unicam_irq_s *session);

/* Optional ISR-side notification after owned events are acknowledged. The
 * callback runs in interrupt context, must be short and must not sleep; it is
 * intended only to queue deferred work. */
void bcm2835_unicam_irq_set_notify(
  struct bcm2835_unicam_irq_s *session,
  void (*notify)(void *context, uint32_t events), void *context);

uint32_t bcm2835_unicam_irq_take(struct bcm2835_unicam_irq_s *session,
                                 uint32_t mask);
uint32_t bcm2835_unicam_irq_peek(const struct bcm2835_unicam_irq_s *session,
                                 uint32_t mask);
