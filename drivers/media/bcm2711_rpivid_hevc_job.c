/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_job.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Phase-1 command ordering follows Linux rpi-6.6.y rpivid_h265.c. The bounded
 * 8/10-bit 4:2:0 subset covers IDR pictures, multi-slice IDR pictures, and one
 * first independent P/B slice for single-tile, planar-tile or WPP pictures,
 * including scaling lists and reference prediction messages. Unsupported
 * combinations are rejected before command memory or hardware is touched.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_hevc_bitstream.h"
#include "bcm2711_rpivid_hevc_job.h"
#include "bcm2711_rpivid_hevc_prob.h"

static bool rpivid_irap_i(unsigned int type)
{
  return type >= BCM2711_RPIVID_HEVC_NAL_BLA_W_LP &&
         type <= BCM2711_RPIVID_HEVC_NAL_CRA;
}

static bool rpivid_i_picture_nal(unsigned int type)
{
  return rpivid_irap_i(type) ||
         type == BCM2711_RPIVID_HEVC_NAL_TRAIL_N ||
         type == BCM2711_RPIVID_HEVC_NAL_TRAIL_R;
}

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

#define RPIVID_SCALING_RECORDS 1016u
#define RPIVID_SCALING_BYTES   (RPIVID_SCALING_RECORDS * 4u)

static void rpivid_scaling_diagonal_to_raster(const uint8_t *source,
                                              uint8_t *raster,
                                              uint32_t side)
{
  uint32_t index = 0;
  for (uint32_t sum = 0; sum < side * 2u - 1u; sum++)
    {
      uint32_t first = sum >= side ? sum - side + 1u : 0u;
      uint32_t last = sum < side ? sum : side - 1u;
      for (uint32_t x = first; x <= last; x++, index++)
        {
          uint32_t y = sum - x;
          raster[y * side + x] = source[index];
        }
    }
}

static void rpivid_scaling_expand(uint32_t size, const uint8_t *source,
                                  uint8_t dc, uint8_t *output)
{
  uint8_t raster[64];
  uint32_t side = size == 0u ? 4u : 8u;
  uint32_t expanded = size == 0u ? 4u : 1u << (size + 2u);
  uint32_t shift = size == 0u ? 0u : size - 1u;

  rpivid_scaling_diagonal_to_raster(source, raster, side);
  for (uint32_t y = 0; y < expanded; y++)
    {
      for (uint32_t x = 0; x < expanded; x++)
        {
          output[y * expanded + x] =
            raster[(y >> shift) * side + (x >> shift)];
        }
    }
  if (size > 1u)
    {
      output[0] = dc;
    }
}

static int rpivid_scaling_append(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_scaling_list_s *list)
{
  struct bcm2711_rpivid_command_entry_s entries[32];
  uint8_t output[1024];
  uint32_t output_bytes = 0;
  uint32_t count = 0;
  int ret;

  for (uint32_t size = 0; size < 4u; size++)
    {
      uint32_t matrices = size == 3u ? 2u : 6u;
      uint32_t bytes = size == 0u ? 16u :
                       size == 1u ? 64u : size == 2u ? 256u : 1024u;
      for (uint32_t matrix = 0; matrix < matrices; matrix++)
        {
          const uint8_t *source = size == 0u ? list->list4x4[matrix] :
            size == 1u ? list->list8x8[matrix] :
            size == 2u ? list->list16x16[matrix] :
                         list->list32x32[matrix];
          uint8_t dc = size == 2u ? list->dc16[matrix] :
                       size == 3u ? list->dc32[matrix] : 0u;

          rpivid_scaling_expand(size, source, dc, output);
          for (uint32_t offset = 0; offset < bytes; offset += 4u)
            {
              entries[count++] = (struct bcm2711_rpivid_command_entry_s)
                { BCM2711_RPIVID_CMD_SCALING_FIRST +
                    output_bytes + offset,
                  (uint32_t)output[offset] |
                  ((uint32_t)output[offset + 1u] << 8) |
                  ((uint32_t)output[offset + 2u] << 16) |
                  ((uint32_t)output[offset + 3u] << 24) };
              if (count == 32u)
                {
                  ret = bcm2711_rpivid_command_append_batch(command,
                                                            entries, count);
                  if (ret < 0) return ret;
                  count = 0;
                }
            }
          output_bytes += bytes;
        }
    }
  if (count != 0u)
    {
      ret = bcm2711_rpivid_command_append_batch(command, entries, count);
      if (ret < 0) return ret;
    }
  return output_bytes == RPIVID_SCALING_BYTES ? 0 : -EUCLEAN;
}

static uint32_t rpivid_sps1_value(
  const struct bcm2711_rpivid_hevc_sps_s *sps)
{
  uint32_t fields = sps->pcm_enabled ?
    ((uint32_t)sps->pcm_sample_bit_depth_luma_minus1 + 1u) |
    (((uint32_t)sps->pcm_sample_bit_depth_chroma_minus1 + 1u) << 4) |
    (((uint32_t)sps->log2_min_pcm_luma_coding_block_size_minus3 + 3u) << 8) |
    (((uint32_t)sps->log2_min_pcm_luma_coding_block_size_minus3 + 3u +
       sps->log2_diff_max_min_pcm_luma_coding_block_size) << 12) :
    UINT32_C(1) | (UINT32_C(1) << 4) | (UINT32_C(3) << 8) |
    (UINT32_C(3) << 12);

  return fields | ((uint32_t)sps->chroma_format_idc << 16) |
         ((uint32_t)sps->amp_enabled << 18) |
         ((uint32_t)sps->pcm_enabled << 19) |
         ((uint32_t)sps->scaling_list_enabled << 20) |
         ((uint32_t)sps->strong_intra_smoothing_enabled << 21);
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
      return BCM2711_RPIVID_HEVC_IDR_COMMANDS + 8u * (tiles - 1u) +
             (sps->scaling_list_enabled ? RPIVID_SCALING_RECORDS : 0u);
    }
  if (!pps->entropy_coding_sync_enabled)
    {
      return BCM2711_RPIVID_HEVC_IDR_COMMANDS +
             (sps->scaling_list_enabled ? RPIVID_SCALING_RECORDS : 0u);
    }
  if (height > BCM2711_RPIVID_HEVC_MAX_SLICES)
    {
      return 0;
    }
  count = 59u + (height - 1u) * (8u + (width > 2u ? 4u : 0u));
  if (width > 2u)
    {
      count += 4u;
    }
  return count + 1u +
         (sps->scaling_list_enabled ? RPIVID_SCALING_RECORDS : 0u);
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
  ret = bcm2711_rpivid_command_append_batch(command, entries, 7u);
  if (ret == 0 && sps->scaling_list_enabled)
    ret = rpivid_scaling_append(command, &pps->scaling_list);
  if (ret == 0)
    ret = bcm2711_rpivid_command_append_batch(command, entries + 7u,
                                              index - 7u);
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
  const struct bcm2711_rpivid_hevc_pps_s *pps,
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
  ret = bcm2711_rpivid_command_append_batch(command, entries, 7u);
  if (ret == 0 && sps->scaling_list_enabled)
    ret = rpivid_scaling_append(command, &pps->scaling_list);
  if (ret == 0)
    ret = bcm2711_rpivid_command_append_batch(command, entries + 7u,
                                              index - 7u);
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

static int rpivid_pred_geometry_header_append(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  uint32_t slice_index, uint32_t message_count, const uint16_t *messages,
  struct bcm2711_rpivid_command_entry_s *entries, uint32_t capacity)
{
  unsigned int index = 0;
  int ret;

  if (message_count > BCM2711_RPIVID_HEVC_SLICE_MAX_MESSAGES ||
      capacity < message_count + 4u ||
      (message_count != 0 && messages == NULL))
    {
      return -EINVAL;
    }
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_SLICECMDS,
      message_count | (slice_index << 8) };
  for (uint32_t message = 0; message < message_count; message++)
    {
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 4u * message,
          messages[message] };
    }
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_SPS0, frame->sps0 };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_SPS1, frame->sps1 };
  entries[index++] = (struct bcm2711_rpivid_command_entry_s)
    { BCM2711_RPIVID_CMD_REG_PPS, frame->pps };
  ret = bcm2711_rpivid_command_append_batch(command, entries, index);
  if (ret == 0 && slice_index == 0u && sps->scaling_list_enabled)
    {
      ret = rpivid_scaling_append(command, &pps->scaling_list);
    }
  return ret;
}

static int rpivid_pred_geometry_frame(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  uint32_t slice_base, uint32_t width_value, uint32_t height_value,
  uint32_t *tiles)
{
  uint32_t end_x = frame->ctb_width - 1u;
  uint32_t end_y = frame->ctb_height - 1u;
  int ret;

  if (tiles == NULL || frame->ctb_width == 0 || frame->ctb_height == 0)
    {
      return -EINVAL;
    }
  *tiles = 1;
  if (pps->tiles_enabled)
    {
      ret = rpivid_idr_tile_geometry(pps, frame->ctb_width,
                                     frame->ctb_height, tiles);
      if (ret < 0)
        {
          return ret;
        }
      end_x = pps->tile_column_width[0] - 1u;
      end_y = pps->tile_row_height[0] - 1u;
      frame->tile_end = end_x | (end_y << 16);
      frame->mode = UINT32_C(0x0000ffff) |
                    ((end_x == frame->ctb_width - 1u ?
                      UINT32_C(1) : 0u) << 17) |
                    ((end_y == frame->ctb_height - 1u ?
                      UINT32_C(1) : 0u) << 18);
      frame->slice_const = rpivid_idr_tile_slice_const(
        sps, frame, slice_base, end_x, end_y);
    }
  else if (pps->entropy_coding_sync_enabled)
    {
      if (frame->ctb_height > BCM2711_RPIVID_HEVC_MAX_SLICES)
        {
          return -ENOTSUP;
        }
      frame->tile_end = end_x;
      frame->mode = 1u | (UINT32_C(1) << 17) |
                    ((frame->ctb_height == 1u ? UINT32_C(1) : 0u) << 18);
      frame->slice_const = rpivid_idr_wpp_slice_const(
        sps, frame, slice_base, width_value, 0u);
    }
  else
    {
      frame->tile_end = end_x | (end_y << 16);
      frame->mode = UINT32_C(0x0000ffff) | (UINT32_C(1) << 17) |
                    (UINT32_C(1) << 18);
      frame->slice_const = slice_base | (width_value << 17) |
                           (height_value << 24);
    }
  return 0;
}

static int rpivid_pred_append_tiles(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame, uint32_t slice_base,
  uint32_t tiles, uint32_t message_count, const uint16_t *messages,
  struct bcm2711_rpivid_command_entry_s *entries, uint32_t capacity)
{
  uint32_t columns = (uint32_t)pps->num_tile_columns_minus1 + 1u;
  uint32_t tile_x = 0;
  uint32_t tile_y = 0;
  uint32_t start_x = 0;
  uint32_t start_y = 0;
  uint32_t end_x = pps->tile_column_width[0] - 1u;
  uint32_t end_y = pps->tile_row_height[0] - 1u;
  unsigned int index;
  int ret;

  if (capacity < 8u)
    {
      return -EINVAL;
    }
  ret = rpivid_pred_geometry_header_append(
    command, sps, pps, frame, 0u, message_count, messages, entries, capacity);
  if (ret < 0)
    {
      return ret;
    }

  index = 0;
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICESTART, 0u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART, 0u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,
                 frame->tile_end);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,
                 frame->tile_end);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                 frame->slice_const);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_QP,
                 frame->qp_register);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE, frame->mode);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL, 0u);
  ret = bcm2711_rpivid_command_append_batch(command, entries, index);
  if (ret < 0)
    {
      return ret;
    }

  for (uint32_t tile = 1u; tile < tiles; tile++)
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
                     rpivid_idr_tile_slice_const(
                       sps, frame, slice_base, end_x, end_y));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_QP,
                     frame->qp_register);
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE,
                     UINT32_C(0x0000ffff) |
                     ((end_x == frame->ctb_width - 1u ?
                       UINT32_C(1) : 0u) << 17) |
                     ((end_y == frame->ctb_height - 1u ?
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
  entries[0].value = frame->final_status;
  return bcm2711_rpivid_command_append_batch(command, entries, 1u);
}

static int rpivid_pred_append_wpp(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame, uint32_t slice_base,
  uint32_t width_value, uint32_t message_count, const uint16_t *messages,
  struct bcm2711_rpivid_command_entry_s *entries, uint32_t capacity)
{
  uint32_t end_x = frame->ctb_width - 1u;
  unsigned int index;
  int ret;

  if (capacity < 12u)
    {
      return -EINVAL;
    }
  ret = rpivid_pred_geometry_header_append(
    command, sps, pps, frame, 0u, message_count, messages, entries, capacity);
  if (ret < 0)
    {
      return ret;
    }

  index = 0;
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICESTART, 0u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART, 0u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND, end_x);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND, end_x);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                 frame->slice_const);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_QP,
                 frame->qp_register);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE, frame->mode);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL, 0u);
  ret = bcm2711_rpivid_command_append_batch(command, entries, index);
  if (ret < 0)
    {
      return ret;
    }

  for (uint32_t row = 1u; row < frame->ctb_height; row++)
    {
      index = 0;
      if (frame->ctb_width > 2u)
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
                     frame->ctb_width == 2u ?
                     BCM2711_RPIVID_HEVC_PROB_BACKUP :
                     BCM2711_RPIVID_HEVC_PROB_RELOAD);
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART, 0u);
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,
                     end_x | (row << 16));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                     rpivid_idr_wpp_slice_const(
                       sps, frame, slice_base, width_value, row));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_QP,
                     frame->qp_register);
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE,
                     1u | (UINT32_C(1) << 17) |
                     ((row + 1u == frame->ctb_height ?
                       UINT32_C(1) : 0u) << 18));
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,
                     row << 16);
      ret = bcm2711_rpivid_command_append_batch(command, entries, index);
      if (ret < 0)
        {
          return ret;
        }
    }

  if (frame->ctb_width > 2u)
    {
      uint32_t row = frame->ctb_height - 1u;

      index = 0;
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
  entries[0].value = frame->final_status;
  return bcm2711_rpivid_command_append_batch(command, entries, 1u);
}

