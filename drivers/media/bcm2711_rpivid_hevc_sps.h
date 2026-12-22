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
#define BCM2711_RPIVID_HEVC_MAX_RPS         16u
#define BCM2711_RPIVID_HEVC_MAX_RPS_PICS    16u
#define BCM2711_RPIVID_HEVC_MAX_LT_REFS     32u

struct bcm2711_rpivid_hevc_scaling_list_s
{
  uint8_t list4x4[6][16];
  uint8_t list8x8[6][64];
  uint8_t list16x16[6][64];
  uint8_t list32x32[2][64];
  uint8_t dc16[6];
  uint8_t dc32[2];
};

struct bcm2711_rpivid_hevc_st_rps_s
{
  uint8_t num_negative_pics;
  uint8_t num_positive_pics;
  bool used_by_curr_pic_s0[BCM2711_RPIVID_HEVC_MAX_RPS_PICS];
  bool used_by_curr_pic_s1[BCM2711_RPIVID_HEVC_MAX_RPS_PICS];
  int16_t delta_poc_s0[BCM2711_RPIVID_HEVC_MAX_RPS_PICS];
  int16_t delta_poc_s1[BCM2711_RPIVID_HEVC_MAX_RPS_PICS];
};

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
  bool scaling_list_data_present;
  struct bcm2711_rpivid_hevc_scaling_list_s scaling_list;
  bool amp_enabled;
  bool sample_adaptive_offset_enabled;
  bool pcm_enabled;
  uint8_t pcm_sample_bit_depth_luma_minus1;
  uint8_t pcm_sample_bit_depth_chroma_minus1;
  uint8_t log2_min_pcm_luma_coding_block_size_minus3;
  uint8_t log2_diff_max_min_pcm_luma_coding_block_size;
  bool pcm_loop_filter_disabled;
  uint8_t num_short_term_ref_pic_sets;
  struct bcm2711_rpivid_hevc_st_rps_s
    short_term_ref_pic_set[BCM2711_RPIVID_HEVC_MAX_RPS];
  bool long_term_ref_pics_present;
  uint8_t num_long_term_ref_pics_sps;
  uint16_t lt_ref_pic_poc_lsb_sps[BCM2711_RPIVID_HEVC_MAX_LT_REFS];
  bool used_by_curr_pic_lt_sps_flag[BCM2711_RPIVID_HEVC_MAX_LT_REFS];
  bool temporal_mvp_enabled;
  bool strong_intra_smoothing_enabled;
  bool vui_parameters_present;
  bool extension_present;

  bool aspect_ratio_info_present;
  uint8_t aspect_ratio_idc;
  uint16_t sar_width;
  uint16_t sar_height;
  bool overscan_info_present;
  bool overscan_appropriate;
  bool video_signal_type_present;
  uint8_t video_format;
  bool video_full_range;
  bool colour_description_present;
  uint8_t colour_primaries;
  uint8_t transfer_characteristics;
  uint8_t matrix_coeffs;
  bool chroma_loc_info_present;
  uint32_t chroma_loc_top_field;
  uint32_t chroma_loc_bottom_field;
  bool neutral_chroma_indication;
  bool field_seq_flag;
  bool frame_field_info_present;
  bool default_display_window;
  uint32_t display_left;
  uint32_t display_right;
  uint32_t display_top;
  uint32_t display_bottom;
  bool timing_info_present;
  uint32_t num_units_in_tick;
  uint32_t time_scale;
  bool poc_proportional_to_timing;
  uint32_t num_ticks_poc_diff_one_minus1;
  bool hrd_parameters_present;
  bool bitstream_restriction;
  bool tiles_fixed_structure;
  bool motion_vectors_over_pic_boundaries;
  bool restricted_ref_pic_lists;
  uint32_t min_spatial_segmentation_idc;
  uint32_t max_bytes_per_pic_denom;
  uint32_t max_bits_per_min_cu_denom;
  uint32_t log2_max_mv_length_horizontal;
  uint32_t log2_max_mv_length_vertical;
};

/* Parse one complete Annex-B-free SPS NAL unit. emulation-prevention bytes are
 * removed while reading; the strict subset accepts scaling_list_data absent,
 * PCM disabled, scaling lists with defaults or explicit data, up to 16
 * explicit/predicted short-term RPS, up to 32 declared long-term SPS
 * candidates, VUI and extensions absent. Other
 * optional structures
 * return -ENOTSUP and
 * leaves output untouched. Truncation, reserved/nonzero trailing bits and
 * out-of-range core fields return -EINVAL/-EOVERFLOW. */
int bcm2711_rpivid_hevc_sps_parse(
  const uint8_t *nal, size_t nal_size,
  struct bcm2711_rpivid_hevc_sps_s *sps);
