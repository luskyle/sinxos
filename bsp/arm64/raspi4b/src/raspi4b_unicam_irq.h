/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_unicam_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2835_unicam_irq.h"
#include "raspi4b_unicam.h"

struct raspi4b_unicam_irq_s
{
  struct bcm2835_unicam_irq_s irq;
};

/* Bind one initialized Pi 4B Unicam session and its validated IRQ134/135 to
 * the generic exclusive interrupt owner. No MMIO or GIC action occurs here. */
int raspi4b_unicam_irq_initialize(
  struct raspi4b_unicam_irq_s *binding,
  struct raspi4b_unicam_s *unicam, uint32_t event_mask);

int raspi4b_unicam_irq_start(struct raspi4b_unicam_irq_s *binding);
int raspi4b_unicam_irq_arm(struct raspi4b_unicam_irq_s *binding,
                           uint32_t event_mask);
int raspi4b_unicam_irq_stop(struct raspi4b_unicam_irq_s *binding);
int raspi4b_unicam_irq_close(struct raspi4b_unicam_irq_s *binding);
int raspi4b_unicam_irq_recover_close(
  struct raspi4b_unicam_irq_s *binding);
uint32_t raspi4b_unicam_irq_take(struct raspi4b_unicam_irq_s *binding,
                                 uint32_t mask);
uint32_t raspi4b_unicam_irq_peek(
  const struct raspi4b_unicam_irq_s *binding, uint32_t mask);