struct rpivid_picture_slice_s
{
  bool dependent;
  uint32_t start_address;
  uint32_t start_row;
  uint32_t row_count;
  uint32_t start_tile;
  uint32_t tile_count;
  uint32_t tile_x;
  uint32_t tile_y;
  uint32_t start_x;
  uint32_t start_y;
  uint32_t slicestart;
  uint32_t sps0;
  uint32_t sps1;
  uint32_t pps;
  uint32_t qp_register;
  uint32_t slice_base;
  uint32_t width_value;
  uint32_t slice_messages[3];
};

static int rpivid_picture_slice_state(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  uint32_t ctb_size, uint32_t start_row,
  struct rpivid_picture_slice_s *state)
{
  int32_t slice_qp = 26 + pps->init_qp_minus26 +
                     slice->slice_qp_delta;

  if (slice_qp < 0 || slice_qp > 51)
    {
      return -ERANGE;
    }
  state->start_row = start_row;
  state->dependent = false;
  state->slicestart = start_row << 16;
  state->sps0 =
    ((uint32_t)(sps->log2_min_luma_coding_block_size_minus3 + 3u) << 0) |
    ((uint32_t)sps->log2_ctb_size << 4) |
    ((uint32_t)(sps->log2_min_luma_transform_block_size_minus2 + 2u) << 8) |
    ((uint32_t)(sps->log2_min_luma_transform_block_size_minus2 + 2u +
                sps->log2_diff_max_min_luma_transform_block_size) << 12) |
    ((uint32_t)(sps->bit_depth_luma_minus8 + 8u) << 16) |
    ((uint32_t)(sps->bit_depth_chroma_minus8 + 8u) << 20) |
    (sps->max_transform_hierarchy_depth_intra << 24) |
    (sps->max_transform_hierarchy_depth_inter << 28);
  state->sps1 =
    rpivid_sps1_value(sps);
  state->pps =
    ((uint32_t)(sps->log2_ctb_size - pps->diff_cu_qp_delta_depth) << 0) |
    ((uint32_t)pps->cu_qp_delta_enabled << 4) |
    ((uint32_t)pps->transquant_bypass_enabled << 5) |
    ((uint32_t)pps->transform_skip_enabled << 6) |
    ((uint32_t)pps->sign_data_hiding_enabled << 7) |
    ((uint32_t)((pps->cb_qp_offset + slice->cb_qp_offset) & 255) << 8) |
    ((uint32_t)((pps->cr_qp_offset + slice->cr_qp_offset) & 255) << 16) |
    ((uint32_t)pps->constrained_intra_pred << 24);
  state->qp_register = 6u * sps->bit_depth_luma_minus8 +
                       (uint32_t)slice_qp;
  state->slice_base =
    (2u << 12) | ((uint32_t)slice->sao_luma << 14) |
    ((uint32_t)slice->sao_chroma << 15);
  state->width_value = (sps->width & (ctb_size - 1u)) == 0 ?
                       ctb_size : (sps->width & (ctb_size - 1u));
  state->slice_messages[0] = UINT32_C(1) | (UINT32_C(1) << 14);
  state->slice_messages[1] =
    ((uint32_t)slice->beta_offset_div2 & 15u) |
    (((uint32_t)slice->tc_offset_div2 & 15u) << 4) |
    ((uint32_t)slice->deblocking_filter_disabled << 8) |
    ((uint32_t)slice->loop_filter_across_slices << 9) |
    ((uint32_t)pps->loop_filter_across_tiles_enabled << 10);
  state->slice_messages[2] =
    (((uint32_t)slice->cr_qp_offset & 31u) << 5) |
    ((uint32_t)slice->cb_qp_offset & 31u);
  return 0;
}

static int rpivid_picture_tile_by_index(
  const struct bcm2711_rpivid_hevc_pps_s *pps, uint32_t target,
  uint32_t *tile_x, uint32_t *tile_y, uint32_t *start_x,
  uint32_t *start_y, uint32_t *end_x, uint32_t *end_y)
{
  uint32_t columns = (uint32_t)pps->num_tile_columns_minus1 + 1u;
  uint32_t rows = (uint32_t)pps->num_tile_rows_minus1 + 1u;
  uint32_t row_start = 0;
  uint32_t index = 0;

  for (uint32_t y = 0; y < rows; y++)
    {
      uint32_t column_start = 0;

      for (uint32_t x = 0; x < columns; x++)
        {
          if (index == target)
            {
              *tile_x = x;
              *tile_y = y;
              *start_x = column_start;
              *start_y = row_start;
              *end_x = column_start + pps->tile_column_width[x] - 1u;
              *end_y = row_start + pps->tile_row_height[y] - 1u;
              return 0;
            }
          column_start += pps->tile_column_width[x];
          index++;
        }
      row_start += pps->tile_row_height[y];
    }
  return -EINVAL;
}

static int rpivid_picture_tile_containing(
  const struct bcm2711_rpivid_hevc_pps_s *pps, uint32_t ctb_width,
  uint32_t address, uint32_t *tile_index, uint32_t *tile_x,
  uint32_t *tile_y, uint32_t *start_x, uint32_t *start_y,
  uint32_t *end_x, uint32_t *end_y)
{
  uint32_t column = address % ctb_width;
  uint32_t row = address / ctb_width;
  uint32_t columns = (uint32_t)pps->num_tile_columns_minus1 + 1u;
  uint32_t rows = (uint32_t)pps->num_tile_rows_minus1 + 1u;
  uint32_t row_start = 0;
  uint32_t index = 0;

  for (uint32_t y = 0; y < rows; y++)
    {
      uint32_t column_start = 0;

      for (uint32_t x = 0; x < columns; x++)
        {
          uint32_t col_end = column_start + pps->tile_column_width[x] - 1u;
          uint32_t row_end = row_start + pps->tile_row_height[y] - 1u;

          if (column >= column_start && column <= col_end &&
              row >= row_start && row <= row_end)
            {
              *tile_index = index;
              *tile_x = x;
              *tile_y = y;
              *start_x = column_start;
              *start_y = row_start;
              *end_x = col_end;
              *end_y = row_end;
              return 0;
            }
          column_start += pps->tile_column_width[x];
          index++;
        }
      row_start += pps->tile_row_height[y];
    }
  return -EINVAL;
}

static int rpivid_picture_validate(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count, uint32_t *ctb_width, uint32_t *ctb_height,
  struct rpivid_picture_slice_s states[BCM2711_RPIVID_HEVC_MAX_SLICES])
{
  uint32_t ctb_size;
  uint32_t width;
  uint32_t height;
  uint32_t ctb_count;
  uint32_t row;

  if (sps == NULL || pps == NULL || packets == NULL)
    {
      return -EINVAL;
    }
  if (slice_count == 0)
    {
      return -EINVAL;
    }
  if (slice_count > BCM2711_RPIVID_HEVC_MAX_SLICES)
    {
      return -ENOTSUP;
    }
  if (!pps->entropy_coding_sync_enabled || pps->tiles_enabled ||
            sps->separate_colour_plane || sps->chroma_format_idc != 1u ||
      sps->bit_depth_luma_minus8 != sps->bit_depth_chroma_minus8 ||
      (sps->bit_depth_luma_minus8 != 0u &&
       sps->bit_depth_luma_minus8 != 2u))
    {
      return -ENOTSUP;
    }
  if (sps->log2_ctb_size < 3 || sps->log2_ctb_size > 6 ||
      sps->width == 0 || sps->height == 0)
    {
      return -EINVAL;
    }
  ctb_size = 1u << sps->log2_ctb_size;
  width = (sps->width + ctb_size - 1u) >> sps->log2_ctb_size;
  height = (sps->height + ctb_size - 1u) >> sps->log2_ctb_size;
  if (width == 0 || width > 64u || height == 0 ||
      height > BCM2711_RPIVID_HEVC_MAX_SLICES ||
      slice_count > height)
    {
      return -ERANGE;
    }
  ctb_count = width * height;
  for (uint32_t index = 0; index < slice_count; index++)
    {
      const struct bcm2711_rpivid_hevc_slice_packet_s *packet = &packets[index];
      const struct bcm2711_rpivid_hevc_slice_s *slice;
      uint32_t address;
      int ret;

      if (packet->slice == NULL || packet->nal == NULL)
        {
          return -EINVAL;
        }
      slice = packet->slice;
      if (pps->sps_id != sps->sps_id || slice->pps_id != pps->pps_id)
        {
          return -EINVAL;
        }
      if (!rpivid_i_picture_nal(slice->nal_unit_type))
        {
          return -ENOTSUP;
        }
      if (!slice->dependent_slice_segment && slice->slice_type != 2u)
        {
          return -ENOTSUP;
        }
      address = slice->slice_segment_address;
      if (index == 0)
        {
          if (!slice->first_slice_segment_in_pic || address != 0)
            {
              return -EINVAL;
            }
          row = 0;
        }
      else
        {
          if (slice->first_slice_segment_in_pic ||
              address >= ctb_count || (address % width) != 0)
            {
              return -EINVAL;
            }
          row = address / width;
          if (row <= states[index - 1u].start_row || row >= height)
            {
              return -EINVAL;
            }
        }
      if (slice->bit_size == 0 || (slice->bit_size & 7u) != 0 ||
          slice->bit_size / 8u > SIZE_MAX ||
          slice->data_byte_offset >= slice->bit_size / 8u)
        {
          return -EINVAL;
        }
      if (slice->dependent_slice_segment)
        {
          if (index == 0 || !pps->dependent_slice_segments_enabled)
            {
              return -EINVAL;
            }
          states[index] = states[index - 1u];
          states[index].dependent = true;
          states[index].start_address = address;
          states[index].start_row = row;
        }
      else
        {
          ret = rpivid_picture_slice_state(sps, pps, slice, ctb_size, row,
                                           &states[index]);
          if (ret < 0)
            {
              return ret;
            }
          states[index].start_address = address;
        }
    }
  for (uint32_t index = 0; index < slice_count; index++)
    {
      const struct bcm2711_rpivid_hevc_slice_s *slice =
        packets[index].slice;
      uint32_t next_row = index + 1u < slice_count ?
                          states[index + 1u].start_row : height;

      if (next_row <= states[index].start_row)
        {
          return -ERANGE;
        }
      states[index].row_count = next_row - states[index].start_row;
      if (states[index].dependent)
        {
          if (states[index].row_count != 1u ||
              slice->num_entry_point_offsets != 0)
            {
              return -EINVAL;
            }
        }
      else
        {
          bool dependent_follows = false;

          for (uint32_t probe = index + 1u; probe < slice_count; probe++)
            {
              dependent_follows |= states[probe].dependent;
            }
          if (slice->num_entry_point_offsets !=
                states[index].row_count - 1u &&
              (!dependent_follows ||
               slice->num_entry_point_offsets != height - 1u))
            {
              return -EINVAL;
            }
        }
    }
  *ctb_width = width;
  *ctb_height = height;
  return 0;
}

static int rpivid_tile_picture_validate(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count, uint32_t *ctb_width, uint32_t *ctb_height,
  uint32_t *tile_total,
  struct rpivid_picture_slice_s states[BCM2711_RPIVID_HEVC_MAX_SLICES])
{
  uint32_t ctb_size;
  uint32_t width;
  uint32_t height;
  uint32_t tiles;
  int ret;

