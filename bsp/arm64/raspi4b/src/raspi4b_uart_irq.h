/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RASPI4B_UART_IRQ_SLOTS 4u

struct raspi4b_uart_irq_handler_s
{
  /* All callbacks run with the shared GIC153 line masked by the caller or
   * from its ISR context. pending reads MIS without changing state and
   * returns 1 for an owned pending source, 0 for none, or a negative errno.
   * handle must clear/acknowledge the source. quiesce masks and acknowledges
   * the source and returns only after pending is guaranteed to report zero.
   */
  int (*pending)(void *argument);
  int (*handle)(void *argument);
  int (*quiesce)(void *argument);
  void *argument;
};

struct raspi4b_uart_irq_config_s
{
  const void *fdt; /* Immutable through initialize; not retained. */
  unsigned int fdt_size;
};

struct raspi4b_uart_irq_s
{
  struct raspi4b_uart_irq_s *identity;
  uintptr_t bases[RASPI4B_UART_IRQ_SLOTS];
  struct raspi4b_uart_irq_handler_s handlers[RASPI4B_UART_IRQ_SLOTS];
  unsigned int available;
  unsigned int covered; /* Attached at least once, or verified quiet on detach. */
  unsigned int active;
  unsigned int dispatches;
  unsigned int handled;
  unsigned int errors;
  int last_error;
  bool gic_attached;
  bool enabled;
  bool ready;
  bool fault;
};

/* Validate enabled/conflict-free UART2..5 nodes but perform no MMIO access,
 * IRQ attach, mask write or enable. UARTs disabled in the DTB are recorded
 * unavailable; at least one enabled UART is required. The owner is the sole
 * holder of shared level-high GIC153 for every attached UART. */
int raspi4b_uart_irq_initialize(struct raspi4b_uart_irq_s *owner,
                                const struct raspi4b_uart_irq_config_s *config);

/* Install one handler for an enabled UART. The first attach installs the
 * single exclusive GIC153 handler. If the shared line is already enabled it
 * is masked only around the registration and then restored; the new source
 * must remain masked by its owner until after this call returns. UART
 * interrupts remain disabled at GIC until enable. Duplicate/disabled/busy
 * slots and use from interrupt context are rejected. */
int raspi4b_uart_irq_attach(struct raspi4b_uart_irq_s *owner,
                            unsigned int uart,
                            const struct raspi4b_uart_irq_handler_s *handler);

/* Mask GIC153, call the slot's quiesce callback, verify pending is zero and
 * remove the slot. Re-enable the shared line only when other slots remain and
 * it was previously enabled. A failed quiesce/verify latches FAULT and keeps
 * GIC153 masked; detach the last slot removes the exclusive handler. */
int raspi4b_uart_irq_detach(struct raspi4b_uart_irq_s *owner,
                            unsigned int uart);

int raspi4b_uart_irq_enable(struct raspi4b_uart_irq_s *owner);
int raspi4b_uart_irq_disable(struct raspi4b_uart_irq_s *owner);

/* Record that the caller directly verified an enabled UART's interrupt mask
 * is zero and its source cannot assert GIC153. This lets a multi-instance
 * owner cover currently unused UARTs before enabling another attached slot.
 * No callback, MMIO access or GIC write is performed; the caller remains
 * responsible for that verification and subsequent ownership. */
int raspi4b_uart_irq_cover_quiet(struct raspi4b_uart_irq_s *owner,
                                 unsigned int uart);

/* Healthy close requires a ready owner with no slots or fault. Mask the GIC
 * line and detach its exact exclusive handler. Failure retains owner state.
 */
int raspi4b_uart_irq_close(struct raspi4b_uart_irq_s *owner);

/* Owner-only recovery after repair. Mask GIC153, quiesce every remaining
 * slot and verify each source is no longer pending, then detach the shared
 * handler. Never re-enables the line or replays a service callback. */
int raspi4b_uart_irq_recover_close(struct raspi4b_uart_irq_s *owner);
