/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/arch/irq.h"
#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RASPI4B_AUX_IRQ_LINE 125u
#define RASPI4B_AUX_IRQ_SLOTS 3u

#define RASPI4B_AUX_IRQ_UART 0u
#define RASPI4B_AUX_IRQ_SPI1 1u
#define RASPI4B_AUX_IRQ_SPI2 2u

struct raspi4b_aux_irq_gic_ops_s
{
  int (*attach)(void *context,
                int (*handler)(int irq, void *context, void *argument),
                void *argument);
  int (*detach)(void *context,
                int (*handler)(int irq, void *context, void *argument),
                void *argument);
  void (*enable)(void *context);
  void (*disable)(void *context);
  void *context;
};

struct raspi4b_aux_irq_mmio_ops_s
{
  int (*read)(void *context, uintptr_t address, uint32_t *value);
  void (*barrier)(void *context);
  void *context;
};

struct raspi4b_aux_irq_config_s
{
  uintptr_t aux_base; /* AUX block base; AUX_IRQ is at offset 0. */
  size_t aux_size;
  struct raspi4b_aux_irq_gic_ops_s gic;
  struct raspi4b_aux_irq_mmio_ops_s mmio;
};

struct raspi4b_aux_irq_handler_s
{
  /* Read the slot's own status without clearing it; return 0 (quiet) or a
   * positive value when this source is pending, or a negative errno. */
  int (*pending)(void *argument);
  /* Acknowledge and drain the slot's own source. Return zero only after the
   * owned pending state is cleared. Runs in interrupt context. */
  int (*handle)(void *argument);
  /* Called with the shared GIC line masked. Disable the slot's own peripheral
   * interrupt enable and drain/clear its source so pending() reports zero.
   * Failure keeps the shared line masked for explicit recovery. */
  int (*quiesce)(void *argument);
  void *argument;
};

struct raspi4b_aux_irq_s
{
  struct raspi4b_aux_irq_s *identity;
  uintptr_t aux_base;
  size_t aux_size;
  struct raspi4b_aux_irq_gic_ops_s gic;
  struct raspi4b_aux_irq_mmio_ops_s mmio;
  struct raspi4b_aux_irq_handler_s handlers[RASPI4B_AUX_IRQ_SLOTS];
  unsigned int active;
  unsigned int dispatches;
  unsigned int handled;
  unsigned int errors;
  int last_error;
  bool attached;
  bool enabled;
  bool ready;
  bool fault;
};

/* Top-level BCM2835/BCM2711 AUX interrupt dispatcher for GIC IRQ125 (DT SPI93).
 * The AUX block has no per-source mask/ack: AUX_IRQ at offset 0 reports bits 0
 * (mini UART), 1 (SPI1) and 2 (SPI2), each set only while that peripheral is
 * asserting its own interrupt. A source is therefore acknowledged by clearing
 * the peripheral condition through its own handler. This object installs one
 * exclusive GIC125 handler and calls every pending attached handler, never
 * treating unrelated top-level bits as owned (unattached sources are reported
 * as errors to avoid an unserviceable interrupt storm). No MMIO is written and
 * the line stays disabled until explicit enable. */
int raspi4b_aux_irq_initialize(struct raspi4b_aux_irq_s *owner,
                               const struct raspi4b_aux_irq_config_s *config);

/* Attach one source (UART/SPI1/SPI2). Rejects duplicates, invalid slots,
 * missing callbacks or interrupt-context use. The first attach installs the
 * exclusive GIC125 handler; the line is never enabled here. */
int raspi4b_aux_irq_attach(struct raspi4b_aux_irq_s *owner,
                           unsigned int slot,
                           const struct raspi4b_aux_irq_handler_s *handler);

/* Require the source to be quiet (pending == 0) before removing it. Clearing
 * the last source detaches the GIC handler. A pending source or callback
 * failure latches FAULT and keeps the GIC line masked. */
int raspi4b_aux_irq_detach(struct raspi4b_aux_irq_s *owner,
                           unsigned int slot);

int raspi4b_aux_irq_enable(struct raspi4b_aux_irq_s *owner);
int raspi4b_aux_irq_disable(struct raspi4b_aux_irq_s *owner);
int raspi4b_aux_irq_close(struct raspi4b_aux_irq_s *owner);
int raspi4b_aux_irq_recover_close(struct raspi4b_aux_irq_s *owner);
