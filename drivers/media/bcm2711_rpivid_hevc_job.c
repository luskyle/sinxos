/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_job.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Phase-1 command ordering follows Linux rpi-6.6.y rpivid_h265.c. The subset
 * is deliberately limited to one IDR I-slice and one planar tile grid or
 * wavefront picture, 8/10-bit 4:2:0, with scaling-list data absent; unsupported
 * combinations never touch command memory or hardware.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_hevc_bitstream.h"
#include "bcm2711_rpivid_hevc_job.h"
#include "bcm2711_rpivid_hevc_prob.h"

static int rpivid_idr_command_check(
  const struct bcm2711_rpivid_command_s *command, uint32_t needed)
{
  size_t maximum;

  if (command == NULL)
    {
      return -ENODEV;
    }
  if (command->identity != command || !command->ready ||
      command->ops == NULL || command->ops->flush == NULL ||
      command->buffer == NULL)
    {
      return -EINVAL;
    }
  if (command->fault)
    {
      return -EUCLEAN;
    }
  if (command->sealed)
    {
      return -EBUSY;
    }
  maximum = command->capacity / BCM2711_RPIVID_COMMAND_ENTRY_SIZE;
  if (maximum > BCM2711_RPIVID_COMMAND_MAX_COUNT)
    {
      maximum = BCM2711_RPIVID_COMMAND_MAX_COUNT;
    }
  if (needed == 0 || command->count > maximum ||
      (size_t)needed > maximum - command->count)
    {
      return -ENOSPC;
    }
  return 0;
}

static int rpivid_idr_tile_geometry(
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  uint32_t ctb_width, uint32_t ctb_height, uint32_t *tiles)
{
  uint32_t columns;
  uint32_t rows;
  uint32_t covered = 0;
  unsigned int index;

  if (!pps->tiles_enabled)
    {
      *tiles = 1;
      return 0;
    }
  if (pps->entropy_coding_sync_enabled)
    {
      return -ENOTSUP;
    }
  columns = (uint32_t)pps->num_tile_columns_minus1 + 1u;
  rows = (uint32_t)pps->num_tile_rows_minus1 + 1u;
  if (columns > BCM2711_RPIVID_HEVC_PPS_MAX_TILES ||
      rows > BCM2711_RPIVID_HEVC_PPS_MAX_TILES)
    {
      return -ENOTSUP;
    }
  for (index = 0; index < columns; index++)
    {
      uint32_t width = pps->tile_column_width[index];

      if (width == 0 || width > ctb_width - covered)
        {
          return -EINVAL;
        }
      covered += width;
    }
  if (covered != ctb_width)
    {
      return -EINVAL;
    }
  covered = 0;
  for (index = 0; index < rows; index++)
    {
      uint32_t height = pps->tile_row_height[index];

      if (height == 0 || height > ctb_height - covered)
        {
          return -EINVAL;
        }
      covered += height;
    }
  if (covered != ctb_height)
    {
      return -EINVAL;
    }
  *tiles = columns * rows;
  return 0;
}

uint32_t bcm2711_rpivid_hevc_idr_command_count(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps)
{
  uint32_t ctb_size;
  uint32_t width;
  uint32_t height;
  uint32_t count;
  uint32_t tiles;
  int ret;

  if (sps == NULL || pps == NULL || sps->width == 0 || sps->height == 0 ||
      sps->log2_ctb_size < 3 || sps->log2_ctb_size > 6)
    {
      return 0;
    }
  ctb_size = 1u << sps->log2_ctb_size;
  width = (sps->width + ctb_size - 1u) >> sps->log2_ctb_size;
  height = (sps->height + ctb_size - 1u) >> sps->log2_ctb_size;
  if (width == 0 || width > 64u || height == 0 || height > 64u)
    {
      return 0;
    }
  if (pps->tiles_enabled)
    {
      ret = rpivid_idr_tile_geometry(pps, width, height, &tiles);
      if (ret < 0)
        {
          return 0;
        }
      return BCM2711_RPIVID_HEVC_IDR_COMMANDS +
             8u * (tiles - 1u);
    }
  if (!pps->entropy_coding_sync_enabled)
    {
      return BCM2711_RPIVID_HEVC_IDR_COMMANDS;
    }
  if (height > 17u)
    {
      return 0;
    }
  count = 59u + (height - 1u) * (8u + (width > 2u ? 4u : 0u));
  if (width > 2u)
    {
      count += 4u;
    }
  return count + 1u;
}

