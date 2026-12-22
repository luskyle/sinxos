/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_slice.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_rpivid_hevc_pps.h"

#define BCM2711_RPIVID_HEVC_NAL_IDR_W_RADL 19u
#define BCM2711_RPIVID_HEVC_NAL_IDR_N_LP   20u
#define BCM2711_RPIVID_HEVC_MAX_ENTRY_POINTS 16u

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
  bool sao_luma;
  bool sao_chroma;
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

/* Parse an IDR_W_RADL/IDR_N_LP I-slice header, including the fixed-width
 * slice_segment_address and dependent-slice flag for subsequent segments. A
 * dependent segment publishes only its address, entry points and data range;
 * slice semantics are inherited by the picture planner. The parsed PPS/SPS
 * controls header syntax, byte alignment is exact, at least one slice-data
 * byte must follow, and failures publish nothing. */
int bcm2711_rpivid_hevc_slice_parse(
  const uint8_t *nal, size_t nal_size,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  struct bcm2711_rpivid_hevc_slice_s *slice);