  if (sps == NULL || pps == NULL || packets == NULL)
    {
      return -EINVAL;
    }
  if (slice_count == 0)
    {
      return -EINVAL;
    }
  if (slice_count > BCM2711_RPIVID_HEVC_MAX_SLICES)
    {
      return -ENOTSUP;
    }
  if (!pps->tiles_enabled || pps->entropy_coding_sync_enabled ||
            sps->separate_colour_plane || sps->chroma_format_idc != 1u ||
      sps->bit_depth_luma_minus8 != sps->bit_depth_chroma_minus8 ||
      (sps->bit_depth_luma_minus8 != 0u &&
       sps->bit_depth_luma_minus8 != 2u))
    {
      return -ENOTSUP;
    }
  if (sps->log2_ctb_size < 3 || sps->log2_ctb_size > 6 ||
      sps->width == 0 || sps->height == 0)
    {
      return -EINVAL;
    }
  ctb_size = 1u << sps->log2_ctb_size;
  width = (sps->width + ctb_size - 1u) >> sps->log2_ctb_size;
  height = (sps->height + ctb_size - 1u) >> sps->log2_ctb_size;
  if (width == 0 || width > 64u || height == 0 || height > 64u)
    {
      return -ERANGE;
    }
  ret = rpivid_idr_tile_geometry(pps, width, height, &tiles);
  if (ret < 0)
    {
      return ret;
    }
  for (uint32_t index = 0; index < slice_count; index++)
    {
      const struct bcm2711_rpivid_hevc_slice_packet_s *packet = &packets[index];
      const struct bcm2711_rpivid_hevc_slice_s *slice;
      uint32_t tile_index;
      uint32_t tile_x;
      uint32_t tile_y;
      uint32_t start_x;
      uint32_t start_y;
      uint32_t end_x;
      uint32_t end_y;

      if (packet->slice == NULL || packet->nal == NULL)
        {
          return -EINVAL;
        }
      slice = packet->slice;
      if (pps->sps_id != sps->sps_id || slice->pps_id != pps->pps_id)
        {
          return -EINVAL;
        }
      if (!rpivid_i_picture_nal(slice->nal_unit_type) ||
          (!slice->dependent_slice_segment && slice->slice_type != 2u))
        {
          return -ENOTSUP;
        }
      if (slice->first_slice_segment_in_pic != (index == 0))
        {
          return -EINVAL;
        }
      if (slice->bit_size == 0 || (slice->bit_size & 7u) != 0 ||
          slice->bit_size / 8u > SIZE_MAX ||
          slice->data_byte_offset >= slice->bit_size / 8u)
        {
          return -EINVAL;
        }
      if (slice->dependent_slice_segment)
        {
          if (index == 0 || !pps->dependent_slice_segments_enabled)
            {
              return -EINVAL;
            }
          ret = rpivid_picture_tile_containing(
                  pps, width, slice->slice_segment_address, &tile_index,
                  &tile_x, &tile_y, &start_x, &start_y, &end_x, &end_y);
          if (ret < 0 || tile_index != states[index - 1u].start_tile ||
              slice->slice_segment_address <= states[index - 1u].start_address)
            {
              return -EINVAL;
            }
          states[index] = states[index - 1u];
          states[index].dependent = true;
          states[index].start_address = slice->slice_segment_address;
          states[index].start_tile = tile_index;
          states[index].tile_x = tile_x;
          states[index].tile_y = tile_y;
          states[index].start_x = slice->slice_segment_address % width;
          states[index].start_y = slice->slice_segment_address / width;
        }
      else
        {
          ret = rpivid_picture_tile_containing(
                  pps, width, slice->slice_segment_address, &tile_index,
                  &tile_x, &tile_y, &start_x, &start_y, &end_x, &end_y);
          if (ret < 0 || (index == 0 && tile_index != 0) ||
              (index != 0 &&
               (tile_index < states[index - 1u].start_tile ||
                slice->slice_segment_address <=
                  states[index - 1u].start_address)))
            {
              return -EINVAL;
            }
          memset(&states[index], 0, sizeof(states[index]));
          ret = rpivid_picture_slice_state(sps, pps, slice, ctb_size, 0u,
                                           &states[index]);
          if (ret < 0)
            {
              return ret;
            }
          states[index].start_address = slice->slice_segment_address;
          states[index].start_tile = tile_index;
          states[index].tile_x = tile_x;
          states[index].tile_y = tile_y;
          states[index].start_x = slice->slice_segment_address % width;
          states[index].start_y = slice->slice_segment_address / width;
          states[index].slicestart =
            states[index].start_x | (states[index].start_y << 16);
        }
      (void)end_x;
      (void)end_y;
    }
  for (uint32_t index = 0; index < slice_count; index++)
    {
      const struct bcm2711_rpivid_hevc_slice_s *slice =
        packets[index].slice;

      if (states[index].dependent)
        {
          states[index].tile_count = 0;
          if (slice->num_entry_point_offsets != 0)
            {
              return -EINVAL;
            }
          continue;
        }
      uint32_t next_tile = tiles;
      for (uint32_t probe = index + 1u; probe < slice_count; probe++)
        {
          if (!states[probe].dependent)
            {
              next_tile = states[probe].start_tile;
              break;
            }
        }
      if ((index + 1u < slice_count && states[index + 1u].dependent) ||
          next_tile <= states[index].start_tile)
        {
          next_tile = states[index].start_tile + 1u;
        }
      states[index].tile_count = next_tile - states[index].start_tile;
      if (slice->num_entry_point_offsets != states[index].tile_count - 1u)
        {
          return -EINVAL;
        }
    }
  *ctb_width = width;
  *ctb_height = height;
  *tile_total = tiles;
  return 0;
}

static int rpivid_picture_bitstream_check(
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count,
  const struct bcm2711_rpivid_bitstream_bounce_s *bounce)
{
  size_t used = bounce == NULL ? 0 : bounce->used;

  for (uint32_t index = 0; index < slice_count; index++)
    {
      const struct bcm2711_rpivid_hevc_slice_s *slice = packets[index].slice;
      size_t total_bytes = (size_t)(slice->bit_size / 8u);
      size_t length = total_bytes - slice->data_byte_offset;
      uint64_t address;

      if (length == 0 || length > UINT32_MAX)
        {
          return -EOVERFLOW;
        }
      if (packets[index].dma_address != 0)
        {
          if (packets[index].dma_address >
              UINT64_MAX - slice->data_byte_offset)
            {
              return -EOVERFLOW;
            }
          address = packets[index].dma_address + slice->data_byte_offset;
          if (address == 0 ||
              address >= BCM2711_RPIVID_COMMAND_DEVICE_LIMIT ||
              (uint64_t)length >
                BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - address)
            {
              return -EOVERFLOW;
            }
        }
      else
        {
          size_t padded;

          if (bounce == NULL || bounce->identity != bounce ||
              !bounce->ready || bounce->buffer == NULL ||
              bounce->capacity == 0)
            {
              return -EINVAL;
            }
          if (bounce->fault)
            {
              return -EUCLEAN;
            }
          padded = (length + BCM2711_RPIVID_BITSTREAM_ALIGNMENT - 1u) &
                   ~(size_t)(BCM2711_RPIVID_BITSTREAM_ALIGNMENT - 1u);
          if (used > bounce->capacity ||
              padded > bounce->capacity - used)
            {
              return -ENOSPC;
            }
          if (bounce->device_address >
              UINT64_MAX - (uint64_t)used)
            {
              return -EOVERFLOW;
            }
          address = bounce->device_address + used;
          if (address == 0 ||
              address >= BCM2711_RPIVID_COMMAND_DEVICE_LIMIT ||
              (uint64_t)padded >
                BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - address)
            {
              return -EOVERFLOW;
            }
          used += padded;
        }
    }
  return 0;
}

static int rpivid_picture_wpp_pause(
  struct bcm2711_rpivid_command_s *command, uint32_t row,
  uint32_t ctb_height)
{
  struct bcm2711_rpivid_command_entry_s entries[4];

  entries[0].offset = BCM2711_RPIVID_CMD_REG_STATUS;
  entries[0].value = (row << 18) | UINT32_C(0x25);
  entries[1].offset = BCM2711_RPIVID_CMD_REG_TRANSFER;
  entries[1].value = BCM2711_RPIVID_HEVC_PROB_BACKUP;
  entries[2].offset = BCM2711_RPIVID_CMD_REG_MODE;
  entries[2].value = row + 1u == ctb_height ?
                     UINT32_C(0x70000) : UINT32_C(0x30000);
  entries[3].offset = BCM2711_RPIVID_CMD_REG_CONTROL;
  entries[3].value = (row << 16) + 2u;
  return bcm2711_rpivid_command_append_batch(command, entries, 4u);
}

static int rpivid_picture_wpp_entry(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  const struct rpivid_picture_slice_s *state, uint32_t row)
{
  struct bcm2711_rpivid_command_entry_s entries[12];
  uint32_t end_x = frame->ctb_width - 1u;
  unsigned int index = 0;
  int ret;

  if (frame->ctb_width > 2u)
    {
      ret = rpivid_picture_wpp_pause(command, row - 1u,
                                     frame->ctb_height);
      if (ret < 0)
        {
          return ret;
        }
    }
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_STATUS,
                 ((row - 1u) << 18) | (end_x << 5) | 2u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TRANSFER,
                 frame->ctb_width == 2u ?
                 BCM2711_RPIVID_HEVC_PROB_BACKUP :
                 BCM2711_RPIVID_HEVC_PROB_RELOAD);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART, 0u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,
                 end_x | (row << 16));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                 rpivid_idr_wpp_slice_const(sps, frame, state->slice_base,
                                             state->width_value, row));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_QP,
                 state->qp_register);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE,
                 1u | (UINT32_C(1) << 17) |
                 ((row + 1u == frame->ctb_height ? UINT32_C(1) : 0u)
                  << 18));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,
                 row << 16);
  return bcm2711_rpivid_command_append_batch(command, entries, index);
}

static int rpivid_picture_finish_previous(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  const struct rpivid_picture_slice_s *previous, uint32_t next_start_row)
{
  uint32_t end_row = next_start_row - 1u;
  uint32_t end_x = frame->ctb_width - 1u;
  struct bcm2711_rpivid_command_entry_s entries[2];
  unsigned int count = 0;
  int ret;

  for (uint32_t row = previous->start_row + 1u; row < next_start_row; row++)
    {
      ret = rpivid_picture_wpp_entry(command, sps, frame, previous, row);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (frame->ctb_width > 2u)
    {
      ret = rpivid_picture_wpp_pause(command, end_row, frame->ctb_height);
      if (ret < 0)
        {
          return ret;
        }
    }
  entries[count].offset = BCM2711_RPIVID_CMD_REG_STATUS;
  entries[count++].value = 1u | (end_x << 5) | (end_row << 18);
  if (frame->ctb_width == 2u)
    {
      entries[count].offset = BCM2711_RPIVID_CMD_REG_TRANSFER;
      entries[count++].value = BCM2711_RPIVID_HEVC_PROB_BACKUP;
    }
  return bcm2711_rpivid_command_append_batch(command, entries, count);
}

static int rpivid_picture_finish_last(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  const struct rpivid_picture_slice_s *last)
{
  struct bcm2711_rpivid_command_entry_s entry;
  int ret;

  for (uint32_t row = last->start_row + 1u; row < frame->ctb_height; row++)
    {
      ret = rpivid_picture_wpp_entry(command, sps, frame, last, row);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (frame->ctb_width > 2u)
    {
      ret = rpivid_picture_wpp_pause(command, frame->ctb_height - 1u,
                                     frame->ctb_height);
      if (ret < 0)
        {
          return ret;
        }
    }
  entry.offset = BCM2711_RPIVID_CMD_REG_STATUS;
  entry.value = 1u | ((frame->ctb_width - 1u) << 5) |
                ((frame->ctb_height - 1u) << 18);
  return bcm2711_rpivid_command_append_batch(command, &entry, 1u);
}

static int rpivid_picture_append_slice(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  const struct rpivid_picture_slice_s *state,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packet,
  uint32_t slice_index)
{
  struct bcm2711_rpivid_bitstream_request_s bitstream;
  struct bcm2711_rpivid_hevc_prob_request_s probability;
  struct bcm2711_rpivid_command_entry_s entries[16];
  size_t nal_size = (size_t)(packet->slice->bit_size / 8u);
  uint32_t end_x = frame->ctb_width - 1u;
  unsigned int index = 0;
  int ret;

  memset(&bitstream, 0, sizeof(bitstream));
  bitstream.data = packet->nal;
  bitstream.data_size = nal_size;
  bitstream.byte_offset = packet->slice->data_byte_offset;
  bitstream.bit_size = packet->slice->bit_size;
  bitstream.dma_address = packet->dma_address;
  bitstream.use_emulation_prevention = true;
  ret = bcm2711_rpivid_bitstream_append(command, bounce, &bitstream, NULL);
  if (ret < 0)
    {
      return ret;
    }

  if (!state->dependent || frame->ctb_width == 1u)
    {
      probability.slice_type = BCM2711_RPIVID_HEVC_SLICE_I;
      probability.cabac_init_flag = false;
      probability.slice_qp = (uint8_t)(state->qp_register -
                                       6u * sps->bit_depth_luma_minus8);
      ret = bcm2711_rpivid_hevc_probability_append(command, &probability,
                                                   NULL);
      if (ret < 0)
        {
          return ret;
        }
    }
  else
    {
      ret = bcm2711_rpivid_command_append(command,
                                          BCM2711_RPIVID_CMD_REG_TRANSFER,
                                          BCM2711_RPIVID_HEVC_PROB_RELOAD);
      if (ret < 0)
        {
          return ret;
        }
    }

  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICECMDS,
                 3u | (slice_index << 8));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_SLICE_MSG_FIRST,
                 state->slice_messages[0]);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 4u,
                 state->slice_messages[1]);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 8u,
                 state->slice_messages[2]);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SPS0, state->sps0);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SPS1, state->sps1);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_PPS, state->pps);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICESTART,
                 state->slicestart);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART, 0u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,
                 end_x | (state->start_row << 16));
  if (!state->dependent)
    {
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,
                     end_x | (state->start_row << 16));
    }
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                 rpivid_idr_wpp_slice_const(sps, frame, state->slice_base,
                                             state->width_value,
                                             state->start_row));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_QP,
                 state->qp_register);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE,
                 1u | (UINT32_C(1) << 17) |
                 ((state->start_row + 1u == frame->ctb_height ?
                   UINT32_C(1) : 0u) << 18));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,
                 state->start_row << 16);
  ret = bcm2711_rpivid_command_append_batch(command, entries, 7u);
  if (ret == 0 && slice_index == 0u && sps->scaling_list_enabled)
    ret = rpivid_scaling_append(command, &pps->scaling_list);
  if (ret == 0)
    ret = bcm2711_rpivid_command_append_batch(command, entries + 7u,
                                              index - 7u);
  return ret;
}

static int rpivid_picture_tile_step(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct rpivid_picture_slice_s *state, uint32_t previous_tile,
  uint32_t next_tile)
{
  struct bcm2711_rpivid_command_entry_s entries[8];
  uint32_t tile_x;
  uint32_t tile_y;
  uint32_t start_x;
  uint32_t start_y;
  uint32_t end_x;
  uint32_t end_y;
  unsigned int index = 0;
  int ret;

  ret = rpivid_picture_tile_by_index(pps, previous_tile, &tile_x, &tile_y,
                                     &start_x, &start_y, &end_x, &end_y);
  if (ret < 0)
    {
      return ret;
    }
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_STATUS,
                 (end_x << 5) | (end_y << 18) | 2u);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TRANSFER,
                 BCM2711_RPIVID_HEVC_PROB_RELOAD);
  ret = rpivid_picture_tile_by_index(pps, next_tile, &tile_x, &tile_y,
                                     &start_x, &start_y, &end_x, &end_y);
  if (ret < 0)
    {
      return ret;
    }
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART,
                 start_x | (start_y << 16));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,
                 end_x | (end_y << 16));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                 rpivid_idr_tile_slice_const(sps, frame, state->slice_base,
                                             end_x, end_y));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_QP,
                 state->qp_register);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE,
                 UINT32_C(0x0000ffff) |
                 ((end_x == frame->ctb_width - 1u ?
                   UINT32_C(1) : 0u) << 17) |
                 ((end_y == frame->ctb_height - 1u ?
                   UINT32_C(1) : 0u) << 18));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,
                 start_x | (start_y << 16));
  return bcm2711_rpivid_command_append_batch(command, entries, index);
}

