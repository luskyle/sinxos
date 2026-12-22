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

/* Return the exact phase-1 command count for the valid bounded IDR subset:
 * 60 for one tile or one wavefront row, increasing by eight for each extra
 * tile or by twelve for each extra wide WPP row. Zero means unsupported
 * geometry or a simultaneous tile/WPP configuration. */
uint32_t bcm2711_rpivid_hevc_idr_command_count(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps);

/* Append a complete phase-1 job for one baseline 8/10-bit 4:2:0 IDR I picture
 * with one slice and one tile, planar tile grid or WPP picture. Tile mode with
 * WPP remains unsupported. Bitstream commands are emitted first through
 * direct DMA or bounce, followed by probability, slice messages, SPS/PPS/start
 * and tile, wavefront or single-tile entry/final-status commands. */
int bcm2711_rpivid_hevc_idr_job_append(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const uint8_t *nal, uint64_t dma_address,
  struct bcm2711_rpivid_hevc_idr_plan_s *plan);