static void rpivid_idr_add(struct bcm2711_rpivid_command_entry_s *entries,
                           unsigned int *index, uint32_t offset, uint32_t value)
{
  entries[*index].offset = offset;
  entries[*index].value = value;
  (*index)++;
}

static uint32_t rpivid_idr_wpp_slice_const(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *plan,
  uint32_t slice_base, uint32_t width_value, uint32_t row)
{
  uint32_t ctb_size = 1u << sps->log2_ctb_size;
  uint32_t h_last = sps->height & (ctb_size - 1u);
  uint32_t row_height = row + 1u < plan->ctb_height || h_last == 0 ?
                        ctb_size : h_last;

  return slice_base | (width_value << 17) | (row_height << 24);
}

static uint32_t rpivid_idr_tile_slice_const(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *plan,
  uint32_t slice_base, uint32_t end_x, uint32_t end_y)
{
  uint32_t ctb_size = 1u << sps->log2_ctb_size;
  uint32_t w_last = sps->width & (ctb_size - 1u);
  uint32_t h_last = sps->height & (ctb_size - 1u);
  uint32_t width_value = end_x + 1u < plan->ctb_width || w_last == 0 ?
                         ctb_size : w_last;
  uint32_t height_value = end_y + 1u < plan->ctb_height || h_last == 0 ?
                          ctb_size : h_last;

  return slice_base | (width_value << 17) | (height_value << 24);
}

static int rpivid_idr_append_tiles(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *plan,
  uint32_t slice_base, uint32_t tiles)
{
  struct bcm2711_rpivid_command_entry_s entries[16];
  uint32_t columns = (uint32_t)pps->num_tile_columns_minus1 + 1u;
  uint32_t tile_index;
  uint32_t tile_x = 0;
  uint32_t tile_y = 0;
  uint32_t start_x = 0;
  uint32_t start_y = 0;
  uint32_t end_x = pps->tile_column_width[0] - 1u;
  uint32_t end_y = pps->tile_row_height[0] - 1u;
  unsigned int index;
  int ret;

  index = 0;
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICECMDS, 3u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_SLICE_MSG_FIRST,
                 plan->slice_messages[0]);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 4u,
                 plan->slice_messages[1]);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 8u,
                 plan->slice_messages[2]);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SPS0, plan->sps0);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SPS1, plan->sps1);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_PPS, plan->pps);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICESTART, 0u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART, 0u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,
                 plan->tile_end);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,
                 plan->tile_end);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                 plan->slice_const);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_QP,
                 plan->qp_register);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE, plan->mode);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL, 0u);
  ret = bcm2711_rpivid_command_append_batch(command, entries, index);
  if (ret < 0)
    {
      return ret;
    }

  for (tile_index = 1; tile_index < tiles; tile_index++)
    {
      index = 0;
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_STATUS,
                     (end_x << 5) | (end_y << 18) | 2u);
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TRANSFER,
                     BCM2711_RPIVID_HEVC_PROB_RELOAD);
      tile_x++;
      if (tile_x == columns)
        {
          tile_x = 0;
          tile_y++;
          start_x = 0;
          start_y = end_y + 1u;
        }
      else
        {
          start_x = end_x + 1u;
        }
      end_x = start_x + pps->tile_column_width[tile_x] - 1u;
      end_y = start_y + pps->tile_row_height[tile_y] - 1u;
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART,
                     start_x | (start_y << 16));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,
                     end_x | (end_y << 16));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                     rpivid_idr_tile_slice_const(sps, plan, slice_base,
                                                 end_x, end_y));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_QP,
                     plan->qp_register);
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE,
                     UINT32_C(0x0000ffff) |
                     ((end_x == plan->ctb_width - 1u ?
                       UINT32_C(1) : 0u) << 17) |
                     ((end_y == plan->ctb_height - 1u ?
                       UINT32_C(1) : 0u) << 18));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,
                     start_x | (start_y << 16));
      ret = bcm2711_rpivid_command_append_batch(command, entries, index);
      if (ret < 0)
        {
          return ret;
        }
    }

  entries[0].offset = BCM2711_RPIVID_CMD_REG_STATUS;
  entries[0].value = plan->final_status;
  return bcm2711_rpivid_command_append_batch(command, entries, 1u);
}

