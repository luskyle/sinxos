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
#define BCM2711_RPIVID_HEVC_MAX_SLICES   17u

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

struct bcm2711_rpivid_hevc_slice_packet_s
{
  const struct bcm2711_rpivid_hevc_slice_s *slice;
  const uint8_t *nal;
  uint64_t dma_address;
};

struct bcm2711_rpivid_hevc_picture_plan_s
{
  uint32_t commands;
  uint32_t slices;
  uint32_t ctb_width;
  uint32_t ctb_height;
  uint32_t final_status;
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

/* Return the exact command count for a WPP or planar-tile picture assembled
 * from one to 17 independent IDR I-slices. WPP slices start at successive CTB
 * rows; tile slices start at ordered tile origins and cover one or more whole
 * tiles. Each slice carries exactly its WPP rows or tiles minus one entry
 * point. Dependent, non-IDR, mixed tile/WPP and non-aligned slices are outside
 * this subset. */
uint32_t bcm2711_rpivid_hevc_picture_command_count(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count);

/* Append a complete multi-slice WPP or planar-tile phase-1 job. All slice
 * headers, NALs, DMA/bounce ranges and command capacity are validated before
 * the first call can touch the command or bounce buffer. A late provider
 * failure restores the published command count and bounce cursor. */
int bcm2711_rpivid_hevc_picture_append(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count,
  struct bcm2711_rpivid_hevc_picture_plan_s *plan);
