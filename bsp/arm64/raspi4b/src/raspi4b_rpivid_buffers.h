/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_buffers.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/media/bcm2711_rpivid_buffers.h"

struct raspi4b_rpivid_buffers_s
{
  struct bcm2711_rpivid_buffers_s buffers;
};

int raspi4b_rpivid_buffers_initialize(
  struct raspi4b_rpivid_buffers_s *workspace,
  const struct bcm2711_rpivid_buffers_config_s *config);
void raspi4b_rpivid_buffers_release(
  struct raspi4b_rpivid_buffers_s *workspace);
int raspi4b_rpivid_buffers_invalidate_output(
  struct raspi4b_rpivid_buffers_s *workspace);
int raspi4b_rpivid_buffers_invalidate_aux(
  struct raspi4b_rpivid_buffers_s *workspace);