static int rpivid_idr_append_wpp(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *plan,
  uint32_t slice_base, uint32_t width_value)
{
  struct bcm2711_rpivid_command_entry_s entries[16];
  uint32_t end_x = plan->ctb_width - 1u;
  uint32_t row;
  unsigned int index;
  int ret;

  index = 0;
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICECMDS, 3u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_SLICE_MSG_FIRST,
                 plan->slice_messages[0]);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 4u,
                 plan->slice_messages[1]);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 8u,
                 plan->slice_messages[2]);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SPS0, plan->sps0);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SPS1, plan->sps1);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_PPS, plan->pps);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICESTART, 0u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART, 0u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND, end_x);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,
                 end_x);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                 rpivid_idr_wpp_slice_const(sps, plan, slice_base,
                                             width_value, 0u));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_QP,
                 plan->qp_register);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE, plan->mode);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL, 0u);
  ret = bcm2711_rpivid_command_append_batch(command, entries, index);
  if (ret < 0)
    {
      return ret;
    }

  for (row = 1; row < plan->ctb_height; row++)
    {
      index = 0;
      if (plan->ctb_width > 2u)
        {
          rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_STATUS,
                         ((row - 1u) << 18) | UINT32_C(0x25));
          rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TRANSFER,
                         BCM2711_RPIVID_HEVC_PROB_BACKUP);
          rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE,
                         UINT32_C(0x30000));
          rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,
                         ((row - 1u) << 16) + 2u);
        }
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_STATUS,
                     ((row - 1u) << 18) | (end_x << 5) | 2u);
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TRANSFER,
                     plan->ctb_width == 2u ?
                     BCM2711_RPIVID_HEVC_PROB_BACKUP :
                     BCM2711_RPIVID_HEVC_PROB_RELOAD);
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART, 0u);
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,
                     end_x | (row << 16));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                     rpivid_idr_wpp_slice_const(sps, plan, slice_base,
                                                 width_value, row));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_QP,
                     plan->qp_register);
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE,
                     1u | (UINT32_C(1) << 17) |
                     ((row + 1u == plan->ctb_height ? UINT32_C(1) : 0u)
                      << 18));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,
                     row << 16);
      ret = bcm2711_rpivid_command_append_batch(command, entries, index);
      if (ret < 0)
        {
          return ret;
        }
    }

  if (plan->ctb_width > 2u)
    {
      index = 0;
      row = plan->ctb_height - 1u;
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_STATUS,
                     (row << 18) | UINT32_C(0x25));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TRANSFER,
                     BCM2711_RPIVID_HEVC_PROB_BACKUP);
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE,
                     UINT32_C(0x70000));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,
                     (row << 16) + 2u);
      ret = bcm2711_rpivid_command_append_batch(command, entries, index);
      if (ret < 0)
        {
          return ret;
        }
    }

  entries[0].offset = BCM2711_RPIVID_CMD_REG_STATUS;
  entries[0].value = plan->final_status;
  return bcm2711_rpivid_command_append_batch(command, entries, 1u);
}

