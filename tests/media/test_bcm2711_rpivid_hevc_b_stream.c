/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_slice.h"

#define MAX_FILE 4096u
#define MAX_NALS 8u

struct nal_s
{
  uint8_t data[128];
  size_t size;
};

static size_t split_annexb(const uint8_t *file, size_t size,
                           struct nal_s *nals, size_t capacity)
{
  size_t starts[MAX_NALS];
  size_t prefix[MAX_NALS];
  size_t count = 0;
  size_t position = 0;

  while (position + 3u <= size)
    {
      if (file[position] == 0 && file[position + 1u] == 0 &&
          file[position + 2u] == 1)
        {
          assert(count < capacity);
          starts[count] = position + 3u;
          prefix[count++] = 3u;
          position += 3u;
        }
      else if (position + 4u <= size && file[position] == 0 &&
               file[position + 1u] == 0 && file[position + 2u] == 0 &&
               file[position + 3u] == 1)
        {
          assert(count < capacity);
          starts[count] = position + 4u;
          prefix[count++] = 4u;
          position += 4u;
        }
      else
        {
          position++;
        }
    }
  for (size_t index = 0; index < count; index++)
    {
      size_t end = index + 1u < count ?
                   starts[index + 1u] - prefix[index + 1u] : size;

      assert(end > starts[index] && end - starts[index] <=
             sizeof(nals[index].data));
      nals[index].size = end - starts[index];
      memcpy(nals[index].data, file + starts[index], nals[index].size);
    }
  return count;
}

int main(int argc, char **argv)
{
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s idr;
  struct bcm2711_rpivid_hevc_slice_s p;
  struct bcm2711_rpivid_hevc_slice_s b;
  struct nal_s nals[MAX_NALS];
  struct nal_s *sps_nal = NULL;
  struct nal_s *pps_nal = NULL;
  struct nal_s *idr_nal = NULL;
  struct nal_s *p_nal = NULL;
  struct nal_s *b_nal = NULL;
  uint8_t file[MAX_FILE];
  FILE *input;
  size_t size;
  size_t count;

  assert(argc == 2);
  input = fopen(argv[1], "rb");
  assert(input != NULL);
  size = fread(file, 1, sizeof(file), input);
  assert(ferror(input) == 0 && feof(input) && size < sizeof(file));
  fclose(input);
  count = split_annexb(file, size, nals, MAX_NALS);
  for (size_t index = 0; index < count; index++)
    {
      unsigned int type = (nals[index].data[0] >> 1) & 0x3fu;

      if (type == 33)
        sps_nal = &nals[index];
      else if (type == 34)
        pps_nal = &nals[index];
      else if (type == 20)
        idr_nal = &nals[index];
      else if (type == 1)
        p_nal = &nals[index];
      else if (type == 0)
        b_nal = &nals[index];
    }
  assert(sps_nal != NULL && pps_nal != NULL && idr_nal != NULL &&
         p_nal != NULL && b_nal != NULL && p_nal->size == 11 &&
         b_nal->size == 11);
  assert(bcm2711_rpivid_hevc_sps_parse(sps_nal->data, sps_nal->size,
                                       &sps) == 0);
  assert(bcm2711_rpivid_hevc_pps_parse(pps_nal->data, pps_nal->size, &sps,
                                       &pps) == 0);
  assert(sps.width == 64 && sps.height == 64 &&
         sps.log2_max_pic_order_cnt_lsb == 8 &&
         sps.num_short_term_ref_pic_sets == 0 && sps.temporal_mvp_enabled);
  assert(pps.pps_id == 0 && pps.weighted_pred && pps.weighted_bipred &&
         !pps.lists_modification_present &&
         pps.num_ref_idx_l0_default_active_minus1 == 0 &&
         pps.num_ref_idx_l1_default_active_minus1 == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(idr_nal->data, idr_nal->size,
                                         &sps, &pps, &idr) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(p_nal->data, p_nal->size, &sps,
                                         &pps, &p) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(b_nal->data, b_nal->size, &sps,
                                         &pps, &b) == 0);

  assert(idr.nal_unit_type == 20 && idr.slice_type == 2 &&
         idr.pic_order_cnt_lsb == 0);
  assert(p.nal_unit_type == 1 && p.slice_type == 1 &&
         p.pic_order_cnt_lsb == 2 &&
         p.short_term_ref_pic_set.num_negative_pics == 1 &&
         p.short_term_ref_pic_set.delta_poc_s0[0] == -2 &&
         p.short_term_ref_pic_set.used_by_curr_pic_s0[0] &&
         p.num_ref_idx_l0_active_minus1 == 0 &&
         p.num_ref_idx_l1_active_minus1 == 0 &&
         !p.mvd_l1_zero_flag && p.collocated_from_l0_flag &&
         p.pred_weight_l0.luma_log2_weight_denom == 7 &&
         p.pred_weight_l0.delta_chroma_log2_weight_denom == -1 &&
         !p.pred_weight_l0.luma_weight_l0_flag[0] &&
         !p.pred_weight_l0.chroma_weight_l0_flag[0] &&
         p.five_minus_max_num_merge_cand == 2 && p.slice_qp_delta == -4);
  assert(b.nal_unit_type == 0 && b.slice_type == 0 &&
         b.pic_order_cnt_lsb == 1 &&
         b.short_term_ref_pic_set.num_negative_pics == 1 &&
         b.short_term_ref_pic_set.num_positive_pics == 1 &&
         b.short_term_ref_pic_set.delta_poc_s0[0] == -1 &&
         b.short_term_ref_pic_set.delta_poc_s1[0] == 1 &&
         b.short_term_ref_pic_set.used_by_curr_pic_s0[0] &&
         b.short_term_ref_pic_set.used_by_curr_pic_s1[0] &&
         b.num_ref_idx_l0_active_minus1 == 0 &&
         b.num_ref_idx_l1_active_minus1 == 0 &&
         !b.mvd_l1_zero_flag && !b.collocated_from_l0_flag &&
         b.collocated_ref_idx == 0 &&
         b.pred_weight_l0.luma_log2_weight_denom == 7 &&
         b.pred_weight_l0.delta_chroma_log2_weight_denom == -1 &&
         b.pred_weight_l1.luma_log2_weight_denom == 7 &&
         b.pred_weight_l1.delta_chroma_log2_weight_denom == -1 &&
         !b.pred_weight_l0.luma_weight_l0_flag[0] &&
         !b.pred_weight_l0.chroma_weight_l0_flag[0] &&
         !b.pred_weight_l1.luma_weight_l1_flag[0] &&
         !b.pred_weight_l1.chroma_weight_l1_flag[0] &&
         b.five_minus_max_num_merge_cand == 2 && b.slice_qp_delta == -1 &&
         b.sao_luma && b.sao_chroma && b.data_byte_offset == 9 &&
         b.bit_size == 88);
  return 0;
}
