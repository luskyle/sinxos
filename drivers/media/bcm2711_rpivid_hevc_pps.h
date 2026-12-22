/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_pps.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_rpivid_hevc_sps.h"

#define BCM2711_RPIVID_HEVC_NAL_PPS       34u
#define BCM2711_RPIVID_HEVC_PPS_MAX_TILES 16u

struct bcm2711_rpivid_hevc_pps_s
{
  uint8_t pps_id;
  uint8_t sps_id;
  bool dependent_slice_segments_enabled;
  bool output_flag_present;
  uint8_t num_extra_slice_header_bits;
  bool sign_data_hiding_enabled;
  bool cabac_init_present;
  uint8_t num_ref_idx_l0_default_active_minus1;
  uint8_t num_ref_idx_l1_default_active_minus1;
  int8_t init_qp_minus26;
  bool constrained_intra_pred;
  bool transform_skip_enabled;
  bool cu_qp_delta_enabled;
  uint8_t diff_cu_qp_delta_depth;
  int8_t cb_qp_offset;
  int8_t cr_qp_offset;
  bool slice_chroma_qp_offsets_present;
  bool weighted_pred;
  bool weighted_bipred;
  bool transquant_bypass_enabled;
  bool tiles_enabled;
  bool entropy_coding_sync_enabled;
  uint8_t num_tile_columns_minus1;
  uint8_t num_tile_rows_minus1;
  bool uniform_spacing;
  uint16_t tile_column_width[BCM2711_RPIVID_HEVC_PPS_MAX_TILES];
  uint16_t tile_row_height[BCM2711_RPIVID_HEVC_PPS_MAX_TILES];
  bool loop_filter_across_tiles_enabled;
  bool loop_filter_across_slices_enabled;
  bool deblocking_filter_control_present;
  bool deblocking_filter_override_enabled;
  bool deblocking_filter_disabled;
  int8_t beta_offset_div2;
  int8_t tc_offset_div2;
  bool scaling_list_data_present;
  struct bcm2711_rpivid_hevc_scaling_list_s scaling_list;
  bool lists_modification_present;
  uint8_t log2_parallel_merge_level_minus2;
  bool slice_segment_header_extension_present;
  bool extension_present;
};

/* Parse one Annex-B-free PPS NAL against its already parsed SPS. Tile grids
 * are expanded to CTB widths/heights (uniform or explicit). A mismatched SPS,
 * truncation, invalid signed range, oversized tile grid, residual trailing
 * bytes, scaling-list data or PPS extensions fail without publishing. */
int bcm2711_rpivid_hevc_pps_parse(
  const uint8_t *nal, size_t nal_size,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  struct bcm2711_rpivid_hevc_pps_s *pps);