int bcm2711_rpivid_hevc_idr_job_append(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const uint8_t *nal, uint64_t dma_address,
  struct bcm2711_rpivid_hevc_idr_plan_s *plan)
{
  struct bcm2711_rpivid_hevc_idr_plan_s local;
  struct bcm2711_rpivid_bitstream_request_s bitstream;
  struct bcm2711_rpivid_bitstream_snapshot_s bitstream_snapshot;
  struct bcm2711_rpivid_hevc_prob_request_s probability;
  struct bcm2711_rpivid_command_entry_s entries[16];
  uint32_t ctb_size;
  uint32_t end_x;
  uint32_t end_y;
  uint32_t slice_qp;
  uint32_t needed;
  uint32_t tiles;
  uint32_t width_value;
  uint32_t height_value;
  uint32_t slice_const;
  unsigned int index;
  size_t nal_size;
  int ret;

  if (sps == NULL || pps == NULL || slice == NULL || nal == NULL ||
      pps->sps_id != sps->sps_id || slice->pps_id != pps->pps_id ||
      pps->sps_id != sps->sps_id)
    {
      return -EINVAL;
    }
  if (slice->nal_unit_type != BCM2711_RPIVID_HEVC_NAL_IDR_W_RADL &&
      slice->nal_unit_type != BCM2711_RPIVID_HEVC_NAL_IDR_N_LP)
    {
      return -ENOTSUP;
    }
  if (!slice->first_slice_segment_in_pic || slice->slice_type != 2u ||
      sps->scaling_list_enabled || sps->pcm_enabled ||
      sps->separate_colour_plane ||
      sps->chroma_format_idc != 1u || sps->bit_depth_luma_minus8 !=
        sps->bit_depth_chroma_minus8 ||
      (sps->bit_depth_luma_minus8 != 0u &&
       sps->bit_depth_luma_minus8 != 2u) ||
      (pps->tiles_enabled && pps->entropy_coding_sync_enabled))
    {
      return -ENOTSUP;
    }
  if (slice->bit_size == 0 || (slice->bit_size & 7u) != 0 ||
      slice->bit_size / 8u > SIZE_MAX ||
      slice->data_byte_offset >= slice->bit_size / 8u)
    {
      return -EINVAL;
    }
  nal_size = (size_t)(slice->bit_size / 8u);
  if (sps->log2_ctb_size < 3 || sps->log2_ctb_size > 6 ||
      sps->width == 0 || sps->height == 0)
    {
      return -EINVAL;
    }
  ctb_size = 1u << sps->log2_ctb_size;
  local.ctb_width = (sps->width + ctb_size - 1u) >> sps->log2_ctb_size;
  local.ctb_height = (sps->height + ctb_size - 1u) >> sps->log2_ctb_size;
  slice_qp = (uint32_t)(26 + pps->init_qp_minus26 + slice->slice_qp_delta);
  if (local.ctb_width == 0 || local.ctb_height == 0 ||
      local.ctb_width > 64u || local.ctb_height > 64u || slice_qp > 51u)
    {
      return -ERANGE;
    }
  ret = rpivid_idr_tile_geometry(pps, local.ctb_width, local.ctb_height,
                                 &tiles);
  if (ret < 0)
    {
      return ret;
    }
  if (pps->tiles_enabled)
    {
      if (slice->num_entry_point_offsets != tiles - 1u)
        {
          return -EINVAL;
        }
    }
  else if (pps->entropy_coding_sync_enabled)
    {
      if (local.ctb_height > 17u)
        {
          return -ENOTSUP;
        }
      if (slice->num_entry_point_offsets != local.ctb_height - 1u)
        {
          return -EINVAL;
        }
    }
  else if (slice->num_entry_point_offsets != 0)
    {
      return -EINVAL;
    }
  needed = bcm2711_rpivid_hevc_idr_command_count(sps, pps);
  if (needed == 0)
    {
      return -ENOTSUP;
    }
  ret = rpivid_idr_command_check(command, needed);
  if (ret < 0)
    {
      return ret;
    }