static int rpivid_picture_tile_finish_previous(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct rpivid_picture_slice_s *previous, uint32_t next_start_tile)
{
  struct bcm2711_rpivid_command_entry_s entry;
  uint32_t tile_x;
  uint32_t tile_y;
  uint32_t start_x;
  uint32_t start_y;
  uint32_t end_x;
  uint32_t end_y;
  int ret;

  for (uint32_t tile = previous->start_tile + 1u;
       tile < next_start_tile; tile++)
    {
      ret = rpivid_picture_tile_step(command, sps, frame, pps, previous,
                                     tile - 1u, tile);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = rpivid_picture_tile_by_index(pps, next_start_tile - 1u,
                                     &tile_x, &tile_y, &start_x, &start_y,
                                     &end_x, &end_y);
  if (ret < 0)
    {
      return ret;
    }
  entry.offset = BCM2711_RPIVID_CMD_REG_STATUS;
  entry.value = 1u | (end_x << 5) | (end_y << 18);
  return bcm2711_rpivid_command_append_batch(command, &entry, 1u);
}

static int rpivid_picture_tile_finish_last(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct rpivid_picture_slice_s *last, uint32_t tile_total)
{
  struct bcm2711_rpivid_command_entry_s entry;
  int ret;

  for (uint32_t tile = last->start_tile + 1u; tile < tile_total; tile++)
    {
      ret = rpivid_picture_tile_step(command, sps, frame, pps, last,
                                     tile - 1u, tile);
      if (ret < 0)
        {
          return ret;
        }
    }
  entry.offset = BCM2711_RPIVID_CMD_REG_STATUS;
  entry.value = 1u | ((frame->ctb_width - 1u) << 5) |
                ((frame->ctb_height - 1u) << 18);
  return bcm2711_rpivid_command_append_batch(command, &entry, 1u);
}

static int rpivid_picture_tile_append_slice(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  const struct rpivid_picture_slice_s *state,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packet,
  uint32_t slice_index)
{
  struct bcm2711_rpivid_bitstream_request_s bitstream;
  struct bcm2711_rpivid_hevc_prob_request_s probability;
  struct bcm2711_rpivid_command_entry_s entries[16];
  size_t nal_size = (size_t)(packet->slice->bit_size / 8u);
  uint32_t tile_x;
  uint32_t tile_y;
  uint32_t start_x;
  uint32_t start_y;
  uint32_t end_x;
  uint32_t end_y;
  unsigned int index = 0;
  int ret;

  memset(&bitstream, 0, sizeof(bitstream));
  bitstream.data = packet->nal;
  bitstream.data_size = nal_size;
  bitstream.byte_offset = packet->slice->data_byte_offset;
  bitstream.bit_size = packet->slice->bit_size;
  bitstream.dma_address = packet->dma_address;
  bitstream.use_emulation_prevention = true;
  ret = bcm2711_rpivid_bitstream_append(command, bounce, &bitstream, NULL);
  if (ret < 0)
    {
      return ret;
    }

  if (!state->dependent)
    {
      probability.slice_type = BCM2711_RPIVID_HEVC_SLICE_I;
      probability.cabac_init_flag = false;
      probability.slice_qp = (uint8_t)(state->qp_register -
                                       6u * sps->bit_depth_luma_minus8);
      ret = bcm2711_rpivid_hevc_probability_append(command, &probability,
                                                   NULL);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = rpivid_picture_tile_by_index(pps, state->start_tile, &tile_x,
                                     &tile_y, &start_x, &start_y,
                                     &end_x, &end_y);
  if (ret < 0)
    {
      return ret;
    }

  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICECMDS,
                 3u | (slice_index << 8));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_SLICE_MSG_FIRST,
                 state->slice_messages[0]);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 4u,
                 state->slice_messages[1]);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 8u,
                 state->slice_messages[2]);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SPS0, state->sps0);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SPS1, state->sps1);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_PPS, state->pps);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICESTART,
                 state->slicestart);
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILESTART,
                 start_x | (start_y << 16));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_TILEEND,
                 end_x | (end_y << 16));
  if (!state->dependent)
    {
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,
                     end_x | (end_y << 16));
    }
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                 rpivid_idr_tile_slice_const(sps, frame, state->slice_base,
                                             end_x, end_y));
  if (!state->dependent)
    {
      rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_QP,
                     state->qp_register);
    }
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_MODE,
                 UINT32_C(0x0000ffff) |
                 ((end_x == frame->ctb_width - 1u ?
                   UINT32_C(1) : 0u) << 17) |
                 ((end_y == frame->ctb_height - 1u ?
                   UINT32_C(1) : 0u) << 18));
  rpivid_idr_add(entries, &index, BCM2711_RPIVID_CMD_REG_CONTROL,
                 state->start_x | (state->start_y << 16));
  (void)tile_x;
  (void)tile_y;
  ret = bcm2711_rpivid_command_append_batch(command, entries, 7u);
  if (ret == 0 && slice_index == 0u && sps->scaling_list_enabled)
    ret = rpivid_scaling_append(command, &pps->scaling_list);
  if (ret == 0)
    ret = bcm2711_rpivid_command_append_batch(command, entries + 7u,
                                              index - 7u);
  return ret;
}

static uint32_t rpivid_tile_picture_count(
  const struct rpivid_picture_slice_s *states, uint32_t slice_count,
  uint32_t tile_total)
{
  uint32_t count = 0;
  uint32_t distinct_tiles = 0;

  for (uint32_t index = 0; index < slice_count; index++)
    {
      if (states[index].dependent)
        {
          count += 17u;
        }
      else
        {
          count += 59u;
          bool first = true;

          for (uint32_t probe = 0; probe < index; probe++)
            {
              if (!states[probe].dependent &&
                  states[probe].start_tile == states[index].start_tile)
                {
                  first = false;
                  break;
                }
            }
          if (first)
            {
              distinct_tiles++;
            }
        }
    }
  count += (tile_total - distinct_tiles) * 8u;
  count += slice_count;
  return count;
}

static int rpivid_tile_picture_append(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count,
  struct bcm2711_rpivid_hevc_picture_plan_s *plan)
{
  struct rpivid_picture_slice_s states[BCM2711_RPIVID_HEVC_MAX_SLICES];
  struct bcm2711_rpivid_hevc_idr_plan_s frame;
  uint32_t width;
  uint32_t height;
  uint32_t tiles;
  uint32_t needed;
  uint32_t original_count;
  uint32_t original_padded;
  size_t original_used;
  int ret;

  ret = rpivid_tile_picture_validate(sps, pps, packets, slice_count,
                                     &width, &height, &tiles, states);
  if (ret < 0)
    {
      return ret;
    }
  needed = rpivid_tile_picture_count(states, slice_count, tiles) +
           (sps->scaling_list_enabled ? RPIVID_SCALING_RECORDS : 0u);
  ret = rpivid_idr_command_check(command, needed);
  if (ret < 0)
    {
      return ret;
    }
  ret = rpivid_picture_bitstream_check(packets, slice_count, bounce);
  if (ret < 0)
    {
      return ret;
    }

  original_used = bounce == NULL ? 0 : bounce->used;
  memset(&frame, 0, sizeof(frame));
  frame.ctb_width = width;
  frame.ctb_height = height;
  original_count = command->count;
  original_padded = command->padded_bytes;
  for (uint32_t index = 0; index < slice_count; index++)
    {
      if (index != 0)
        {
          if (states[index].dependent ||
              states[index].start_tile == states[index - 1u].start_tile)
            {
              uint32_t previous = states[index].start_address - 1u;
              struct bcm2711_rpivid_command_entry_s entry =
              {
                BCM2711_RPIVID_CMD_REG_STATUS,
                1u | ((previous % width) << 5) |
                ((previous / width) << 18)
              };

              ret = bcm2711_rpivid_command_append_batch(command, &entry, 1u);
            }
          else
            {
              ret = rpivid_picture_tile_finish_previous(
                      command, sps, &frame, pps, &states[index - 1u],
                      states[index].start_tile);
            }
          if (ret < 0)
            {
              goto rollback;
            }
        }
      ret = rpivid_picture_tile_append_slice(
              command, bounce, sps, pps, &frame, &states[index],
              &packets[index], index);
      if (ret < 0)
        {
          goto rollback;
        }
    }
  ret = rpivid_picture_tile_finish_last(
          command, sps, &frame, pps, &states[slice_count - 1u], tiles);
  if (ret < 0)
    {
      goto rollback;
    }
  if (plan != NULL)
    {
      plan->commands = needed;
      plan->slices = slice_count;
      plan->ctb_width = width;
      plan->ctb_height = height;
      plan->final_status = 1u | ((width - 1u) << 5) |
                           ((height - 1u) << 18);
    }
  return 0;

rollback:
  command->count = original_count;
  command->padded_bytes = original_padded;
  if (bounce != NULL)
    {
      bounce->used = original_used;
    }
  return ret;
}

static uint32_t rpivid_picture_count(
  const struct rpivid_picture_slice_s *states, uint32_t width,
  uint32_t height, uint32_t slice_count)
{
  uint32_t row_commands = 8u + (width > 2u ? 4u : 0u);
  uint32_t boundary_commands = width > 2u ? 5u : (width == 2u ? 2u : 1u);
  uint32_t count = 0;

  for (uint32_t index = 0; index < slice_count; index++)
    {
      count += states[index].dependent ? (width == 1u ? 58u : 19u) : 59u;
    }
  count += (height - slice_count) * row_commands;
  count += (slice_count - 1u) * boundary_commands;
  count += width > 2u ? 5u : 1u;
  return count;
}

uint32_t bcm2711_rpivid_hevc_picture_command_count(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count)
{
  struct rpivid_picture_slice_s states[BCM2711_RPIVID_HEVC_MAX_SLICES];
  uint32_t width;
  uint32_t height;
  uint32_t tiles;

  if (sps != NULL && pps != NULL && pps->tiles_enabled)
    {
      if (rpivid_tile_picture_validate(sps, pps, packets, slice_count,
                                       &width, &height, &tiles, states) < 0)
        {
          return 0;
        }
      return rpivid_tile_picture_count(states, slice_count, tiles) +
             (sps->scaling_list_enabled ? RPIVID_SCALING_RECORDS : 0u);
    }

  if (rpivid_picture_validate(sps, pps, packets, slice_count, &width,
                              &height, states) < 0)
    {
      return 0;
    }
  return rpivid_picture_count(states, width, height, slice_count) +
         (sps->scaling_list_enabled ? RPIVID_SCALING_RECORDS : 0u);
}

int bcm2711_rpivid_hevc_picture_append(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count,
  struct bcm2711_rpivid_hevc_picture_plan_s *plan)
{
  struct rpivid_picture_slice_s states[BCM2711_RPIVID_HEVC_MAX_SLICES];
  struct bcm2711_rpivid_hevc_idr_plan_s frame;
  uint32_t width;
  uint32_t height;
  uint32_t needed;
  uint32_t original_count;
  uint32_t original_padded;
  size_t original_used;
  int ret;

  if (command == NULL)
    {
      return -EINVAL;
    }
  if (pps != NULL && pps->tiles_enabled)
    {
      return rpivid_tile_picture_append(command, bounce, sps, pps, packets,
                                        slice_count, plan);
    }
  ret = rpivid_picture_validate(sps, pps, packets, slice_count, &width,
                                &height, states);
  if (ret < 0)
    {
      return ret;
    }
  needed = rpivid_picture_count(states, width, height, slice_count) +
           (sps->scaling_list_enabled ? RPIVID_SCALING_RECORDS : 0u);
  if (needed == 0)
    {
      return -EUCLEAN;
    }
  ret = rpivid_idr_command_check(command, needed);
  if (ret < 0)
    {
      return ret;
    }
  ret = rpivid_picture_bitstream_check(packets, slice_count, bounce);
  if (ret < 0)
    {
      return ret;
    }

