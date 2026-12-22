/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_phase1.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2711_rpivid_phase1.h"

struct raspi4b_rpivid_phase1_s
{
  struct bcm2711_rpivid_phase1_s phase1;
};

int raspi4b_rpivid_phase1_initialize(
  struct raspi4b_rpivid_phase1_s *session);
int raspi4b_rpivid_phase1_start(
  struct raspi4b_rpivid_phase1_s *session,
  const struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_irq_s *irq,
  const struct bcm2711_rpivid_phase1_scratch_s *scratch);
int raspi4b_rpivid_phase1_poll(struct raspi4b_rpivid_phase1_s *session);
int raspi4b_rpivid_phase1_timeout(struct raspi4b_rpivid_phase1_s *session);
int raspi4b_rpivid_phase1_finish(struct raspi4b_rpivid_phase1_s *session);
int raspi4b_rpivid_phase1_close(struct raspi4b_rpivid_phase1_s *session);
int raspi4b_rpivid_phase1_recover_close(
  struct raspi4b_rpivid_phase1_s *session);
