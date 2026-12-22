/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_dsi_irq.h"
#include "raspi4b_dsi.h"

struct raspi4b_dsi_irq_s
{
  struct bcm2711_dsi_irq_s irq;
};

/* Bind one ready DSI0/1 session and its exact GIC line without MMIO or GIC
 * access. Start is explicit and only valid after the DSI video port is active;
 * it then excludes DCS, stop, close and core recovery until disarmed. */
int raspi4b_dsi_irq_initialize(struct raspi4b_dsi_irq_s *binding,
                               struct raspi4b_dsi_s *session);
int raspi4b_dsi_irq_start(struct raspi4b_dsi_irq_s *binding);
int raspi4b_dsi_irq_stop(struct raspi4b_dsi_irq_s *binding);
int raspi4b_dsi_irq_close(struct raspi4b_dsi_irq_s *binding);
int raspi4b_dsi_irq_recover_close(struct raspi4b_dsi_irq_s *binding);

void raspi4b_dsi_irq_set_notify(
  struct raspi4b_dsi_irq_s *binding,
  void (*notify)(void *context, uint32_t errors), void *context);
uint32_t raspi4b_dsi_irq_take(struct raspi4b_dsi_irq_s *binding,
                               uint32_t mask);
uint32_t raspi4b_dsi_irq_peek(const struct raspi4b_dsi_irq_s *binding,
                               uint32_t mask);