  original_used = bounce == NULL ? 0 : bounce->used;
  memset(&frame, 0, sizeof(frame));
  frame.ctb_width = width;
  frame.ctb_height = height;
  original_count = command->count;
  original_padded = command->padded_bytes;
  for (uint32_t index = 0; index < slice_count; index++)
    {
      if (index != 0)
        {
          ret = rpivid_picture_finish_previous(
                  command, sps, &frame, &states[index - 1u],
                  states[index].start_row);
          if (ret < 0)
            {
              goto rollback;
            }
        }
      ret = rpivid_picture_append_slice(command, bounce, sps, pps, &frame,
                                        &states[index], &packets[index],
                                        index);
      if (ret < 0)
        {
          goto rollback;
        }
    }
  ret = rpivid_picture_finish_last(command, sps, &frame,
                                   &states[slice_count - 1u]);
  if (ret < 0)
    {
      goto rollback;
    }
  if (plan != NULL)
    {
      plan->commands = needed;
      plan->slices = slice_count;
      plan->ctb_width = width;
      plan->ctb_height = height;
      plan->final_status = 1u | ((width - 1u) << 5) |
                           ((height - 1u) << 18);
    }
  return 0;

rollback:
  command->count = original_count;
  command->padded_bytes = original_padded;
  if (bounce != NULL)
    {
      bounce->used = original_used;
    }
  return ret;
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
  if (!rpivid_i_picture_nal(slice->nal_unit_type))
    {
      return -ENOTSUP;
    }
  if (!slice->first_slice_segment_in_pic || slice->slice_type != 2u ||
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
      if (local.ctb_height > BCM2711_RPIVID_HEVC_MAX_SLICES)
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
    rpivid_sps1_value(sps);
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
      ret = rpivid_idr_append_wpp(command, sps, pps, &local, slice_const,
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
  ret = bcm2711_rpivid_command_append_batch(command, entries, 7u);
  if (ret == 0 && sps->scaling_list_enabled)
    {
      ret = rpivid_scaling_append(command, &pps->scaling_list);
    }
  if (ret == 0)
    {
      ret = bcm2711_rpivid_command_append_batch(command, entries + 7u,
                                                index - 7u);
    }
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

static uint32_t rpivid_pred_command_count(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice, uint8_t slice_type)
{
  uint32_t refs_l0;
  uint32_t refs_l1 = 0;
  uint32_t messages;
  uint32_t ctb_size;
  uint32_t width;
  uint32_t height;
  uint32_t tiles;
  uint32_t extra = 0;
  bool weighted;
  int ret;

  if (sps == NULL || pps == NULL || slice == NULL ||
      pps->sps_id != sps->sps_id || slice->pps_id != pps->pps_id ||
      (slice->nal_unit_type != BCM2711_RPIVID_HEVC_NAL_TRAIL_N &&
       slice->nal_unit_type != BCM2711_RPIVID_HEVC_NAL_TRAIL_R &&
       slice->nal_unit_type != BCM2711_RPIVID_HEVC_NAL_RASL_N &&
       slice->nal_unit_type != BCM2711_RPIVID_HEVC_NAL_RASL_R) ||
      slice->slice_type != slice_type || !slice->first_slice_segment_in_pic ||
      slice->dependent_slice_segment ||
      (pps->tiles_enabled && pps->entropy_coding_sync_enabled) ||
      slice->num_ref_idx_l0_active_minus1 > 14u ||
      slice->num_ref_idx_l1_active_minus1 > 14u)
    {
      return 0;
    }
  if (sps->log2_ctb_size < 3u || sps->log2_ctb_size > 6u ||
      sps->width == 0 || sps->height == 0)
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
      if (ret < 0 || tiles == 0 ||
          slice->num_entry_point_offsets != tiles - 1u)
        {
          return 0;
        }
      extra = 8u * (tiles - 1u);
    }
  else if (pps->entropy_coding_sync_enabled)
    {
      if (height > BCM2711_RPIVID_HEVC_MAX_SLICES ||
          slice->num_entry_point_offsets != height - 1u)
        {
          return 0;
        }
      extra = (height - 1u) * (8u + (width > 2u ? 4u : 0u)) +
              (width > 2u ? 4u : 0u);
    }
  else if (slice->num_entry_point_offsets != 0)
    {
      return 0;
    }
  refs_l0 = (uint32_t)slice->num_ref_idx_l0_active_minus1 + 1u;
  if (slice_type == 0u)
    {
      refs_l1 = (uint32_t)slice->num_ref_idx_l1_active_minus1 + 1u;
    }
  weighted = slice_type == 1u ? pps->weighted_pred : pps->weighted_bipred;
  messages = 3u + (refs_l0 + refs_l1) * (weighted ? 8u : 2u);
  if (messages > BCM2711_RPIVID_HEVC_SLICE_MAX_MESSAGES)
    {
      return 0;
    }
  return 57u + messages + extra +
         (sps->scaling_list_enabled ? RPIVID_SCALING_RECORDS : 0u);
}

uint32_t bcm2711_rpivid_hevc_p_command_count(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice)
{
  return rpivid_pred_command_count(sps, pps, slice, 1u);
}

uint32_t bcm2711_rpivid_hevc_b_command_count(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice)
{
  return rpivid_pred_command_count(sps, pps, slice, 0u);
}

static int rpivid_pred_reference_messages(
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_hevc_dpb_plan_s *dpb,
  bool list1, const uint8_t *list, uint32_t refs, bool weighted,
  uint16_t *messages, uint32_t *count)
{
  uint32_t luma_denom = list1 ?
    slice->pred_weight_l1.luma_log2_weight_denom :
    slice->pred_weight_l0.luma_log2_weight_denom;
  int32_t chroma_denom = (int32_t)luma_denom +
    (list1 ? slice->pred_weight_l1.delta_chroma_log2_weight_denom :
             slice->pred_weight_l0.delta_chroma_log2_weight_denom);

  if (luma_denom > 7u || (weighted &&
       (chroma_denom < 0 || chroma_denom > 7)))
    {
      return -EINVAL;
    }
  for (uint32_t index = 0; index < refs; index++)
    {
      uint8_t slot = list[index];
      int32_t poc;
      bool long_term = false;

      if (slot >= BCM2711_RPIVID_HEVC_DPB_MAX_PICTURES ||
          !dpb->references[slot].present)
        {
          return -EINVAL;
        }
      for (uint32_t long_index = 0; long_index < dpb->lt_count;
           long_index++)
        {
          if (dpb->lt[long_index].used_by_current &&
              dpb->lt[long_index].slot == slot)
            {
              long_term = true;
              break;
            }
        }
      poc = dpb->references[slot].pic_order_cnt;
      messages[(*count)++] = (uint16_t)slot |
                          (uint16_t)(long_term ? UINT16_C(1 << 4) :
                                                UINT16_C(0)) |
                          (uint16_t)(weighted ? UINT16_C(3 << 5) :
                                     UINT16_C(0));
      messages[(*count)++] = (uint16_t)poc;
      if (weighted)
        {
          int32_t luma_weight = (INT32_C(1) << luma_denom) +
            (list1 ? slice->pred_weight_l1.delta_luma_weight_l1[index] :
                     slice->pred_weight_l0.delta_luma_weight_l0[index]);
          int32_t chroma_weight[2];

          messages[(*count)++] = (uint16_t)(luma_denom |
            (((uint32_t)luma_weight & 0x1ffu) << 3));
          messages[(*count)++] = (uint16_t)(uint8_t)
            (list1 ? slice->pred_weight_l1.luma_offset_l1[index] :
                     slice->pred_weight_l0.luma_offset_l0[index]);
          for (unsigned int component = 0; component < 2u; component++)
            {
              int32_t offset;
              int32_t delta_weight;
              int32_t delta_offset;

              delta_weight = list1 ?
                slice->pred_weight_l1.delta_chroma_weight_l1[index][component] :
                slice->pred_weight_l0.delta_chroma_weight_l0[index][component];
              delta_offset = list1 ?
                slice->pred_weight_l1.delta_chroma_offset_l1[index][component] :
                slice->pred_weight_l0.delta_chroma_offset_l0[index][component];
              chroma_weight[component] = (INT32_C(1) << chroma_denom) +
                delta_weight;
              messages[(*count)++] = (uint16_t)((uint32_t)chroma_denom |
                (((uint32_t)chroma_weight[component] & 0x1ffu) << 3));
              offset = delta_offset -
                ((128 * chroma_weight[component]) >> chroma_denom) + 128;
              if (offset < INT8_MIN)
                {
                  offset = INT8_MIN;
                }
              else if (offset > INT8_MAX)
                {
                  offset = INT8_MAX;
                }
              messages[(*count)++] = (uint16_t)(uint8_t)offset;
            }
        }
    }
  (void)pps;
  return 0;
}

static int rpivid_pred_slice_messages(
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const struct bcm2711_rpivid_hevc_dpb_plan_s *dpb,
  uint16_t *messages, uint32_t *message_count)
{
  uint32_t l0_refs = (uint32_t)slice->num_ref_idx_l0_active_minus1 + 1u;
  uint32_t l1_refs = slice->slice_type == 0u ?
    (uint32_t)slice->num_ref_idx_l1_active_minus1 + 1u : 0u;
  uint32_t max_merge = 5u - slice->five_minus_max_num_merge_cand;
  bool bipred = slice->slice_type == 0u;
  bool weighted = bipred ? pps->weighted_bipred : pps->weighted_pred;
  bool collocated_from_l0 = !slice->slice_temporal_mvp_enabled ||
                            !bipred || slice->collocated_from_l0_flag;
  uint16_t command_slice;
  uint32_t count = 0;
  int ret;

  if (dpb->l0_count != l0_refs || dpb->l1_count != l1_refs)
    {
      return -EINVAL;
    }
  command_slice = (uint16_t)(bipred ? 3u : 2u) |
                  (uint16_t)(l0_refs << 2) | (uint16_t)(l1_refs << 6) |
                  (uint16_t)(max_merge << 11) |
                  (uint16_t)(dpb->no_backward_prediction << 10) |
                  (uint16_t)(collocated_from_l0 << 14);
  messages[count++] = command_slice;
  ret = rpivid_pred_reference_messages(
    pps, slice, dpb, false, dpb->l0, l0_refs, weighted,
    messages, &count);
  if (ret == 0 && bipred)
    {
      ret = rpivid_pred_reference_messages(
        pps, slice, dpb, true, dpb->l1, l1_refs, weighted,
        messages, &count);
    }
  if (ret < 0)
    {
      return ret;
    }
  messages[count++] =
    ((uint32_t)slice->beta_offset_div2 & 15u) |
    (((uint32_t)slice->tc_offset_div2 & 15u) << 4) |
    ((uint32_t)slice->deblocking_filter_disabled << 8) |
    ((uint32_t)slice->loop_filter_across_slices << 9) |
    ((uint32_t)pps->loop_filter_across_tiles_enabled << 10);
  messages[count++] =
    (((uint32_t)slice->cr_qp_offset & 31u) << 5) |
    ((uint32_t)slice->cb_qp_offset & 31u);
  if (count > BCM2711_RPIVID_HEVC_SLICE_MAX_MESSAGES)
    {
      return -EOVERFLOW;
    }
  *message_count = count;
  return 0;
}

static bool rpivid_pred_picture_nal(unsigned int type)
{
  return type == BCM2711_RPIVID_HEVC_NAL_TRAIL_N ||
         type == BCM2711_RPIVID_HEVC_NAL_TRAIL_R ||
         type == BCM2711_RPIVID_HEVC_NAL_RASL_N ||
         type == BCM2711_RPIVID_HEVC_NAL_RASL_R;
}

static int rpivid_pred_slice_message_count(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  uint8_t slice_type, uint32_t *message_count)
{
  uint32_t refs_l0;
  uint32_t refs_l1 = 0u;
  uint32_t messages;
  bool weighted;

  if (sps == NULL || pps == NULL || slice == NULL || message_count == NULL)
    {
      return -EINVAL;
    }
  if ((slice_type != BCM2711_RPIVID_HEVC_SLICE_P &&
       slice_type != BCM2711_RPIVID_HEVC_SLICE_B) ||
      slice->slice_type != slice_type)
    {
      return -ENOTSUP;
    }
  if (slice->num_ref_idx_l0_active_minus1 > 14u ||
      slice->num_ref_idx_l1_active_minus1 > 14u ||
      slice->five_minus_max_num_merge_cand > 5u)
    {
      return -ENOTSUP;
    }
  refs_l0 = (uint32_t)slice->num_ref_idx_l0_active_minus1 + 1u;
  if (slice_type == BCM2711_RPIVID_HEVC_SLICE_B)
    {
      refs_l1 = (uint32_t)slice->num_ref_idx_l1_active_minus1 + 1u;
    }
  weighted = slice_type == BCM2711_RPIVID_HEVC_SLICE_P ?
             pps->weighted_pred : pps->weighted_bipred;
  messages = 3u + (refs_l0 + refs_l1) * (weighted ? 8u : 2u);
  if (messages > BCM2711_RPIVID_HEVC_SLICE_MAX_MESSAGES)
    {
      return -ENOSPC;
    }
  *message_count = messages;
  return 0;
}

static int rpivid_pred_picture_state(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  uint32_t ctb_size, uint32_t start_row, uint8_t slice_type,
  struct rpivid_picture_slice_s *state)
{
  int32_t slice_qp;

  if (state == NULL || slice_type != slice->slice_type ||
      (slice_type != BCM2711_RPIVID_HEVC_SLICE_P &&
       slice_type != BCM2711_RPIVID_HEVC_SLICE_B) ||
      slice->five_minus_max_num_merge_cand > 5u ||
      slice->num_ref_idx_l0_active_minus1 > 14u ||
      slice->num_ref_idx_l1_active_minus1 > 14u)
    {
      return -ENOTSUP;
    }
  slice_qp = 26 + pps->init_qp_minus26 + slice->slice_qp_delta;
  if (slice_qp < 0 || slice_qp > 51)
    {
      return -ERANGE;
    }
  memset(state, 0, sizeof(*state));
  state->start_row = start_row;
  state->dependent = false;
  state->slicestart = start_row << 16;
  state->qp_register = 6u * sps->bit_depth_luma_minus8 +
                       (uint32_t)slice_qp;
  state->slice_base =
    ((5u - slice->five_minus_max_num_merge_cand) << 0) |
    (((uint32_t)slice->num_ref_idx_l0_active_minus1 + 1u) << 4) |
    (slice_type == BCM2711_RPIVID_HEVC_SLICE_B ?
      (((uint32_t)slice->num_ref_idx_l1_active_minus1 + 1u) << 8) |
      ((uint32_t)slice->mvd_l1_zero_flag << 16) : 0u) |
    (slice_type << 12) | ((uint32_t)slice->sao_luma << 14) |
    ((uint32_t)slice->sao_chroma << 15);
  state->width_value = (sps->width & (ctb_size - 1u)) == 0u ?
                       ctb_size : (sps->width & (ctb_size - 1u));
  return 0;
}

static int rpivid_pred_slice_common(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packet,
  uint8_t slice_type, uint32_t index)
{
  const struct bcm2711_rpivid_hevc_slice_s *slice = packet->slice;

  if (slice == NULL || packet->nal == NULL)
    {
      return -EINVAL;
    }
  if (pps->sps_id != sps->sps_id || slice->pps_id != pps->pps_id)
    {
      return -EINVAL;
    }
  if (!rpivid_pred_picture_nal(slice->nal_unit_type))
    {
      return -ENOTSUP;
    }
  if (slice->first_slice_segment_in_pic != (index == 0u))
    {
      return -ENOTSUP;
    }
  if (slice->dependent_slice_segment)
    {
      if (index == 0u || !pps->dependent_slice_segments_enabled)
        {
          return -EINVAL;
        }
    }
  else if (slice->slice_type != slice_type)
    {
      return -ENOTSUP;
    }
  if (slice->bit_size == 0 || (slice->bit_size & 7u) != 0 ||
      slice->bit_size / 8u > SIZE_MAX ||
      slice->data_byte_offset >= slice->bit_size / 8u)
    {
      return -EINVAL;
    }
  return 0;
}

static int rpivid_pred_wpp_validate(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count, uint8_t slice_type, uint32_t *ctb_width,
  uint32_t *ctb_height,
  struct rpivid_picture_slice_s states[BCM2711_RPIVID_HEVC_MAX_SLICES])
{
  uint32_t ctb_size;
  uint32_t width;
  uint32_t height;
  uint32_t ctb_count;

  if (sps == NULL || pps == NULL || packets == NULL ||
      ctb_width == NULL || ctb_height == NULL)
    {
      return -EINVAL;
    }
  if (slice_count == 0u)
    {
      return -EINVAL;
    }
  if (slice_count > BCM2711_RPIVID_HEVC_MAX_SLICES)
    {
      return -ENOTSUP;
    }
  if (!pps->entropy_coding_sync_enabled || pps->tiles_enabled ||
      sps->separate_colour_plane || sps->chroma_format_idc != 1u ||
      sps->bit_depth_luma_minus8 != sps->bit_depth_chroma_minus8 ||
      (sps->bit_depth_luma_minus8 != 0u &&
       sps->bit_depth_luma_minus8 != 2u) ||
      (slice_type != BCM2711_RPIVID_HEVC_SLICE_P &&
       slice_type != BCM2711_RPIVID_HEVC_SLICE_B))
    {
      return -ENOTSUP;
    }
  if (sps->log2_ctb_size < 3u || sps->log2_ctb_size > 6u ||
      sps->width == 0 || sps->height == 0)
    {
      return -EINVAL;
    }
  ctb_size = 1u << sps->log2_ctb_size;
  width = (sps->width + ctb_size - 1u) >> sps->log2_ctb_size;
  height = (sps->height + ctb_size - 1u) >> sps->log2_ctb_size;
  if (width == 0u || width > 64u || height == 0u ||
      height > BCM2711_RPIVID_HEVC_MAX_SLICES || slice_count > height)
    {
      return -ERANGE;
    }
  ctb_count = width * height;
  memset(states, 0, sizeof(*states) * slice_count);
  for (uint32_t index = 0; index < slice_count; index++)
    {
      const struct bcm2711_rpivid_hevc_slice_packet_s *packet =
        &packets[index];
      const struct bcm2711_rpivid_hevc_slice_s *slice = packet->slice;
      uint32_t address;
      uint32_t row;
      int ret = rpivid_pred_slice_common(sps, pps, packet, slice_type,
                                         index);

      if (ret < 0)
        {
          return ret;
        }
      if (index != 0u &&
          slice->nal_unit_type != packets[0].slice->nal_unit_type)
        {
          return -ENOTSUP;
        }
      address = slice->slice_segment_address;
      if (index == 0u)
        {
          if (address != 0u)
            {
              return -EINVAL;
            }
          row = 0u;
        }
      else
        {
          if (address >= ctb_count || address % width != 0u)
            {
              return -EINVAL;
            }
          row = address / width;
          if (row <= states[index - 1u].start_row || row >= height)
            {
              return -EINVAL;
            }
        }
      if (slice->dependent_slice_segment)
        {
          states[index] = states[index - 1u];
          states[index].dependent = true;
          states[index].start_address = address;
          states[index].start_row = row;
        }
      else
        {
          ret = rpivid_pred_picture_state(sps, pps, slice, ctb_size, row,
                                          slice_type, &states[index]);
          if (ret < 0)
            {
              return ret;
            }
          states[index].start_address = address;
        }
    }
  for (uint32_t index = 0; index < slice_count; index++)
    {
      uint32_t next_row = index + 1u < slice_count ?
                          states[index + 1u].start_row : height;

      if (next_row <= states[index].start_row)
        {
          return -ERANGE;
        }
      states[index].row_count = next_row - states[index].start_row;
      if (states[index].dependent)
        {
          if (states[index].row_count != 1u ||
              packets[index].slice->num_entry_point_offsets != 0u)
            {
              return -EINVAL;
            }
        }
      else
        {
          bool dependent_follows = false;

          for (uint32_t probe = index + 1u; probe < slice_count; probe++)
            {
              dependent_follows |= states[probe].dependent;
            }
          if (packets[index].slice->num_entry_point_offsets !=
                states[index].row_count - 1u &&
              (!dependent_follows ||
               packets[index].slice->num_entry_point_offsets != height - 1u))
            {
              return -EINVAL;
            }
        }
    }
  *ctb_width = width;
  *ctb_height = height;
  return 0;
}

static int rpivid_pred_tile_validate(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count, uint8_t slice_type, uint32_t *ctb_width,
  uint32_t *ctb_height, uint32_t *tile_total,
  struct rpivid_picture_slice_s states[BCM2711_RPIVID_HEVC_MAX_SLICES])
{
  uint32_t ctb_size;
  uint32_t width;
  uint32_t height;
  uint32_t tiles;
  int ret;

  if (sps == NULL || pps == NULL || packets == NULL ||
      ctb_width == NULL || ctb_height == NULL || tile_total == NULL)
    {
      return -EINVAL;
    }
  if (slice_count == 0u)
    {
      return -EINVAL;
    }
  if (slice_count > BCM2711_RPIVID_HEVC_MAX_SLICES)
    {
      return -ENOTSUP;
    }
  if (!pps->tiles_enabled || pps->entropy_coding_sync_enabled ||
      sps->separate_colour_plane || sps->chroma_format_idc != 1u ||
      sps->bit_depth_luma_minus8 != sps->bit_depth_chroma_minus8 ||
      (sps->bit_depth_luma_minus8 != 0u &&
       sps->bit_depth_luma_minus8 != 2u) ||
      (slice_type != BCM2711_RPIVID_HEVC_SLICE_P &&
       slice_type != BCM2711_RPIVID_HEVC_SLICE_B))
    {
      return -ENOTSUP;
    }
  if (sps->log2_ctb_size < 3u || sps->log2_ctb_size > 6u ||
      sps->width == 0 || sps->height == 0)
    {
      return -EINVAL;
    }
  ctb_size = 1u << sps->log2_ctb_size;
  width = (sps->width + ctb_size - 1u) >> sps->log2_ctb_size;
  height = (sps->height + ctb_size - 1u) >> sps->log2_ctb_size;
  if (width == 0u || width > 64u || height == 0u || height > 64u)
    {
      return -ERANGE;
    }
  ret = rpivid_idr_tile_geometry(pps, width, height, &tiles);
  if (ret < 0)
    {
      return ret;
    }
  memset(states, 0, sizeof(*states) * slice_count);
  for (uint32_t index = 0; index < slice_count; index++)
    {
      const struct bcm2711_rpivid_hevc_slice_packet_s *packet =
        &packets[index];
      const struct bcm2711_rpivid_hevc_slice_s *slice = packet->slice;
      uint32_t tile_index;
      uint32_t tile_x;
      uint32_t tile_y;
      uint32_t start_x;
      uint32_t start_y;
      uint32_t end_x;
      uint32_t end_y;

      ret = rpivid_pred_slice_common(sps, pps, packet, slice_type, index);
      if (ret < 0)
        {
          return ret;
        }
      if (index != 0u &&
          slice->nal_unit_type != packets[0].slice->nal_unit_type)
        {
          return -ENOTSUP;
        }
      ret = rpivid_picture_tile_containing(
              pps, width, slice->slice_segment_address, &tile_index,
              &tile_x, &tile_y, &start_x, &start_y, &end_x, &end_y);
      if (ret < 0)
        {
          return -EINVAL;
        }
      if (slice->dependent_slice_segment)
        {
          if (index == 0u ||
              tile_index != states[index - 1u].start_tile ||
              slice->slice_segment_address <=
                states[index - 1u].start_address)
            {
              return -EINVAL;
            }
          states[index] = states[index - 1u];
          states[index].dependent = true;
          states[index].start_address = slice->slice_segment_address;
          states[index].start_tile = tile_index;
          states[index].tile_x = tile_x;
          states[index].tile_y = tile_y;
          states[index].start_x = slice->slice_segment_address % width;
          states[index].start_y = slice->slice_segment_address / width;
        }
      else
        {
          if (slice->slice_segment_address != start_y * width + start_x ||
              (index == 0u && tile_index != 0u) ||
              (index != 0u &&
               (tile_index <= states[index - 1u].start_tile ||
                slice->slice_segment_address <=
                  states[index - 1u].start_address)))
            {
              return -EINVAL;
            }
          ret = rpivid_pred_picture_state(sps, pps, slice, ctb_size, 0u,
                                          slice_type, &states[index]);
          if (ret < 0)
            {
              return ret;
            }
          states[index].start_address = slice->slice_segment_address;
          states[index].start_tile = tile_index;
          states[index].tile_x = tile_x;
          states[index].tile_y = tile_y;
          states[index].start_x = start_x;
          states[index].start_y = start_y;
          states[index].slicestart = start_x | (start_y << 16);
        }
      (void)end_x;
      (void)end_y;
    }
  for (uint32_t index = 0; index < slice_count; index++)
    {
      if (states[index].dependent)
        {
          states[index].tile_count = 0u;
          if (packets[index].slice->num_entry_point_offsets != 0u)
            {
              return -EINVAL;
            }
          continue;
        }
      uint32_t next_tile = tiles;
      for (uint32_t probe = index + 1u; probe < slice_count; probe++)
        {
          if (!states[probe].dependent)
            {
              next_tile = states[probe].start_tile;
              break;
            }
        }
      if ((index + 1u < slice_count && states[index + 1u].dependent) ||
          next_tile <= states[index].start_tile)
        {
          next_tile = states[index].start_tile + 1u;
        }
      states[index].tile_count = next_tile - states[index].start_tile;
      if (packets[index].slice->num_entry_point_offsets !=
          states[index].tile_count - 1u)
        {
          return -EINVAL;
        }
    }
  *ctb_width = width;
  *ctb_height = height;
  *tile_total = tiles;
  return 0;
}

static bool rpivid_pred_dpb_picture_matches(
  const struct bcm2711_rpivid_hevc_dpb_plan_s *first,
  const struct bcm2711_rpivid_hevc_dpb_plan_s *next)
{
  return first->generation == next->generation &&
         first->current_poc == next->current_poc &&
         first->current_poc_lsb == next->current_poc_lsb &&
         first->rps_mask == next->rps_mask &&
         first->remove_mask == next->remove_mask &&
         first->drop_mask == next->drop_mask &&
         first->current_slot == next->current_slot &&
         first->current_nal_type == next->current_nal_type &&
         first->current_slice_type == next->current_slice_type &&
         first->current_temporal_id_plus1 ==
           next->current_temporal_id_plus1 &&
         first->max_reorder_pics == next->max_reorder_pics &&
         first->rps_count == next->rps_count &&
         first->lt_count == next->lt_count &&
         first->current_reference == next->current_reference &&
         first->reset_dpb == next->reset_dpb &&
         first->suppress_output == next->suppress_output &&
         first->suppress_rasl_output == next->suppress_rasl_output &&
         first->collocated_valid == next->collocated_valid &&
         first->collocated_slot == next->collocated_slot &&
         memcmp(first->rps, next->rps,
                (size_t)first->rps_count * sizeof(first->rps[0])) == 0 &&
         memcmp(first->lt, next->lt,
                (size_t)first->lt_count * sizeof(first->lt[0])) == 0 &&
         memcmp(first->references, next->references,
                sizeof(first->references)) == 0;
}

static void rpivid_pred_picture_frame_fill(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  uint32_t width, uint32_t height,
  struct bcm2711_rpivid_hevc_idr_plan_s *frame)
{
  memset(frame, 0, sizeof(*frame));
  frame->ctb_width = width;
  frame->ctb_height = height;
  frame->sps0 =
    ((uint32_t)(sps->log2_min_luma_coding_block_size_minus3 + 3u) << 0) |
    ((uint32_t)sps->log2_ctb_size << 4) |
    ((uint32_t)(sps->log2_min_luma_transform_block_size_minus2 + 2u) << 8) |
    ((uint32_t)(sps->log2_min_luma_transform_block_size_minus2 + 2u +
                sps->log2_diff_max_min_luma_transform_block_size) << 12) |
    ((uint32_t)(sps->bit_depth_luma_minus8 + 8u) << 16) |
    ((uint32_t)(sps->bit_depth_chroma_minus8 + 8u) << 20) |
    (sps->max_transform_hierarchy_depth_intra << 24) |
    (sps->max_transform_hierarchy_depth_inter << 28);
  frame->sps1 = rpivid_sps1_value(sps);
  frame->pps =
    ((uint32_t)(sps->log2_ctb_size - pps->diff_cu_qp_delta_depth) << 0) |
    ((uint32_t)pps->cu_qp_delta_enabled << 4) |
    ((uint32_t)pps->transquant_bypass_enabled << 5) |
    ((uint32_t)pps->transform_skip_enabled << 6) |
    ((uint32_t)pps->sign_data_hiding_enabled << 7) |
    (((uint32_t)((pps->cb_qp_offset + slice->cb_qp_offset) & 255)) << 8) |
    (((uint32_t)((pps->cr_qp_offset + slice->cr_qp_offset) & 255)) << 16) |
    ((uint32_t)pps->constrained_intra_pred << 24);
  frame->final_status = 1u | ((width - 1u) << 5) | ((height - 1u) << 18);
}

static int rpivid_pred_picture_header_append(
  struct bcm2711_rpivid_command_s *command,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  uint32_t slice_index, uint32_t message_count, const uint16_t *messages)
{
  struct bcm2711_rpivid_command_entry_s entries[32];
  uint32_t message = 0u;
  int ret;

  if (message_count > BCM2711_RPIVID_HEVC_SLICE_MAX_MESSAGES ||
      (message_count != 0u && messages == NULL))
    {
      return -EINVAL;
    }
  ret = bcm2711_rpivid_command_append(
    command, BCM2711_RPIVID_CMD_REG_SLICECMDS,
    message_count | (slice_index << 8));
  while (ret == 0 && message < message_count)
    {
      uint32_t batch = message_count - message;

      if (batch > 32u)
        {
          batch = 32u;
        }
      for (uint32_t index = 0u; index < batch; index++)
        {
          entries[index] = (struct bcm2711_rpivid_command_entry_s)
            { BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 4u * (message + index),
              messages[message + index] };
        }
      ret = bcm2711_rpivid_command_append_batch(command, entries, batch);
      message += batch;
    }
  if (ret == 0)
    {
      entries[0] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_SPS0, frame->sps0 };
      entries[1] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_SPS1, frame->sps1 };
      entries[2] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_PPS, frame->pps };
      ret = bcm2711_rpivid_command_append_batch(command, entries, 3u);
    }
  if (ret == 0 && slice_index == 0u && sps->scaling_list_enabled)
    {
      ret = rpivid_scaling_append(command, &pps->scaling_list);
    }
  return ret;
}

