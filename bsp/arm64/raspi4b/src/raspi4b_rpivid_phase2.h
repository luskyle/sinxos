/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_phase2.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2711_rpivid_phase2.h"

struct raspi4b_rpivid_phase2_s
{
  struct bcm2711_rpivid_phase2_s phase2;
};

int raspi4b_rpivid_phase2_initialize(struct raspi4b_rpivid_phase2_s *session);
int raspi4b_rpivid_phase2_start(
  struct raspi4b_rpivid_phase2_s *session,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_phase1_plan_s *phase1,
  const struct bcm2711_rpivid_phase2_output_s *output,
  const struct bcm2711_rpivid_phase2_aux_s *aux,
  const struct bcm2711_rpivid_irq_s *irq);
int raspi4b_rpivid_phase2_poll(struct raspi4b_rpivid_phase2_s *session);
int raspi4b_rpivid_phase2_timeout(struct raspi4b_rpivid_phase2_s *session);
int raspi4b_rpivid_phase2_finish(struct raspi4b_rpivid_phase2_s *session);
int raspi4b_rpivid_phase2_close(struct raspi4b_rpivid_phase2_s *session);
int raspi4b_rpivid_phase2_recover_close(
  struct raspi4b_rpivid_phase2_s *session);
