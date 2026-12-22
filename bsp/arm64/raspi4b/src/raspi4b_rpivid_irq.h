/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2711_rpivid_irq.h"

struct raspi4b_rpivid_irq_s
{
  struct bcm2711_rpivid_irq_s irq;
};

struct raspi4b_rpivid_irq_test_result_s
{
  bool restored;
  int recovery_error;
};

int raspi4b_rpivid_irq_initialize(struct raspi4b_rpivid_irq_s *session);
int raspi4b_rpivid_irq_start(struct raspi4b_rpivid_irq_s *session);
int raspi4b_rpivid_irq_restore(struct raspi4b_rpivid_irq_s *session);
int raspi4b_rpivid_irq_close(struct raspi4b_rpivid_irq_s *session);
int raspi4b_rpivid_irq_recover_close(struct raspi4b_rpivid_irq_s *session);
int raspi4b_rpivid_irq_selftest(
  struct raspi4b_rpivid_irq_test_result_s *result);