  memset(&local, 0, sizeof(local));
  /* Recompute after memset above; values are bounded and pure. */
  local.ctb_width = (sps->width + ctb_size - 1u) >> sps->log2_ctb_size;
  local.ctb_height = (sps->height + ctb_size - 1u) >> sps->log2_ctb_size;
  slice_qp = (uint32_t)(26 + pps->init_qp_minus26 + slice->slice_qp_delta);
  end_x = local.ctb_width - 1u;
  end_y = local.ctb_height - 1u;

  local.sps0 =
    ((uint32_t)(sps->log2_min_luma_coding_block_size_minus3 + 3u) << 0) |
    ((uint32_t)sps->log2_ctb_size << 4) |
    ((uint32_t)(sps->log2_min_luma_transform_block_size_minus2 + 2u) << 8) |
    ((uint32_t)(sps->log2_min_luma_transform_block_size_minus2 + 2u +
                sps->log2_diff_max_min_luma_transform_block_size) << 12) |
    ((uint32_t)(sps->bit_depth_luma_minus8 + 8u) << 16) |
    ((uint32_t)(sps->bit_depth_chroma_minus8 + 8u) << 20) |
    (sps->max_transform_hierarchy_depth_intra << 24) |
    (sps->max_transform_hierarchy_depth_inter << 28);
  local.sps1 =
    UINT32_C(1) | (UINT32_C(1) << 4) | (UINT32_C(3) << 8) |
    (UINT32_C(3) << 12) | ((uint32_t)sps->chroma_format_idc << 16) |
    ((uint32_t)sps->amp_enabled << 18) |
    ((uint32_t)sps->pcm_enabled << 19) |
    ((uint32_t)sps->scaling_list_enabled << 20) |
    ((uint32_t)sps->strong_intra_smoothing_enabled << 21);
  local.pps =
    ((uint32_t)(sps->log2_ctb_size - pps->diff_cu_qp_delta_depth) << 0) |
    ((uint32_t)pps->cu_qp_delta_enabled << 4) |
    ((uint32_t)pps->transquant_bypass_enabled << 5) |
    ((uint32_t)pps->transform_skip_enabled << 6) |
    ((uint32_t)pps->sign_data_hiding_enabled << 7) |
    (((uint32_t)((pps->cb_qp_offset + slice->cb_qp_offset) & 255) << 8)) |
    (((uint32_t)((pps->cr_qp_offset + slice->cr_qp_offset) & 255) << 16)) |
    ((uint32_t)pps->constrained_intra_pred << 24);

