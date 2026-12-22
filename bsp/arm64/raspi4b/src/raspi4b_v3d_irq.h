/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpu/bcm2711_v3d_irq.h"

struct raspi4b_v3d_irq_s
{
  struct bcm2711_v3d_irq_s irq;
};

struct raspi4b_v3d_irq_test_result_s
{
  uint64_t dispatches;
  uint32_t core_seen;
  uint32_t hub_seen;
  bool restored;
  int recovery_error;
};

int raspi4b_v3d_irq_initialize(struct raspi4b_v3d_irq_s *session);
int raspi4b_v3d_irq_start(struct raspi4b_v3d_irq_s *session);
int raspi4b_v3d_irq_restore(struct raspi4b_v3d_irq_s *session);
int raspi4b_v3d_irq_close(struct raspi4b_v3d_irq_s *session);
int raspi4b_v3d_irq_recover_close(struct raspi4b_v3d_irq_s *session);
int raspi4b_v3d_irq_raise(struct raspi4b_v3d_irq_s *session,
                          uint32_t core_bits, uint32_t hub_bits);

/* Explicit real-hardware diagnostic. Disabled stock DTB returns -ENODEV before
 * firmware or MMIO. With an enabled node, start the V3D device transaction and
 * IRQ106 handler, software-raise owned core+hub bits, wait for one dispatch,
 * restore IRQ/device state in safe order and report the observed masks. */
int raspi4b_v3d_irq_selftest(struct raspi4b_v3d_irq_test_result_s *result);
