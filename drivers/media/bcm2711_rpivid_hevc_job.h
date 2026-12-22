/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_job.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_rpivid_hevc_bitstream.h"
#include "bcm2711_rpivid_hevc_slice.h"

#define BCM2711_RPIVID_HEVC_IDR_COMMANDS 60u

struct bcm2711_rpivid_hevc_idr_plan_s
{
  uint32_t sps0;
  uint32_t sps1;
  uint32_t pps;
  uint32_t slice_const;
  uint32_t slice_messages[3];
  uint32_t tile_end;
  uint32_t slice_qp_y;
  uint32_t qp_register;
  uint32_t mode;
  uint32_t final_status;
  uint32_t ctb_width;
  uint32_t ctb_height;
  uint32_t commands;
};

/* Append a complete 60-command phase-1 job for one baseline 8/10-bit 4:2:0
 * IDR I picture with one slice, one tile and WPP disabled. Bitstream commands
 * are emitted first through direct DMA or bounce, followed by probability,
 * slice messages, SPS/PPS/start and single-tile entry/final-status commands. */
int bcm2711_rpivid_hevc_idr_job_append(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const uint8_t *nal, uint64_t dma_address,
  struct bcm2711_rpivid_hevc_idr_plan_s *plan);