static int rpivid_pred_picture_wpp_append_slice(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  const struct rpivid_picture_slice_s *state,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packet,
  uint32_t slice_index, uint8_t slice_type, uint32_t message_count,
  const uint16_t *messages)
{
  struct bcm2711_rpivid_bitstream_request_s bitstream;
  struct bcm2711_rpivid_hevc_prob_request_s probability;
  struct bcm2711_rpivid_command_entry_s geometry[8];
  const struct bcm2711_rpivid_hevc_slice_s *slice = packet->slice;
  uint32_t end_x = frame->ctb_width - 1u;
  unsigned int index = 0;
  int ret;

  memset(&bitstream, 0, sizeof(bitstream));
  bitstream.data = packet->nal;
  bitstream.data_size = (size_t)(slice->bit_size / 8u);
  bitstream.byte_offset = slice->data_byte_offset;
  bitstream.bit_size = slice->bit_size;
  bitstream.dma_address = packet->dma_address;
  bitstream.use_emulation_prevention = true;
  ret = bcm2711_rpivid_bitstream_append(command, bounce, &bitstream, NULL);
  if (ret < 0)
    {
      return ret;
    }
  if (!state->dependent || frame->ctb_width == 1u)
    {
      probability.slice_type = slice_type;
      probability.cabac_init_flag = slice->cabac_init_flag;
      probability.slice_qp = (uint8_t)(state->qp_register -
                                       6u * sps->bit_depth_luma_minus8);
      ret = bcm2711_rpivid_hevc_probability_append(command, &probability,
                                                   NULL);
    }
  else
    {
      ret = bcm2711_rpivid_command_append(command,
                                          BCM2711_RPIVID_CMD_REG_TRANSFER,
                                          BCM2711_RPIVID_HEVC_PROB_RELOAD);
    }
  if (ret == 0)
    {
      ret = rpivid_pred_picture_header_append(
        command, sps, pps, frame, slice_index, message_count, messages);
    }
  if (ret < 0)
    {
      return ret;
    }

  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_SLICESTART,
                 state->slicestart);
  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_TILESTART, 0u);
  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_TILEEND,
                 end_x | (state->start_row << 16));
  if (!state->dependent)
    {
      rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,
                     end_x | (state->start_row << 16));
    }
  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                 rpivid_idr_wpp_slice_const(
                   sps, frame, state->slice_base, state->width_value,
                   state->start_row));
  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_QP,
                 state->qp_register);
  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_MODE,
                 1u | (UINT32_C(1) << 17) |
                 ((state->start_row + 1u == frame->ctb_height ?
                   UINT32_C(1) : 0u) << 18));
  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_CONTROL,
                 state->start_row << 16);
  return bcm2711_rpivid_command_append_batch(command, geometry, index);
}

