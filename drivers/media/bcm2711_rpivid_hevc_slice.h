/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_slice.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_rpivid_hevc_pps.h"

#define BCM2711_RPIVID_HEVC_NAL_TRAIL_N   0u
#define BCM2711_RPIVID_HEVC_NAL_TRAIL_R   1u
#define BCM2711_RPIVID_HEVC_NAL_RASL_N    8u
#define BCM2711_RPIVID_HEVC_NAL_RASL_R    9u
#define BCM2711_RPIVID_HEVC_NAL_BLA_W_LP  16u
#define BCM2711_RPIVID_HEVC_NAL_BLA_W_RADL 17u
#define BCM2711_RPIVID_HEVC_NAL_BLA_N_LP   18u
#define BCM2711_RPIVID_HEVC_NAL_IDR_W_RADL 19u
#define BCM2711_RPIVID_HEVC_NAL_IDR_N_LP   20u
#define BCM2711_RPIVID_HEVC_NAL_CRA         21u
#define BCM2711_RPIVID_HEVC_MAX_ENTRY_POINTS 16u
#define BCM2711_RPIVID_HEVC_MAX_REFS          16u
#define BCM2711_RPIVID_HEVC_MAX_LT_CURRENT    16u

struct bcm2711_rpivid_hevc_lt_ref_s
{
  uint16_t poc_lsb;
  uint32_t delta_poc_msb_cycle;
  bool used_by_current;
  bool delta_poc_msb_present;
};

struct bcm2711_rpivid_hevc_pred_weight_l0_s
{
  uint8_t luma_log2_weight_denom;
  int8_t delta_chroma_log2_weight_denom;
  bool luma_weight_l0_flag[BCM2711_RPIVID_HEVC_MAX_REFS];
  bool chroma_weight_l0_flag[BCM2711_RPIVID_HEVC_MAX_REFS];
  int8_t delta_luma_weight_l0[BCM2711_RPIVID_HEVC_MAX_REFS];
  int8_t luma_offset_l0[BCM2711_RPIVID_HEVC_MAX_REFS];
  int8_t delta_chroma_weight_l0[BCM2711_RPIVID_HEVC_MAX_REFS][2];
  int32_t delta_chroma_offset_l0[BCM2711_RPIVID_HEVC_MAX_REFS][2];
};

struct bcm2711_rpivid_hevc_pred_weight_l1_s
{
  uint8_t luma_log2_weight_denom;
  int8_t delta_chroma_log2_weight_denom;
  bool luma_weight_l1_flag[BCM2711_RPIVID_HEVC_MAX_REFS];
  bool chroma_weight_l1_flag[BCM2711_RPIVID_HEVC_MAX_REFS];
  int8_t delta_luma_weight_l1[BCM2711_RPIVID_HEVC_MAX_REFS];
  int8_t luma_offset_l1[BCM2711_RPIVID_HEVC_MAX_REFS];
  int8_t delta_chroma_weight_l1[BCM2711_RPIVID_HEVC_MAX_REFS][2];
  int32_t delta_chroma_offset_l1[BCM2711_RPIVID_HEVC_MAX_REFS][2];
};

struct bcm2711_rpivid_hevc_slice_s
{
  uint8_t nal_unit_type;
  uint8_t layer_id;
  uint8_t temporal_id_plus1;
  bool first_slice_segment_in_pic;
  bool no_output_of_prior_pics;
  bool dependent_slice_segment;
  uint8_t pps_id;
  uint32_t slice_segment_address;
  uint16_t reserved_header_bits;
  uint8_t slice_type;
  bool output_flag;
  uint8_t colour_plane_id;
  uint16_t pic_order_cnt_lsb;
  bool short_term_ref_pic_set_sps_flag;
  uint8_t short_term_ref_pic_set_idx;
  struct bcm2711_rpivid_hevc_st_rps_s short_term_ref_pic_set;
  uint8_t num_long_term_sps;
  uint8_t num_long_term_pics;
  uint8_t num_long_term_total;
  struct bcm2711_rpivid_hevc_lt_ref_s
    long_term_ref[BCM2711_RPIVID_HEVC_MAX_LT_CURRENT];
  bool slice_temporal_mvp_enabled;
  bool sao_luma;
  bool sao_chroma;
  bool num_ref_idx_active_override;
  uint8_t num_ref_idx_l0_active_minus1;
  uint8_t num_ref_idx_l1_active_minus1;
  bool ref_pic_list_modification_l0_flag;
  bool ref_pic_list_modification_l1_flag;
  uint8_t list_entry_l0[BCM2711_RPIVID_HEVC_MAX_REFS];
  uint8_t list_entry_l1[BCM2711_RPIVID_HEVC_MAX_REFS];
  bool mvd_l1_zero_flag;
  bool cabac_init_flag;
  bool collocated_from_l0_flag;
  uint8_t collocated_ref_idx;
  struct bcm2711_rpivid_hevc_pred_weight_l0_s pred_weight_l0;
  struct bcm2711_rpivid_hevc_pred_weight_l1_s pred_weight_l1;
  uint8_t five_minus_max_num_merge_cand;
  int8_t slice_qp_delta;
  int8_t cb_qp_offset;
  int8_t cr_qp_offset;
  bool deblocking_filter_disabled;
  int8_t beta_offset_div2;
  int8_t tc_offset_div2;
  bool loop_filter_across_slices;
  uint16_t num_entry_point_offsets;
  uint8_t entry_point_offset_len_minus1;
  uint32_t entry_point_offset_minus1[BCM2711_RPIVID_HEVC_MAX_ENTRY_POINTS];
  uint32_t data_byte_offset;
  uint64_t bit_size;
};

/* Parse a defined VCL NAL I-, P- or B-slice header. IDR I-slices have no POC/RPS;
 * other supported slices carry a POC, an SPS-selected or slice-local explicit
 * or predicted short-term RPS, bounded SPS/explicit long-term references with
 * MSB-cycle state, and temporal-MVP state. P-slices also parse active L0 refs,
 * fixed-width L0 reference-list modification, collocated-reference state,
 * weighted-prediction syntax and merge candidates; B-slices add L1 refs and
 * modification, MVD L1 zero, either collocated list and both weight lists.
 * Reserved NAL types and other syntax outside this subset
 * return -ENOTSUP. A dependent segment
 * publishes only its address, entry points and data range; slice semantics
 * are inherited by the picture planner. The parsed PPS/SPS controls header
 * syntax, byte alignment is exact, at least one slice-data byte must follow,
 * and failures publish nothing. The DPB resolves the selected temporary
 * reference list into final picture slots before hardware job encoding. */
int bcm2711_rpivid_hevc_slice_parse(
  const uint8_t *nal, size_t nal_size,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  struct bcm2711_rpivid_hevc_slice_s *slice);