  slice_const = (2u << 12) |
                ((uint32_t)slice->sao_luma << 14) |
                ((uint32_t)slice->sao_chroma << 15);
  width_value = (sps->width & (ctb_size - 1u)) == 0 ? ctb_size :
                (sps->width & (ctb_size - 1u));
  height_value = (sps->height & (ctb_size - 1u)) == 0 ? ctb_size :
                 (sps->height & (ctb_size - 1u));
  local.slice_const = slice_const | (width_value << 17) |
                      (height_value << 24);
  if (pps->tiles_enabled)
    {
      end_x = pps->tile_column_width[0] - 1u;
      end_y = pps->tile_row_height[0] - 1u;
      local.tile_end = end_x | (end_y << 16);
      local.mode = UINT32_C(0x0000ffff) |
                   ((end_x == local.ctb_width - 1u ?
                     UINT32_C(1) : 0u) << 17) |
                   ((end_y == local.ctb_height - 1u ?
                     UINT32_C(1) : 0u) << 18);
      local.slice_const = rpivid_idr_tile_slice_const(sps, &local,
                                                     slice_const,
                                                     end_x, end_y);
    }
  else if (pps->entropy_coding_sync_enabled)
    {
      local.tile_end = end_x;
      local.mode = 1u | (UINT32_C(1) << 17) |
                   ((local.ctb_height == 1u ? UINT32_C(1) : 0u) << 18);
      local.slice_const = rpivid_idr_wpp_slice_const(sps, &local, slice_const,
                                                     width_value, 0u);
    }
  else
    {
      local.tile_end = end_x | (end_y << 16);
      local.mode = UINT32_C(0x0000ffff) | (UINT32_C(1) << 17) |
                   (UINT32_C(1) << 18);
    }
  local.slice_qp_y = slice_qp;
  local.qp_register = 6u * sps->bit_depth_luma_minus8 + slice_qp;
  local.slice_messages[0] = UINT32_C(1) | (UINT32_C(1) << 14);
  local.slice_messages[1] =
    ((uint32_t)slice->beta_offset_div2 & 15u) |
    (((uint32_t)slice->tc_offset_div2 & 15u) << 4) |
    ((uint32_t)slice->deblocking_filter_disabled << 8) |
    ((uint32_t)slice->loop_filter_across_slices << 9) |
    ((uint32_t)pps->loop_filter_across_tiles_enabled << 10);
  local.slice_messages[2] =
    (((uint32_t)slice->cr_qp_offset & 31u) << 5) |
    ((uint32_t)slice->cb_qp_offset & 31u);
  local.final_status = UINT32_C(1) |
                       ((local.ctb_width - 1u) << 5) |
                       ((local.ctb_height - 1u) << 18);

  memset(&bitstream, 0, sizeof(bitstream));
  bitstream.data = nal;
  bitstream.data_size = nal_size;
  bitstream.byte_offset = slice->data_byte_offset;
  bitstream.bit_size = slice->bit_size;
  bitstream.dma_address = dma_address;
  bitstream.use_emulation_prevention = true;
  ret = bcm2711_rpivid_bitstream_append(command, bounce, &bitstream,
                                         &bitstream_snapshot);
  if (ret < 0)
    {
      return ret;
    }

  probability.slice_type = BCM2711_RPIVID_HEVC_SLICE_I;
  probability.cabac_init_flag = false;
  probability.slice_qp = (uint8_t)slice_qp;
  ret = bcm2711_rpivid_hevc_probability_append(command, &probability, NULL);
  if (ret < 0)
    {
      return ret;
    }

  if (pps->tiles_enabled)
    {
      ret = rpivid_idr_append_tiles(command, sps, pps, &local, slice_const,
                                    tiles);
      if (ret < 0)
        {
          return ret;
        }
      local.commands = needed;
      if (plan != NULL)
        {
          *plan = local;
        }
      return 0;
    }

  if (pps->entropy_coding_sync_enabled)
    {
      ret = rpivid_idr_append_wpp(command, sps, &local, slice_const,
                                  width_value);
      if (ret < 0)
        {
          return ret;
        }
      local.commands = needed;
      if (plan != NULL)
        {
          *plan = local;
        }
      return 0;
    }

  index = 0;
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_SLICECMDS, 3u };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_SLICE_MSG_FIRST, local.slice_messages[0] };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 4u, local.slice_messages[1] };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 8u, local.slice_messages[2] };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_SPS0, local.sps0 };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_SPS1, local.sps1 };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_PPS, local.pps };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_SLICESTART, 0u };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_TILESTART, 0u };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_TILEEND, local.tile_end };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_BEGINTILEEND, local.tile_end };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_SLICE, local.slice_const };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_QP, local.qp_register };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_MODE, local.mode };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_CONTROL, 0u };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_STATUS, local.final_status };
  ret = bcm2711_rpivid_command_append_batch(command, entries, index);
  if (ret < 0)
    {
      return ret;
    }
  local.commands = needed;
  if (plan != NULL)
    {
      *plan = local;
    }
  return 0;
}
