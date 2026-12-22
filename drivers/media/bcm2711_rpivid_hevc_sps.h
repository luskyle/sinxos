/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_sps.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_RPIVID_HEVC_SPS_MAX_INPUT   65536u
#define BCM2711_RPIVID_HEVC_NAL_SPS         33u
#define BCM2711_RPIVID_HEVC_MAX_SUB_LAYERS  7u
#define BCM2711_RPIVID_HEVC_MAX_DIMENSION   16384u

struct bcm2711_rpivid_hevc_sps_s
{
  uint8_t nal_unit_type;
  uint8_t layer_id;
  uint8_t temporal_id_plus1;
  uint8_t vps_id;
  uint8_t max_sub_layers_minus1;
  bool temporal_id_nesting;

  uint8_t profile_space;
  bool tier_flag;
  uint8_t profile_idc;
  uint32_t compatibility_flags;
  uint8_t level_idc;
  bool progressive_source;
  bool interlaced_source;
  bool non_packed_constraint;
  bool frame_only_constraint;

  uint8_t sps_id;
  uint8_t chroma_format_idc;
  bool separate_colour_plane;
  uint32_t width;
  uint32_t height;
  bool conformance_window;
  uint32_t conf_win_left;
  uint32_t conf_win_right;
  uint32_t conf_win_top;
  uint32_t conf_win_bottom;
  uint8_t bit_depth_luma_minus8;
  uint8_t bit_depth_chroma_minus8;
  uint8_t log2_max_pic_order_cnt_lsb;

  bool sub_layer_ordering_info_present;
  uint8_t max_dec_pic_buffering_minus1[BCM2711_RPIVID_HEVC_MAX_SUB_LAYERS];
  uint8_t max_num_reorder_pics[BCM2711_RPIVID_HEVC_MAX_SUB_LAYERS];
  uint32_t max_latency_increase_plus1[BCM2711_RPIVID_HEVC_MAX_SUB_LAYERS];

  uint8_t log2_min_luma_coding_block_size_minus3;
  uint8_t log2_diff_max_min_luma_coding_block_size;
  uint8_t log2_ctb_size;
  uint8_t log2_min_luma_transform_block_size_minus2;
  uint8_t log2_diff_max_min_luma_transform_block_size;
  uint8_t log2_max_luma_transform_block_size;
  uint32_t max_transform_hierarchy_depth_inter;
  uint32_t max_transform_hierarchy_depth_intra;

  bool scaling_list_enabled;
  bool amp_enabled;
  bool sample_adaptive_offset_enabled;
  bool pcm_enabled;
  uint8_t num_short_term_ref_pic_sets;
  bool long_term_ref_pics_present;
  bool temporal_mvp_enabled;
  bool strong_intra_smoothing_enabled;
  bool vui_parameters_present;
  bool extension_present;
};

/* Parse one complete Annex-B-free SPS NAL unit. emulation-prevention bytes are
 * removed while reading; the strict baseline accepts scaling_list_data absent,
 * PCM disabled, zero short-term RPS, no long-term refs, VUI and extensions
 * absent. A valid but unsupported optional structure returns -ENOTSUP and
 * leaves output untouched. Truncation, reserved/nonzero trailing bits and
 * out-of-range core fields return -EINVAL/-EOVERFLOW. */
int bcm2711_rpivid_hevc_sps_parse(
  const uint8_t *nal, size_t nal_size,
  struct bcm2711_rpivid_hevc_sps_s *sps);