static int rpivid_pred_picture_tile_append_slice(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_idr_plan_s *frame,
  const struct rpivid_picture_slice_s *state,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packet,
  uint32_t slice_index, uint8_t slice_type, uint32_t message_count,
  const uint16_t *messages)
{
  struct bcm2711_rpivid_bitstream_request_s bitstream;
  struct bcm2711_rpivid_hevc_prob_request_s probability;
  struct bcm2711_rpivid_command_entry_s geometry[8];
  const struct bcm2711_rpivid_hevc_slice_s *slice = packet->slice;
  uint32_t tile_x;
  uint32_t tile_y;
  uint32_t start_x;
  uint32_t start_y;
  uint32_t end_x;
  uint32_t end_y;
  unsigned int index = 0;
  int ret;

  memset(&bitstream, 0, sizeof(bitstream));
  bitstream.data = packet->nal;
  bitstream.data_size = (size_t)(slice->bit_size / 8u);
  bitstream.byte_offset = slice->data_byte_offset;
  bitstream.bit_size = slice->bit_size;
  bitstream.dma_address = packet->dma_address;
  bitstream.use_emulation_prevention = true;
  ret = bcm2711_rpivid_bitstream_append(command, bounce, &bitstream, NULL);
  if (ret < 0)
    {
      return ret;
    }
  if (!state->dependent)
    {
      probability.slice_type = slice_type;
      probability.cabac_init_flag = slice->cabac_init_flag;
      probability.slice_qp = (uint8_t)(state->qp_register -
                                       6u * sps->bit_depth_luma_minus8);
      ret = bcm2711_rpivid_hevc_probability_append(command, &probability,
                                                   NULL);
    }
  else
    {
      ret = 0;
    }
  if (ret == 0)
    {
      ret = rpivid_pred_picture_header_append(
        command, sps, pps, frame, slice_index, message_count, messages);
    }
  if (ret < 0)
    {
      return ret;
    }

  ret = rpivid_picture_tile_by_index(pps, state->start_tile, &tile_x,
                                     &tile_y, &start_x, &start_y,
                                     &end_x, &end_y);
  if (ret < 0)
    {
      return ret;
    }
  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_SLICESTART,
                 state->slicestart);
  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_TILESTART,
                 start_x | (start_y << 16));
  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_TILEEND,
                 end_x | (end_y << 16));
  if (!state->dependent)
    {
      rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_BEGINTILEEND,
                     end_x | (end_y << 16));
    }
  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_SLICE,
                 rpivid_idr_tile_slice_const(
                   sps, frame, state->slice_base, end_x, end_y));
  if (!state->dependent)
    {
      rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_QP,
                     state->qp_register);
    }
  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_MODE,
                 UINT32_C(0x0000ffff) |
                 ((end_x == frame->ctb_width - 1u ?
                   UINT32_C(1) : 0u) << 17) |
                 ((end_y == frame->ctb_height - 1u ?
                   UINT32_C(1) : 0u) << 18));
  rpivid_idr_add(geometry, &index, BCM2711_RPIVID_CMD_REG_CONTROL,
                 start_x | (start_y << 16));
  (void)tile_x;
  (void)tile_y;
  return bcm2711_rpivid_command_append_batch(command, geometry, index);
}

static int rpivid_pred_picture_dpb_preflight(
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count, uint8_t slice_type,
  struct bcm2711_rpivid_hevc_dpb_plan_s *first_plan)
{
  struct bcm2711_rpivid_hevc_dpb_plan_s first;
  uint32_t inherited_messages = 0u;

  for (uint32_t index = 0; index < slice_count; index++)
    {
      struct bcm2711_rpivid_hevc_dpb_plan_s current;
      uint32_t expected_messages;
      if (packets[index].slice->dependent_slice_segment)
        {
          if (inherited_messages == 0u)
            {
              return -EUCLEAN;
            }
          continue;
        }
      int ret = index == 0u ?
        bcm2711_rpivid_hevc_dpb_prepare(
          dpb, sps, pps, packets[index].slice, &current) :
        bcm2711_rpivid_hevc_dpb_prepare_slice(
          dpb, sps, pps, packets[index].slice, &current);

      if (ret < 0)
        {
          return ret;
        }
      if (index == 0u)
        {
          first = current;
        }
      else if (!rpivid_pred_dpb_picture_matches(&first, &current))
        {
          return -EINVAL;
        }
      ret = rpivid_pred_slice_message_count(
        sps, pps, packets[index].slice, slice_type, &expected_messages);
      if (ret < 0)
        {
          return ret;
        }
      inherited_messages = expected_messages;
    }
  if (first_plan != NULL)
    {
      *first_plan = first;
    }
  return 0;
}

uint32_t bcm2711_rpivid_hevc_pred_picture_command_count(
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count, uint8_t slice_type)
{
  struct rpivid_picture_slice_s states[BCM2711_RPIVID_HEVC_MAX_SLICES];
  uint32_t width;
  uint32_t height;
  uint32_t tiles = 1u;
  uint32_t count = 0u;
  uint32_t inherited_messages = 0u;
  uint32_t independent_tiles = 0u;
  bool tile_mode;
  int ret;

  if (sps == NULL || pps == NULL || packets == NULL)
    {
      return 0u;
    }
  tile_mode = pps->tiles_enabled;
  if (tile_mode)
    {
      ret = rpivid_pred_tile_validate(sps, pps, packets, slice_count,
                                      slice_type, &width, &height, &tiles,
                                      states);
    }
  else
    {
      ret = rpivid_pred_wpp_validate(sps, pps, packets, slice_count,
                                     slice_type, &width, &height, states);
    }
  if (ret < 0)
    {
      return 0u;
    }
  for (uint32_t index = 0; index < slice_count; index++)
    {
      uint32_t messages;

      if (states[index].dependent)
        {
          if (inherited_messages == 0u)
            {
              return 0u;
            }
          messages = inherited_messages;
          if (tile_mode)
            {
              count += 14u + messages;
            }
          else
            {
              count += (width == 1u ? 55u : 16u) + messages;
            }
        }
      else
        {
          ret = rpivid_pred_slice_message_count(
            sps, pps, packets[index].slice, slice_type, &messages);
          if (ret < 0)
            {
              return 0u;
            }
          inherited_messages = messages;
          independent_tiles++;
          count += 56u + messages;
        }
    }
  if (tile_mode)
    {
      count += (tiles - independent_tiles) * 8u + slice_count;
    }
  else
    {
      uint32_t row_commands = 8u + (width > 2u ? 4u : 0u);
      uint32_t boundary_commands = width > 2u ? 5u :
                                   width == 2u ? 2u : 1u;

      count += (height - slice_count) * row_commands;
      count += (slice_count - 1u) * boundary_commands;
      count += width > 2u ? 5u : 1u;
    }
  if (sps->scaling_list_enabled)
    {
      count += RPIVID_SCALING_RECORDS;
    }
  return count;
}

int bcm2711_rpivid_hevc_pred_picture_append(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_packet_s *packets,
  uint32_t slice_count, uint8_t slice_type,
  struct bcm2711_rpivid_hevc_dpb_plan_s *dpb_plan,
  struct bcm2711_rpivid_hevc_pred_picture_plan_s *plan)
{
  struct rpivid_picture_slice_s states[BCM2711_RPIVID_HEVC_MAX_SLICES];
  struct bcm2711_rpivid_hevc_dpb_plan_s first_dpb;
  struct bcm2711_rpivid_hevc_idr_plan_s frame;
  uint16_t messages[BCM2711_RPIVID_HEVC_SLICE_MAX_MESSAGES];
  uint32_t width;
  uint32_t height;
  uint32_t tiles = 1u;
  uint32_t needed;
  uint32_t original_count;
  uint32_t original_padded;
  uint32_t inherited_message_count = 0u;
  size_t original_used;
  bool tile_mode;
  int ret;

  if (command == NULL || dpb == NULL || sps == NULL || pps == NULL ||
      packets == NULL || dpb_plan == NULL || plan == NULL)
    {
      return -EINVAL;
    }
  tile_mode = pps->tiles_enabled;
  if (tile_mode)
    {
      ret = rpivid_pred_tile_validate(sps, pps, packets, slice_count,
                                      slice_type, &width, &height, &tiles,
                                      states);
    }
  else
    {
      ret = rpivid_pred_wpp_validate(sps, pps, packets, slice_count,
                                     slice_type, &width, &height, states);
    }
  if (ret < 0)
    {
      return ret;
    }
  needed = bcm2711_rpivid_hevc_pred_picture_command_count(
    sps, pps, packets, slice_count, slice_type);
  if (needed == 0u)
    {
      return -EUCLEAN;
    }
  ret = rpivid_idr_command_check(command, needed);
  if (ret < 0)
    {
      return ret;
    }
  ret = rpivid_picture_bitstream_check(packets, slice_count, bounce);
  if (ret < 0)
    {
      return ret;
    }
  ret = rpivid_pred_picture_dpb_preflight(
    dpb, sps, pps, packets, slice_count, slice_type, &first_dpb);
  if (ret < 0)
    {
      return ret;
    }

