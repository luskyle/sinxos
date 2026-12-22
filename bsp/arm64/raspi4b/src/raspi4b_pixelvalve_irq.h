/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pixelvalve_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_pixelvalve_irq.h"
#include "raspi4b_pixelvalve.h"

struct raspi4b_pixelvalve_irq_s
{
  struct raspi4b_pixelvalve_irq_s *identity;
  struct bcm2711_pixelvalve_irq_s router;
  bool ready;
};

int raspi4b_pixelvalve_irq_initialize(
  struct raspi4b_pixelvalve_irq_s *owner);

/* Validate that events belongs to the exact active board PixelValve session,
 * then subscribe it to the shared native GIC router. No GIC enable occurs. */
int raspi4b_pixelvalve_irq_attach(
  struct raspi4b_pixelvalve_irq_s *owner,
  const struct raspi4b_pixelvalve_s *session,
  struct bcm2711_pixelvalve_events_s *events);

int raspi4b_pixelvalve_irq_cover_quiet(
  struct raspi4b_pixelvalve_irq_s *owner, unsigned int port);
int raspi4b_pixelvalve_irq_enable(struct raspi4b_pixelvalve_irq_s *owner);
int raspi4b_pixelvalve_irq_disable(struct raspi4b_pixelvalve_irq_s *owner);
int raspi4b_pixelvalve_irq_detach(
  struct raspi4b_pixelvalve_irq_s *owner,
  const struct raspi4b_pixelvalve_s *session);
int raspi4b_pixelvalve_irq_close(struct raspi4b_pixelvalve_irq_s *owner);
int raspi4b_pixelvalve_irq_recover_close(
  struct raspi4b_pixelvalve_irq_s *owner);

uint32_t raspi4b_pixelvalve_irq_take(
  struct raspi4b_pixelvalve_irq_s *owner, unsigned int port, uint32_t mask);
