/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_job.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Phase-1 command ordering follows Linux rpi-6.6.y rpivid_h265.c. The subset
 * is deliberately limited to one IDR I-slice/tile, 8/10-bit 4:2:0, with WPP
 * and scaling-list data absent; unsupported combinations never touch command
 * memory or hardware.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_hevc_bitstream.h"
#include "bcm2711_rpivid_hevc_job.h"
#include "bcm2711_rpivid_hevc_prob.h"

static int rpivid_idr_command_check(
  const struct bcm2711_rpivid_command_s *command)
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
  if (command->count > maximum ||
      BCM2711_RPIVID_HEVC_IDR_COMMANDS > maximum - command->count)
    {
      return -ENOSPC;
    }
  return 0;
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
  uint32_t width_value;
  uint32_t height_value;
  uint32_t slice_const;
  unsigned int index;
  size_t nal_size;
  int ret;

  ret = rpivid_idr_command_check(command);
  if (ret < 0)
    {
      return ret;
    }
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
      slice->num_entry_point_offsets != 0 || sps->scaling_list_enabled ||
      sps->pcm_enabled || sps->separate_colour_plane ||
      sps->chroma_format_idc != 1u || sps->bit_depth_luma_minus8 !=
        sps->bit_depth_chroma_minus8 ||
      (sps->bit_depth_luma_minus8 != 0u &&
       sps->bit_depth_luma_minus8 != 2u) || pps->tiles_enabled ||
      pps->entropy_coding_sync_enabled)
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
  local.tile_end = end_x | (end_y << 16);
  local.slice_qp_y = slice_qp;
  local.qp_register = 6u * sps->bit_depth_luma_minus8 + slice_qp;
  local.mode = UINT32_C(0x0000ffff) | (UINT32_C(1) << 17) |
               (UINT32_C(1) << 18);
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
  local.final_status = UINT32_C(1) | (end_x << 5) | (end_y << 18);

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
  local.commands = BCM2711_RPIVID_HEVC_IDR_COMMANDS;
  if (plan != NULL)
    {
      *plan = local;
    }
  return 0;
}