  rpivid_pred_picture_frame_fill(sps, pps, packets[0].slice, width, height,
                                 &frame);
  original_count = command->count;
  original_padded = command->padded_bytes;
  original_used = bounce == NULL ? 0u : bounce->used;
  for (uint32_t index = 0; index < slice_count; index++)
    {
      uint32_t message_count;

      if (!states[index].dependent)
        {
          struct bcm2711_rpivid_hevc_dpb_plan_s current;
          uint32_t expected_messages;

          ret = index == 0u ?
            bcm2711_rpivid_hevc_dpb_prepare(
              dpb, sps, pps, packets[index].slice, &current) :
            bcm2711_rpivid_hevc_dpb_prepare_slice(
              dpb, sps, pps, packets[index].slice, &current);
          if (ret < 0)
            {
              goto rollback;
            }
          ret = rpivid_pred_slice_messages(
            pps, packets[index].slice, &current, messages, &message_count);
          if (ret < 0)
            {
              goto rollback;
            }
          ret = rpivid_pred_slice_message_count(
            sps, pps, packets[index].slice, slice_type, &expected_messages);
          if (ret < 0 || message_count != expected_messages)
            {
              ret = ret < 0 ? ret : -EUCLEAN;
              goto rollback;
            }
          inherited_message_count = message_count;
        }
      else
        {
          if (inherited_message_count == 0u)
            {
              ret = -EUCLEAN;
              goto rollback;
            }
          message_count = inherited_message_count;
        }
      if (index != 0u)
        {
          if (tile_mode)
            {
              if (states[index].dependent ||
                  states[index].start_tile ==
                    states[index - 1u].start_tile)
                {
                  uint32_t previous = states[index].start_address - 1u;
                  struct bcm2711_rpivid_command_entry_s entry =
                  {
                    BCM2711_RPIVID_CMD_REG_STATUS,
                    1u | ((previous % width) << 5) |
                    ((previous / width) << 18)
                  };

                  ret = bcm2711_rpivid_command_append_batch(command, &entry,
                                                            1u);
                }
              else
                {
                  ret = rpivid_picture_tile_finish_previous(
                    command, sps, &frame, pps, &states[index - 1u],
                    states[index].start_tile);
                }
            }
          else
            {
              ret = rpivid_picture_finish_previous(
                command, sps, &frame, &states[index - 1u],
                states[index].start_row);
            }
          if (ret < 0)
            {
              goto rollback;
            }
        }
      if (tile_mode)
        {
          ret = rpivid_pred_picture_tile_append_slice(
            command, bounce, sps, pps, &frame, &states[index],
            &packets[index], index, slice_type, message_count, messages);
        }
      else
        {
          ret = rpivid_pred_picture_wpp_append_slice(
            command, bounce, sps, pps, &frame, &states[index],
            &packets[index], index, slice_type, message_count, messages);
        }
      if (ret < 0)
        {
          goto rollback;
        }
    }
  if (tile_mode)
    {
      ret = rpivid_picture_tile_finish_last(
        command, sps, &frame, pps, &states[slice_count - 1u], tiles);
    }
  else
    {
      ret = rpivid_picture_finish_last(
        command, sps, &frame, &states[slice_count - 1u]);
    }
  if (ret < 0)
    {
      goto rollback;
    }
  *dpb_plan = first_dpb;
  plan->commands = needed;
  plan->slices = slice_count;
  plan->ctb_width = width;
  plan->ctb_height = height;
  plan->final_status = frame.final_status;
  return 0;

rollback:
  command->count = original_count;
  command->padded_bytes = original_padded;
  if (bounce != NULL)
    {
      bounce->used = original_used;
    }
  return ret;
}

static int rpivid_pred_job_append(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const uint8_t *nal, uint64_t dma_address,
  struct bcm2711_rpivid_hevc_dpb_plan_s *dpb_plan,
  struct bcm2711_rpivid_hevc_p_plan_s *plan, uint8_t slice_type)
{
  struct bcm2711_rpivid_hevc_dpb_plan_s dpb_local;
  struct bcm2711_rpivid_hevc_p_plan_s local;
  struct bcm2711_rpivid_hevc_idr_plan_s frame;
  struct bcm2711_rpivid_bitstream_request_s bitstream;
  struct bcm2711_rpivid_hevc_prob_request_s probability;
  struct bcm2711_rpivid_command_entry_s entries[
    BCM2711_RPIVID_HEVC_SLICE_MAX_MESSAGES + 16u];
  uint32_t ctb_size;
  uint32_t slice_qp;
  uint32_t needed;
  uint32_t slice_base;
  uint32_t width_value;
  uint32_t height_value;
  uint32_t tiles = 1u;
  uint32_t extra = 0u;
  uint32_t original_count;
  uint32_t original_padded;
  size_t original_used;
  size_t nal_size;
  unsigned int index = 0;
  int ret;

  if (command == NULL || dpb == NULL || sps == NULL || pps == NULL ||
      slice == NULL || nal == NULL || dpb_plan == NULL || plan == NULL ||
      pps->sps_id != sps->sps_id || slice->pps_id != pps->pps_id)
    {
      return -EINVAL;
    }
  if (      sps->separate_colour_plane || sps->chroma_format_idc != 1u ||
      sps->bit_depth_luma_minus8 != sps->bit_depth_chroma_minus8 ||
      (sps->bit_depth_luma_minus8 != 0u &&
       sps->bit_depth_luma_minus8 != 2u) || sps->log2_ctb_size < 3u ||
      sps->log2_ctb_size > 6u || sps->width == 0 || sps->height == 0)
    {
      return -ENOTSUP;
    }
  if (slice->bit_size == 0 || (slice->bit_size & 7u) != 0 ||
      slice->bit_size / 8u > SIZE_MAX ||
      slice->data_byte_offset >= slice->bit_size / 8u)
    {
      return -EINVAL;
    }
  needed = rpivid_pred_command_count(sps, pps, slice, slice_type);
  if (needed == 0)
    {
      return -ENOTSUP;
    }
  ret = rpivid_idr_command_check(command, needed);
  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2711_rpivid_hevc_dpb_prepare(dpb, sps, pps, slice, &dpb_local);
  if (ret < 0)
    {
      return ret;
    }
  memset(&local, 0, sizeof(local));
  ret = rpivid_pred_slice_messages(pps, slice, &dpb_local, local.messages,
                                   &local.message_count);
  if (ret < 0)
    {
      return ret;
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
  slice_base =
    ((5u - slice->five_minus_max_num_merge_cand) << 0) |
    (((uint32_t)slice->num_ref_idx_l0_active_minus1 + 1u) << 4) |
    (slice_type == 0u ?
      (((uint32_t)slice->num_ref_idx_l1_active_minus1 + 1u) << 8) |
      ((uint32_t)slice->mvd_l1_zero_flag << 16) : 0u) |
    (slice_type << 12) | ((uint32_t)slice->sao_luma << 14) |
    ((uint32_t)slice->sao_chroma << 15);
  width_value = (sps->width & (ctb_size - 1u)) == 0 ?
    ctb_size : (sps->width & (ctb_size - 1u));
  height_value = (sps->height & (ctb_size - 1u)) == 0 ?
    ctb_size : (sps->height & (ctb_size - 1u));
  local.slice_const = slice_base | (width_value << 17) |
                      (height_value << 24);
  local.final_status = UINT32_C(1) |
                       ((local.ctb_width - 1u) << 5) |
                       ((local.ctb_height - 1u) << 18);
  memset(&frame, 0, sizeof(frame));
  frame.ctb_width = local.ctb_width;
  frame.ctb_height = local.ctb_height;
  frame.sps0 =
    ((uint32_t)(sps->log2_min_luma_coding_block_size_minus3 + 3u) << 0) |
    ((uint32_t)sps->log2_ctb_size << 4) |
    ((uint32_t)(sps->log2_min_luma_transform_block_size_minus2 + 2u) << 8) |
    ((uint32_t)(sps->log2_min_luma_transform_block_size_minus2 + 2u +
                sps->log2_diff_max_min_luma_transform_block_size) << 12) |
    ((uint32_t)(sps->bit_depth_luma_minus8 + 8u) << 16) |
    ((uint32_t)(sps->bit_depth_chroma_minus8 + 8u) << 20) |
    (sps->max_transform_hierarchy_depth_intra << 24) |
    (sps->max_transform_hierarchy_depth_inter << 28);
  frame.sps1 = rpivid_sps1_value(sps);
  frame.pps =
    ((uint32_t)(sps->log2_ctb_size - pps->diff_cu_qp_delta_depth) << 0) |
    ((uint32_t)pps->cu_qp_delta_enabled << 4) |
    ((uint32_t)pps->transquant_bypass_enabled << 5) |
    ((uint32_t)pps->transform_skip_enabled << 6) |
    ((uint32_t)pps->sign_data_hiding_enabled << 7) |
    (((uint32_t)((pps->cb_qp_offset + slice->cb_qp_offset) & 255)) << 8) |
    (((uint32_t)((pps->cr_qp_offset + slice->cr_qp_offset) & 255)) << 16) |
    ((uint32_t)pps->constrained_intra_pred << 24);
  frame.qp_register = 6u * sps->bit_depth_luma_minus8 + slice_qp;
  frame.final_status = local.final_status;
  ret = rpivid_pred_geometry_frame(sps, pps, &frame, slice_base,
                                   width_value, height_value, &tiles);
  if (ret < 0)
    {
      return ret;
    }
  if (pps->tiles_enabled)
    {
      extra = 8u * (tiles - 1u);
    }
  else if (pps->entropy_coding_sync_enabled)
    {
      extra = (local.ctb_height - 1u) *
              (8u + (local.ctb_width > 2u ? 4u : 0u)) +
              (local.ctb_width > 2u ? 4u : 0u);
    }
  if (57u + local.message_count + extra +
        (sps->scaling_list_enabled ? RPIVID_SCALING_RECORDS : 0u) != needed)
    {
      return -EUCLEAN;
    }
  local.slice_const = frame.slice_const;

  memset(&bitstream, 0, sizeof(bitstream));
  nal_size = (size_t)(slice->bit_size / 8u);
  bitstream.data = nal;
  bitstream.data_size = nal_size;
  bitstream.byte_offset = slice->data_byte_offset;
  bitstream.bit_size = slice->bit_size;
  bitstream.dma_address = dma_address;
  bitstream.use_emulation_prevention = true;
  probability.slice_type = slice_type;
  probability.cabac_init_flag = slice->cabac_init_flag;
  probability.slice_qp = (uint8_t)slice_qp;
  original_count = command->count;
  original_padded = command->padded_bytes;
  original_used = bounce == NULL ? 0 : bounce->used;

  ret = bcm2711_rpivid_bitstream_append(command, bounce, &bitstream, NULL);
  if (ret == 0)
    {
      ret = bcm2711_rpivid_hevc_probability_append(command, &probability,
                                                   NULL);
    }
  if (ret < 0)
    {
      goto rollback;
    }

  if (pps->tiles_enabled)
    {
      ret = rpivid_pred_append_tiles(
        command, sps, pps, &frame, slice_base, tiles, local.message_count,
        local.messages, entries,
        (uint32_t)(sizeof(entries) / sizeof(entries[0])));
    }
  else if (pps->entropy_coding_sync_enabled)
    {
      ret = rpivid_pred_append_wpp(
        command, sps, pps, &frame, slice_base, width_value,
        local.message_count, local.messages, entries,
        (uint32_t)(sizeof(entries) / sizeof(entries[0])));
    }
  else
    {
      uint32_t split = 1u + local.message_count + 3u;

      index = 0;
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_SLICECMDS, local.message_count };
      for (uint32_t message = 0; message < local.message_count; message++)
        {
          entries[index++] = (struct bcm2711_rpivid_command_entry_s)
            { BCM2711_RPIVID_CMD_SLICE_MSG_FIRST + 4u * message,
              local.messages[message] };
        }
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_SPS0, frame.sps0 };
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_SPS1, frame.sps1 };
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_PPS, frame.pps };
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_SLICESTART, 0u };
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_TILESTART, 0u };
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_TILEEND, frame.tile_end };
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_BEGINTILEEND, frame.tile_end };
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_SLICE, frame.slice_const };
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_QP, frame.qp_register };
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_MODE, frame.mode };
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_CONTROL, 0u };
      entries[index++] = (struct bcm2711_rpivid_command_entry_s)
        { BCM2711_RPIVID_CMD_REG_STATUS, frame.final_status };
      ret = bcm2711_rpivid_command_append_batch(command, entries, split);
      if (ret == 0 && sps->scaling_list_enabled)
        {
          ret = rpivid_scaling_append(command, &pps->scaling_list);
        }
      if (ret == 0)
        {
          ret = bcm2711_rpivid_command_append_batch(command, entries + split,
                                                    index - split);
        }
    }
  if (ret < 0)
    {
      goto rollback;
    }
  local.commands = needed;
  *dpb_plan = dpb_local;
  *plan = local;
  return 0;

rollback:
  command->count = original_count;
  command->padded_bytes = original_padded;
  if (bounce != NULL)
    {
      bounce->used = original_used;
    }
  return ret;
}

int bcm2711_rpivid_hevc_p_job_append(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const uint8_t *nal, uint64_t dma_address,
  struct bcm2711_rpivid_hevc_dpb_plan_s *dpb_plan,
  struct bcm2711_rpivid_hevc_p_plan_s *plan)
{
  return rpivid_pred_job_append(command, bounce, dpb, sps, pps, slice,
                                nal, dma_address, dpb_plan, plan, 1u);
}

int bcm2711_rpivid_hevc_b_job_append(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_hevc_dpb_s *dpb,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  const struct bcm2711_rpivid_hevc_slice_s *slice,
  const uint8_t *nal, uint64_t dma_address,
  struct bcm2711_rpivid_hevc_dpb_plan_s *dpb_plan,
  struct bcm2711_rpivid_hevc_p_plan_s *plan)
{
  return rpivid_pred_job_append(command, bounce, dpb, sps, pps, slice,
                                nal, dma_address, dpb_plan, plan, 0u);
}
