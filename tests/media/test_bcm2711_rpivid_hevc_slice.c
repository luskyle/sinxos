/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_slice.h"

static const uint8_t g_sps[27] =
{
  0x42, 0x01, 0x01, 0x01, 0x60, 0x00, 0x00, 0x03, 0x00, 0xb0,
  0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00, 0x5d, 0xa0, 0x20,
  0x81, 0x05, 0xe4, 0xe4, 0xb4, 0x9a, 0xc8
};
static const uint8_t g_pps[10] =
{
  0x44, 0x01, 0xc5, 0x92, 0x72, 0x8a, 0x6d, 0x78, 0xa6, 0x51
};

struct writer_s
{
  uint8_t bytes[64];
  size_t bits;
};

struct slice_config_s
{
  uint8_t nal_type;
  bool first_slice;
  bool no_output_prior;
  uint32_t pps_id;
  bool dependent;
  uint32_t slice_address;
  uint32_t reserved_bits;
  uint32_t slice_type;
  bool output_flag;
  uint32_t colour_plane_id;
  uint32_t poc_lsb;
  bool short_term_ref_pic_set_sps_flag;
  uint32_t short_term_ref_pic_set_idx;
  bool rps_predicted;
  uint32_t rps_reference_idx;
  bool rps_delta_sign;
  uint32_t rps_abs_delta_minus1;
  uint32_t rps_used_mask;
  uint32_t rps_use_mask;
  uint32_t num_long_term_sps;
  uint32_t num_long_term_pics;
  uint32_t lt_idx_sps[16];
  uint32_t lt_poc_lsb[16];
  bool lt_used[16];
  bool lt_delta_present[16];
  uint32_t lt_delta_cycle[16];
  uint32_t negative_pics;
  uint32_t positive_pics;
  uint32_t negative_delta_minus1[16];
  uint32_t positive_delta_minus1[16];
  bool negative_used[16];
  bool positive_used[16];
  uint32_t used_refs;
  bool slice_temporal_mvp;
  bool sao_luma;
  bool sao_chroma;
  bool override_active;
  uint32_t l0_active_minus1;
  uint32_t l1_active_minus1;
  bool list_modification;
  bool list_modification_l1;
  uint32_t list_entry_l0[16];
  uint32_t list_entry_l1[16];
  bool mvd_l1_zero;
  bool cabac_init;
  bool collocated_from_l0;
  uint32_t collocated_ref_idx;
  uint32_t luma_log2_weight_denom;
  int32_t delta_chroma_log2_weight_denom;
  uint32_t luma_weight_flags;
  uint32_t chroma_weight_flags;
  int32_t delta_luma_weight[16];
  int32_t luma_offset[16];
  int32_t delta_chroma_weight[16][2];
  int32_t delta_chroma_offset[16][2];
  uint32_t l1_luma_weight_flags;
  uint32_t l1_chroma_weight_flags;
  int32_t l1_delta_luma_weight[16];
  int32_t l1_luma_offset[16];
  int32_t l1_delta_chroma_weight[16][2];
  int32_t l1_delta_chroma_offset[16][2];
  uint32_t five_minus_max_num_merge_cand;
  int32_t qp_delta;
  int32_t cb_qp;
  int32_t cr_qp;
  bool deblock_disabled;
  int32_t beta;
  int32_t tc;
  bool loop_filter;
  uint32_t entry_points;
  uint32_t entry_len_minus1;
  uint32_t entry0;
  uint32_t entry1;
  bool alignment_stop;
  bool include_data;
};

static void bits(struct writer_s *w, unsigned int count, uint64_t value)
{
  for (unsigned int i = 0; i < count; i++)
    {
      size_t pos = w->bits++;
      if (((value >> (count - 1u - i)) & 1u) != 0)
        {
          w->bytes[pos / 8u] |= (uint8_t)(1u << (7u - pos % 8u));
        }
    }
}

static void bit(struct writer_s *w, bool value)
{
  bits(w, 1, value);
}

static void ue(struct writer_s *w, uint32_t value)
{
  uint32_t code = value + 1u;
  unsigned int width = 0;
  for (uint32_t probe = code; probe != 0; probe >>= 1)
    {
      width++;
    }
  if (width > 1)
    {
      bits(w, width - 1u, 0);
    }
  bits(w, width, code);
}

static void se(struct writer_s *w, int32_t value)
{
  ue(w, value > 0 ? (uint32_t)(value * 2 - 1) :
             (uint32_t)(-value * 2));
}

static void default_slice(struct slice_config_s *c)
{
  memset(c, 0, sizeof(*c));
  c->nal_type = 19;
  c->first_slice = true;
  c->reserved_bits = 2;
  c->slice_type = 2;
  c->sao_luma = true;
  c->sao_chroma = true;
  c->qp_delta = 4;
  c->cb_qp = -1;
  c->cr_qp = 2;
  c->beta = -1;
  c->tc = 2;
  c->loop_filter = true;
  c->alignment_stop = true;
  c->include_data = true;
}

static void default_p_slice(struct slice_config_s *c)
{
  default_slice(c);
  c->nal_type = 1;
  c->slice_type = 1;
  c->poc_lsb = 1;
  c->negative_pics = 1;
  c->negative_delta_minus1[0] = 0;
  c->negative_used[0] = true;
  c->used_refs = 1;
  c->slice_temporal_mvp = true;
  c->override_active = true;
  c->l0_active_minus1 = 0;
  c->l1_active_minus1 = 0;
  c->collocated_from_l0 = true;
  c->luma_log2_weight_denom = 7;
  c->delta_chroma_log2_weight_denom = -1;
  c->five_minus_max_num_merge_cand = 2;
  c->qp_delta = -4;
  c->cb_qp = 0;
  c->cr_qp = 0;
  c->beta = 0;
  c->tc = 0;
}

static void default_b_slice(struct slice_config_s *c)
{
  default_p_slice(c);
  c->nal_type = BCM2711_RPIVID_HEVC_NAL_TRAIL_N;
  c->slice_type = 0u;
  c->positive_pics = 1;
  c->positive_delta_minus1[0] = 0;
  c->positive_used[0] = true;
  c->used_refs = 2;
  c->collocated_from_l0 = false;
  c->qp_delta = -1;
}

static uint32_t slice_address_bits(
  const struct bcm2711_rpivid_hevc_sps_s *sps)
{
  uint32_t ctb_size = 1u << sps->log2_ctb_size;
  uint32_t columns = (sps->width + ctb_size - 1u) >> sps->log2_ctb_size;
  uint32_t rows = (sps->height + ctb_size - 1u) >> sps->log2_ctb_size;
  uint32_t ctbs = columns * rows;
  uint32_t bits = 0;

  for (uint32_t probe = ctbs - 1u; probe != 0; probe >>= 1)
    {
      bits++;
    }
  return bits;
}

static size_t build_slice(uint8_t *nal, const struct slice_config_s *c,
                          const struct bcm2711_rpivid_hevc_sps_s *sps,
                          const struct bcm2711_rpivid_hevc_pps_s *pps)
{
  static const uint8_t payload[4] = { 0xde, 0xad, 0xbe, 0xef };
  struct writer_s w;
  uint8_t zeros = 0;
  size_t out = 2;
  size_t header_bytes;
  uint32_t header_bits;

  memset(&w, 0, sizeof(w));
  bit(&w, c->first_slice);
  if (c->nal_type >= 16u && c->nal_type <= 23u)
    {
      bit(&w, c->no_output_prior);
    }
  ue(&w, c->pps_id);
  if (!c->first_slice)
    {
      if (pps->dependent_slice_segments_enabled)
        {
          bit(&w, c->dependent);
        }
      if (!c->dependent || c->slice_address != 0)
        {
          bits(&w, slice_address_bits(sps), c->slice_address);
        }
    }
  if (!c->dependent)
    {
      bits(&w, pps->num_extra_slice_header_bits, c->reserved_bits);
      ue(&w, c->slice_type);
      if (pps->output_flag_present)
        {
          bit(&w, c->output_flag);
        }
      if (sps->separate_colour_plane)
        {
          bits(&w, 2, c->colour_plane_id);
        }
      if (c->nal_type != 19 && c->nal_type != 20)
        {
          bits(&w, sps->log2_max_pic_order_cnt_lsb, c->poc_lsb);
          bit(&w, c->short_term_ref_pic_set_sps_flag);
          if (c->short_term_ref_pic_set_sps_flag)
            {
              uint32_t index_bits = 0;

              if (sps->num_short_term_ref_pic_sets > 1u)
                {
                  for (uint32_t probe =
                         sps->num_short_term_ref_pic_sets - 1u;
                       probe != 0; probe >>= 1)
                    {
                      index_bits++;
                    }
                }
              if (index_bits != 0)
                {
                  bits(&w, index_bits, c->short_term_ref_pic_set_idx);
                }
            }
          else
            {
              bool predicted = false;

              if (sps->num_short_term_ref_pic_sets != 0u)
                {
                  predicted = c->rps_predicted;
                  bit(&w, predicted);
                }
              if (predicted)
                {
                  uint32_t source_count = 2u;

                  if (c->rps_reference_idx <
                      sps->num_short_term_ref_pic_sets)
                    {
                      uint32_t reference =
                        sps->num_short_term_ref_pic_sets - 1u -
                        c->rps_reference_idx;
                      const struct bcm2711_rpivid_hevc_st_rps_s *source =
                        &sps->short_term_ref_pic_set[reference];

                      source_count = source->num_negative_pics +
                                     source->num_positive_pics;
                    }

                  ue(&w, c->rps_reference_idx);
                  bit(&w, c->rps_delta_sign);
                  ue(&w, c->rps_abs_delta_minus1);
                  for (uint32_t flag = 0; flag <= source_count; flag++)
                    {
                      bool used = ((c->rps_used_mask >> flag) & 1u) != 0;

                      bit(&w, used);
                      if (!used)
                        {
                          bit(&w,
                              ((c->rps_use_mask >> flag) & 1u) != 0);
                        }
                    }
                }
              else
                {
                  ue(&w, c->negative_pics);
                  ue(&w, c->positive_pics);
                  for (uint32_t i = 0; i < c->negative_pics; i++)
                    {
                      ue(&w, c->negative_delta_minus1[i]);
                      bit(&w, c->negative_used[i]);
                    }
                  for (uint32_t i = 0; i < c->positive_pics; i++)
                    {
                      ue(&w, c->positive_delta_minus1[i]);
                      bit(&w, c->positive_used[i]);
                    }
                }
            }
          if (sps->long_term_ref_pics_present)
            {
              uint32_t total = c->num_long_term_sps +
                               c->num_long_term_pics;

              if (sps->num_long_term_ref_pics_sps != 0u)
                {
                  ue(&w, c->num_long_term_sps);
                }
              ue(&w, c->num_long_term_pics);
              for (uint32_t i = 0; i < total; i++)
                {
                  if (i < c->num_long_term_sps)
                    {
                      uint32_t index_bits = 0;

                      if (sps->num_long_term_ref_pics_sps > 1u)
                        {
                          for (uint32_t probe =
                                 sps->num_long_term_ref_pics_sps - 1u;
                               probe != 0; probe >>= 1)
                            {
                              index_bits++;
                            }
                        }
                      if (index_bits != 0u)
                        {
                          bits(&w, index_bits, c->lt_idx_sps[i]);
                        }
                    }
                  else
                    {
                      bits(&w, sps->log2_max_pic_order_cnt_lsb,
                           c->lt_poc_lsb[i]);
                      bit(&w, c->lt_used[i]);
                    }
                  bit(&w, c->lt_delta_present[i]);
                  if (c->lt_delta_present[i])
                    {
                      ue(&w, c->lt_delta_cycle[i]);
                    }
                }
            }
          if (sps->temporal_mvp_enabled)
            {
              bit(&w, c->slice_temporal_mvp);
            }
        }
      if (sps->sample_adaptive_offset_enabled)
        {
          bit(&w, c->sao_luma);
          if (sps->chroma_format_idc != 0)
            {
              bit(&w, c->sao_chroma);
            }
        }
      if (c->slice_type == 1 || c->slice_type == 0)
        {
          uint32_t l0_minus1 = c->override_active ?
            c->l0_active_minus1 :
            pps->num_ref_idx_l0_default_active_minus1;
          uint32_t l1_minus1 = c->override_active ?
            c->l1_active_minus1 :
            pps->num_ref_idx_l1_default_active_minus1;
          uint32_t l0_refs = l0_minus1 + 1u;
          uint32_t l1_refs = c->slice_type == 0 ? l1_minus1 + 1u : 0u;
          bool bipred = c->slice_type == 0;

          bit(&w, c->override_active);
          if (c->override_active)
            {
              ue(&w, c->l0_active_minus1);
              if (bipred)
                {
                  ue(&w, c->l1_active_minus1);
                }
            }
          if (pps->lists_modification_present && c->used_refs > 1u)
            {
              uint32_t entry_bits = 0;

              for (uint32_t probe = c->used_refs - 1u; probe != 0;
                   probe >>= 1)
                {
                  entry_bits++;
                }
              bit(&w, c->list_modification);
              if (c->list_modification)
                {
                  for (uint32_t i = 0; i < l0_refs; i++)
                    {
                      bits(&w, entry_bits, c->list_entry_l0[i]);
                    }
                }
              if (bipred)
                {
                  bit(&w, c->list_modification_l1);
                  if (c->list_modification_l1)
                    {
                      for (uint32_t i = 0; i < l1_refs; i++)
                        {
                          bits(&w, entry_bits, c->list_entry_l1[i]);
                        }
                    }
                }
            }
          if (bipred)
            {
              bit(&w, c->mvd_l1_zero);
            }
          if (pps->cabac_init_present)
            {
              bit(&w, c->cabac_init);
            }
          if (c->slice_temporal_mvp)
            {
              uint32_t selected_minus1 = l0_minus1;

              if (bipred)
                {
                  bit(&w, c->collocated_from_l0);
                  if (!c->collocated_from_l0)
                    {
                      selected_minus1 = l1_minus1;
                    }
                }
              if (selected_minus1 > 0)
                {
                  ue(&w, c->collocated_ref_idx);
                }
            }
          if ((!bipred && pps->weighted_pred) ||
              (bipred && pps->weighted_bipred))
            {
              ue(&w, c->luma_log2_weight_denom);
              if (sps->chroma_format_idc != 0)
                {
                  se(&w, c->delta_chroma_log2_weight_denom);
                }
              for (uint32_t i = 0; i < l0_refs; i++)
                {
                  bit(&w, (c->luma_weight_flags >> i) & 1u);
                }
              if (sps->chroma_format_idc != 0)
                {
                  for (uint32_t i = 0; i < l0_refs; i++)
                    {
                      bit(&w, (c->chroma_weight_flags >> i) & 1u);
                    }
                }
              for (uint32_t i = 0; i < l0_refs; i++)
                {
                  if (((c->luma_weight_flags >> i) & 1u) != 0)
                    {
                      se(&w, c->delta_luma_weight[i]);
                      se(&w, c->luma_offset[i]);
                    }
                  if (((c->chroma_weight_flags >> i) & 1u) != 0)
                    {
                      for (uint32_t component = 0; component < 2; component++)
                        {
                          se(&w, c->delta_chroma_weight[i][component]);
                          se(&w, c->delta_chroma_offset[i][component]);
                        }
                    }
                }
              if (bipred)
                {
                  for (uint32_t i = 0; i < l1_refs; i++)
                    {
                      bit(&w, (c->l1_luma_weight_flags >> i) & 1u);
                    }
                  if (sps->chroma_format_idc != 0)
                    {
                      for (uint32_t i = 0; i < l1_refs; i++)
                        {
                          bit(&w, (c->l1_chroma_weight_flags >> i) & 1u);
                        }
                    }
                  for (uint32_t i = 0; i < l1_refs; i++)
                    {
                      if (((c->l1_luma_weight_flags >> i) & 1u) != 0)
                        {
                          se(&w, c->l1_delta_luma_weight[i]);
                          se(&w, c->l1_luma_offset[i]);
                        }
                      if (((c->l1_chroma_weight_flags >> i) & 1u) != 0)
                        {
                          for (uint32_t component = 0; component < 2;
                               component++)
                            {
                              se(&w, c->l1_delta_chroma_weight[i][component]);
                              se(&w,
                                 c->l1_delta_chroma_offset[i][component]);
                            }
                        }
                    }
                }
            }
          ue(&w, c->five_minus_max_num_merge_cand);
        }
      se(&w, c->qp_delta);
      if (pps->slice_chroma_qp_offsets_present)
        {
          se(&w, c->cb_qp);
          se(&w, c->cr_qp);
        }
      if (pps->deblocking_filter_override_enabled)
        {
          bit(&w, c->deblock_disabled);
        }
      if (!(pps->deblocking_filter_override_enabled ?
            c->deblock_disabled : pps->deblocking_filter_disabled))
        {
          se(&w, c->beta);
          se(&w, c->tc);
        }
      if (pps->loop_filter_across_slices_enabled &&
          (c->sao_luma || c->sao_chroma ||
           !(pps->deblocking_filter_override_enabled ?
             c->deblock_disabled : pps->deblocking_filter_disabled)))
        {
          bit(&w, c->loop_filter);
        }
    }
  if (pps->tiles_enabled || pps->entropy_coding_sync_enabled)
    {
      ue(&w, c->entry_points);
      if (c->entry_points != 0)
        {
          ue(&w, c->entry_len_minus1);
          for (uint32_t i = 0; i < c->entry_points; i++)
            {
              bits(&w, c->entry_len_minus1 + 1u,
                   i == 0 ? c->entry0 : c->entry1);
            }
        }
    }
  bit(&w, c->alignment_stop);
  while (w.bits % 8u != 0)
    {
      bit(&w, false);
    }
  header_bits = (uint32_t)w.bits;
  header_bytes = w.bits / 8u;
  if (c->include_data)
    {
      for (size_t i = 0; i < sizeof(payload); i++)
        {
          w.bytes[w.bits / 8u] = payload[i];
          w.bits += 8;
        }
    }

  nal[0] = (uint8_t)(c->nal_type << 1);
  nal[1] = 1;
  zeros = 0;
  for (size_t i = 0; i < w.bits / 8u; i++)
    {
      uint8_t byte = w.bytes[i];
      if (zeros >= 2 && byte <= 3)
        {
          nal[out++] = 3;
          zeros = 0;
        }
      nal[out++] = byte;
      zeros = byte == 0 ? zeros + 1u : 0;
      if ((i + 1u) * 8u == header_bits)
        {
          /* Header byte count is retained only for simple no-EPB vectors. */
        }
    }
  (void)header_bytes;
  return out;
}

int main(void)
{
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_sps_s base_sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_pps_s base_pps;
  struct bcm2711_rpivid_hevc_slice_s slice;
  struct bcm2711_rpivid_hevc_slice_s sentinel;
  struct slice_config_s config;
  uint8_t nal[128];
  size_t size;

  assert(bcm2711_rpivid_hevc_sps_parse(g_sps, sizeof(g_sps), &sps) == 0);
  assert(bcm2711_rpivid_hevc_pps_parse(g_pps, sizeof(g_pps), &sps, &pps) == 0);
  base_sps = sps;
  base_pps = pps;
  assert(bcm2711_rpivid_hevc_slice_parse(NULL, 4, &sps, &pps, &slice) ==
         -EINVAL);

  default_slice(&config);
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.nal_unit_type == 19 && slice.layer_id == 0 &&
         slice.temporal_id_plus1 == 1 && slice.first_slice_segment_in_pic &&
         !slice.no_output_of_prior_pics && slice.pps_id == 0 &&
         slice.slice_segment_address == 0 &&
         slice.reserved_header_bits == 2 && slice.slice_type == 2 &&
         !slice.output_flag && slice.colour_plane_id == 0 &&
         slice.sao_luma && slice.sao_chroma && slice.cb_qp_offset == -1 &&
         slice.slice_qp_delta == 4 && slice.cr_qp_offset == 2 &&
         !slice.deblocking_filter_disabled &&
         slice.beta_offset_div2 == -1 && slice.tc_offset_div2 == 2 &&
         slice.loop_filter_across_slices && slice.num_entry_point_offsets == 0 &&
         nal[slice.data_byte_offset] == 0xde &&
         slice.bit_size == (uint64_t)size * 8u);

  sps = base_sps;
  pps = base_pps;
  pps.weighted_bipred = true;
  default_b_slice(&config);
  config.mvd_l1_zero = true;
  config.luma_weight_flags = 1;
  config.chroma_weight_flags = 1;
  config.l1_luma_weight_flags = 1;
  config.l1_chroma_weight_flags = 1;
  config.delta_luma_weight[0] = 1;
  config.luma_offset[0] = -2;
  config.delta_chroma_weight[0][0] = 2;
  config.delta_chroma_offset[0][0] = -3;
  config.l1_delta_luma_weight[0] = -4;
  config.l1_luma_offset[0] = 5;
  config.l1_delta_chroma_weight[0][1] = 6;
  config.l1_delta_chroma_offset[0][1] = -7;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.nal_unit_type == 0 && slice.slice_type == 0 &&
         slice.pic_order_cnt_lsb == 1 &&
         slice.short_term_ref_pic_set.num_negative_pics == 1 &&
         slice.short_term_ref_pic_set.num_positive_pics == 1 &&
         slice.short_term_ref_pic_set.delta_poc_s0[0] == -1 &&
         slice.short_term_ref_pic_set.delta_poc_s1[0] == 1 &&
         slice.short_term_ref_pic_set.used_by_curr_pic_s0[0] &&
         slice.short_term_ref_pic_set.used_by_curr_pic_s1[0] &&
         slice.num_ref_idx_active_override &&
         slice.num_ref_idx_l0_active_minus1 == 0 &&
         slice.num_ref_idx_l1_active_minus1 == 0 &&
         slice.mvd_l1_zero_flag && slice.collocated_from_l0_flag == false &&
         slice.collocated_ref_idx == 0 &&
         slice.pred_weight_l0.luma_log2_weight_denom == 7 &&
         slice.pred_weight_l0.luma_weight_l0_flag[0] &&
         slice.pred_weight_l0.chroma_weight_l0_flag[0] &&
         slice.pred_weight_l0.delta_luma_weight_l0[0] == 1 &&
         slice.pred_weight_l0.delta_chroma_offset_l0[0][0] == -3 &&
         slice.pred_weight_l1.luma_log2_weight_denom == 7 &&
         slice.pred_weight_l1.delta_chroma_log2_weight_denom == -1 &&
         slice.pred_weight_l1.luma_weight_l1_flag[0] &&
         slice.pred_weight_l1.chroma_weight_l1_flag[0] &&
         slice.pred_weight_l1.delta_luma_weight_l1[0] == -4 &&
         slice.pred_weight_l1.luma_offset_l1[0] == 5 &&
         slice.pred_weight_l1.delta_chroma_weight_l1[0][1] == 6 &&
         slice.pred_weight_l1.delta_chroma_offset_l1[0][1] == -7 &&
         slice.slice_qp_delta == -1);

  sps = base_sps;
  pps = base_pps;
  pps.weighted_bipred = true;
  default_b_slice(&config);
  config.negative_pics = 2;
  config.negative_delta_minus1[1] = 0;
  config.negative_used[1] = true;
  config.used_refs = 3;
  config.l0_active_minus1 = 1;
  config.l1_active_minus1 = 1;
  config.collocated_from_l0 = false;
  config.collocated_ref_idx = 1;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.num_ref_idx_l0_active_minus1 == 1 &&
         slice.num_ref_idx_l1_active_minus1 == 1 &&
         !slice.collocated_from_l0_flag &&
         slice.collocated_ref_idx == 1);

  sps = base_sps;
  pps = base_pps;
  pps.weighted_pred = true;
  pps.weighted_bipred = false;
  default_b_slice(&config);
  config.luma_log2_weight_denom = 99;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);

  default_slice(&config);
  config.nal_type = 20;
  config.no_output_prior = true;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.nal_unit_type == 20 && slice.no_output_of_prior_pics);

  config.entry_points = 2;
  config.entry_len_minus1 = 3;
  config.entry0 = 5;
  config.entry1 = 9;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.num_entry_point_offsets == 2 &&
         slice.entry_point_offset_len_minus1 == 3 &&
         slice.entry_point_offset_minus1[0] == 5 &&
         slice.entry_point_offset_minus1[1] == 9);

  sps.width = 192;
  sps.height = 256;
  pps.dependent_slice_segments_enabled = true;
  default_slice(&config);
  config.first_slice = false;
  config.no_output_prior = true;
  config.slice_address = 8;
  config.entry_points = 1;
  config.entry_len_minus1 = 2;
  config.entry0 = 3;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(!slice.first_slice_segment_in_pic &&
         slice.no_output_of_prior_pics &&
         slice.slice_segment_address == 8 &&
         slice.num_entry_point_offsets == 1 &&
         slice.entry_point_offset_minus1[0] == 3);
  config.dependent = true;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.dependent_slice_segment &&
         slice.slice_segment_address == 8 &&
         slice.num_entry_point_offsets == 1 && slice.slice_type == 0);
  pps.dependent_slice_segments_enabled = false;

  sps.separate_colour_plane = true;
  pps.output_flag_present = true;
  default_slice(&config);
  config.colour_plane_id = 2;
  config.output_flag = true;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.colour_plane_id == 2 && slice.output_flag);

  memset(&sentinel, 0xa5, sizeof(sentinel));
#define REJECT_SLICE(setup, error)                                            \
  do                                                                          \
    {                                                                         \
      default_slice(&config);                                                 \
      setup;                                                                  \
      size = build_slice(nal, &config, &sps, &pps);                           \
      slice = sentinel;                                                       \
      assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice)   \
             == (error));                                                     \
      assert(memcmp(&slice, &sentinel, sizeof(slice)) == 0);                  \
    }                                                                         \
  while (0)

  REJECT_SLICE(config.first_slice = false; config.slice_address = 0,
               -ERANGE);
  REJECT_SLICE(config.first_slice = false; config.slice_address = 15,
               -ERANGE);
  REJECT_SLICE(config.slice_type = 1, -EINVAL);
  REJECT_SLICE(config.pps_id = 1, -EINVAL);
  REJECT_SLICE(config.qp_delta = 29, -ERANGE);
  REJECT_SLICE(config.cb_qp = 13, -ERANGE);
  REJECT_SLICE(config.beta = 7, -ERANGE);
  REJECT_SLICE(config.entry_points = 17, -ENOTSUP);
  REJECT_SLICE(config.entry_points = 1; config.entry_len_minus1 = 32,
               -ERANGE);
  REJECT_SLICE(config.alignment_stop = false, -EINVAL);
  REJECT_SLICE(config.include_data = false, -EINVAL);
  REJECT_SLICE(config.nal_type = 10, -ENOTSUP);

  sps = base_sps;
  pps = base_pps;
  default_p_slice(&config);
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.nal_unit_type == 1 && slice.first_slice_segment_in_pic &&
         !slice.no_output_of_prior_pics && slice.slice_type == 1 &&
         slice.pic_order_cnt_lsb == 1 &&
         !slice.short_term_ref_pic_set_sps_flag &&
         slice.short_term_ref_pic_set_idx == 0 &&
         slice.short_term_ref_pic_set.num_negative_pics == 1 &&
         slice.short_term_ref_pic_set.num_positive_pics == 0 &&
         slice.short_term_ref_pic_set.delta_poc_s0[0] == -1 &&
         slice.short_term_ref_pic_set.used_by_curr_pic_s0[0] &&
         slice.slice_temporal_mvp_enabled && slice.sao_luma &&
         slice.sao_chroma && slice.num_ref_idx_active_override &&
         slice.num_ref_idx_l0_active_minus1 == 0 &&
         !slice.cabac_init_flag && slice.collocated_from_l0_flag &&
         slice.collocated_ref_idx == 0 &&
         slice.pred_weight_l0.luma_log2_weight_denom == 7 &&
         slice.pred_weight_l0.delta_chroma_log2_weight_denom == -1 &&
         !slice.pred_weight_l0.luma_weight_l0_flag[0] &&
         !slice.pred_weight_l0.chroma_weight_l0_flag[0] &&
         slice.five_minus_max_num_merge_cand == 2 &&
         slice.slice_qp_delta == -4 && slice.loop_filter_across_slices &&
         slice.num_entry_point_offsets == 0 &&
         nal[slice.data_byte_offset] == 0xde &&
         slice.bit_size == (uint64_t)size * 8u);

  sps = base_sps;
  pps = base_pps;
  pps.cabac_init_present = true;
  default_p_slice(&config);
  config.negative_pics = 2;
  config.negative_delta_minus1[1] = 0;
  config.negative_used[1] = true;
  config.used_refs = 2;
  config.override_active = true;
  config.l0_active_minus1 = 1;
  config.cabac_init = true;
  config.collocated_ref_idx = 1;
  config.delta_chroma_log2_weight_denom = -2;
  config.luma_weight_flags = 3;
  config.chroma_weight_flags = 1;
  config.delta_luma_weight[0] = 1;
  config.luma_offset[0] = -2;
  config.delta_luma_weight[1] = -2;
  config.luma_offset[1] = 3;
  config.delta_chroma_weight[0][0] = -1;
  config.delta_chroma_offset[0][0] = 7;
  config.delta_chroma_weight[0][1] = 2;
  config.delta_chroma_offset[0][1] = -8;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.short_term_ref_pic_set.num_negative_pics == 2 &&
         slice.short_term_ref_pic_set.delta_poc_s0[0] == -1 &&
         slice.short_term_ref_pic_set.delta_poc_s0[1] == -2 &&
         slice.num_ref_idx_active_override &&
         slice.num_ref_idx_l0_active_minus1 == 1 && slice.cabac_init_flag &&
         slice.collocated_ref_idx == 1 &&
         slice.pred_weight_l0.delta_chroma_log2_weight_denom == -2 &&
         slice.pred_weight_l0.luma_weight_l0_flag[0] &&
         slice.pred_weight_l0.luma_weight_l0_flag[1] &&
         slice.pred_weight_l0.chroma_weight_l0_flag[0] &&
         !slice.pred_weight_l0.chroma_weight_l0_flag[1] &&
         slice.pred_weight_l0.delta_luma_weight_l0[0] == 1 &&
         slice.pred_weight_l0.luma_offset_l0[0] == -2 &&
         slice.pred_weight_l0.delta_luma_weight_l0[1] == -2 &&
         slice.pred_weight_l0.luma_offset_l0[1] == 3 &&
         slice.pred_weight_l0.delta_chroma_weight_l0[0][0] == -1 &&
         slice.pred_weight_l0.delta_chroma_offset_l0[0][0] == 7 &&
         slice.pred_weight_l0.delta_chroma_weight_l0[0][1] == 2 &&
         slice.pred_weight_l0.delta_chroma_offset_l0[0][1] == -8);

  sps = base_sps;
  pps = base_pps;
  sps.num_short_term_ref_pic_sets = 2;
  sps.short_term_ref_pic_set[0].num_negative_pics = 1;
  sps.short_term_ref_pic_set[0].delta_poc_s0[0] = -1;
  sps.short_term_ref_pic_set[0].used_by_curr_pic_s0[0] = true;
  sps.short_term_ref_pic_set[1].num_negative_pics = 2;
  sps.short_term_ref_pic_set[1].delta_poc_s0[0] = -1;
  sps.short_term_ref_pic_set[1].delta_poc_s0[1] = -3;
  sps.short_term_ref_pic_set[1].used_by_curr_pic_s0[0] = true;
  sps.short_term_ref_pic_set[1].used_by_curr_pic_s0[1] = true;
  default_p_slice(&config);
  config.short_term_ref_pic_set_sps_flag = true;
  config.short_term_ref_pic_set_idx = 1;
  config.used_refs = 2;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.short_term_ref_pic_set_sps_flag &&
         slice.short_term_ref_pic_set_idx == 1 &&
         slice.short_term_ref_pic_set.num_negative_pics == 2 &&
         slice.short_term_ref_pic_set.delta_poc_s0[1] == -3);

  sps = base_sps;
  pps = base_pps;
  sps.num_short_term_ref_pic_sets = 1;
  sps.short_term_ref_pic_set[0].num_negative_pics = 1;
  sps.short_term_ref_pic_set[0].delta_poc_s0[0] = -1;
  sps.short_term_ref_pic_set[0].used_by_curr_pic_s0[0] = true;
  sps.short_term_ref_pic_set[0].num_positive_pics = 1;
  sps.short_term_ref_pic_set[0].delta_poc_s1[0] = 1;
  sps.short_term_ref_pic_set[0].used_by_curr_pic_s1[0] = true;
  default_p_slice(&config);
  config.rps_predicted = true;
  config.rps_delta_sign = true;
  config.rps_abs_delta_minus1 = 1;
  config.rps_used_mask = 7;
  config.used_refs = 3;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(!slice.short_term_ref_pic_set_sps_flag &&
         slice.short_term_ref_pic_set.num_negative_pics == 3 &&
         slice.short_term_ref_pic_set.num_positive_pics == 0 &&
         slice.short_term_ref_pic_set.delta_poc_s0[0] == -1 &&
         slice.short_term_ref_pic_set.delta_poc_s0[1] == -2 &&
         slice.short_term_ref_pic_set.delta_poc_s0[2] == -3 &&
         slice.short_term_ref_pic_set.used_by_curr_pic_s0[0] &&
         slice.short_term_ref_pic_set.used_by_curr_pic_s0[1] &&
         slice.short_term_ref_pic_set.used_by_curr_pic_s0[2]);

  config.rps_delta_sign = false;
  config.rps_used_mask = 5;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.short_term_ref_pic_set.num_negative_pics == 0 &&
         slice.short_term_ref_pic_set.num_positive_pics == 2 &&
         slice.short_term_ref_pic_set.delta_poc_s1[0] == 1 &&
         slice.short_term_ref_pic_set.delta_poc_s1[1] == 2);

  sps.log2_max_pic_order_cnt_lsb = 16u;
  config.poc_lsb = 60000u;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0 &&
         slice.pic_order_cnt_lsb == 60000u);
  sps.log2_max_pic_order_cnt_lsb = 4u;
  config.poc_lsb = 1u;

  config.rps_reference_idx = 1;
  size = build_slice(nal, &config, &sps, &pps);
  slice = sentinel;
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) ==
         -ERANGE);
  assert(memcmp(&slice, &sentinel, sizeof(slice)) == 0);

  config.rps_reference_idx = 0;
  config.rps_abs_delta_minus1 = 32768;
  size = build_slice(nal, &config, &sps, &pps);
  slice = sentinel;
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) ==
         -ERANGE);
  assert(memcmp(&slice, &sentinel, sizeof(slice)) == 0);

  sps = base_sps;
  pps = base_pps;
  pps.lists_modification_present = true;
  sps.long_term_ref_pics_present = true;
  default_p_slice(&config);
  config.num_long_term_pics = 2;
  config.lt_poc_lsb[0] = 0;
  config.lt_used[0] = true;
  config.lt_delta_present[0] = true;
  config.lt_delta_cycle[0] = 1;
  config.lt_poc_lsb[1] = 1;
  config.lt_used[1] = false;
  config.lt_delta_present[1] = true;
  config.lt_delta_cycle[1] = 2;
  config.used_refs = 2;
  config.l0_active_minus1 = 1;
  config.list_modification = true;
  config.list_entry_l0[0] = 1;
  config.list_entry_l0[1] = 0;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.num_long_term_sps == 0 &&
         slice.num_long_term_pics == 2 &&
         slice.num_long_term_total == 2 &&
         slice.long_term_ref[0].poc_lsb == 0 &&
         slice.long_term_ref[0].used_by_current &&
         slice.long_term_ref[0].delta_poc_msb_present &&
         slice.long_term_ref[0].delta_poc_msb_cycle == 1 &&
         slice.long_term_ref[1].poc_lsb == 1 &&
         !slice.long_term_ref[1].used_by_current &&
         slice.long_term_ref[1].delta_poc_msb_cycle == 3 &&
         slice.ref_pic_list_modification_l0_flag &&
         slice.list_entry_l0[0] == 1 && slice.list_entry_l0[1] == 0);

  sps = base_sps;
  pps = base_pps;
  sps.long_term_ref_pics_present = true;
  sps.num_long_term_ref_pics_sps = 2;
  sps.lt_ref_pic_poc_lsb_sps[0] = 1;
  sps.used_by_curr_pic_lt_sps_flag[0] = true;
  sps.lt_ref_pic_poc_lsb_sps[1] = 9;
  sps.used_by_curr_pic_lt_sps_flag[1] = false;
  default_p_slice(&config);
  config.num_long_term_sps = 1;
  config.lt_idx_sps[0] = 1;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.num_long_term_sps == 1 && slice.num_long_term_total == 1 &&
         slice.long_term_ref[0].poc_lsb == 9 &&
         !slice.long_term_ref[0].used_by_current);

  sps.num_long_term_ref_pics_sps = 3;
  config.lt_idx_sps[0] = 3;
  size = build_slice(nal, &config, &sps, &pps);
  slice = sentinel;
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) ==
         -ERANGE);
  assert(memcmp(&slice, &sentinel, sizeof(slice)) == 0);

  sps = base_sps;
  pps = base_pps;
  pps.lists_modification_present = true;
  default_p_slice(&config);
  config.negative_pics = 3;
  config.negative_delta_minus1[1] = 0;
  config.negative_delta_minus1[2] = 0;
  config.negative_used[1] = true;
  config.negative_used[2] = true;
  config.used_refs = 3;
  config.l0_active_minus1 = 1;
  config.list_modification = true;
  config.list_entry_l0[0] = 2;
  config.list_entry_l0[1] = 0;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.ref_pic_list_modification_l0_flag &&
         !slice.ref_pic_list_modification_l1_flag &&
         slice.list_entry_l0[0] == 2 && slice.list_entry_l0[1] == 0);
  config.list_entry_l0[1] = 3;
  size = build_slice(nal, &config, &sps, &pps);
  slice = sentinel;
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) ==
         -ERANGE);
  assert(memcmp(&slice, &sentinel, sizeof(slice)) == 0);

  sps = base_sps;
  pps = base_pps;
  pps.weighted_pred = false;
  default_p_slice(&config);
  config.luma_log2_weight_denom = 99;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);

#define REJECT_P_SLICE(setup, error)                                          \
  do                                                                          \
    {                                                                         \
      sps = base_sps;                                                         \
      pps = base_pps;                                                         \
      default_p_slice(&config);                                               \
      setup;                                                                  \
      size = build_slice(nal, &config, &sps, &pps);                           \
      slice = sentinel;                                                       \
      assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice)   \
             == (error));                                                     \
      assert(memcmp(&slice, &sentinel, sizeof(slice)) == 0);                  \
    }                                                                         \
  while (0)

  REJECT_P_SLICE(config.negative_used[0] = false; config.used_refs = 0,
                 -EINVAL);
  REJECT_P_SLICE(config.negative_pics = 2;
                 config.negative_delta_minus1[1] = 0;
                 config.negative_used[1] = true;
                 config.used_refs = 2; config.override_active = true;
                 config.l0_active_minus1 = 2, -EINVAL);
  REJECT_P_SLICE(config.negative_pics = 2;
                 config.negative_delta_minus1[1] = 0;
                 config.negative_used[1] = true;
                 config.used_refs = 2; config.override_active = true;
                 config.l0_active_minus1 = 1; config.collocated_ref_idx = 2,
                 -ERANGE);
  REJECT_P_SLICE(config.five_minus_max_num_merge_cand = 5, -ERANGE);
  REJECT_P_SLICE(config.luma_log2_weight_denom = 8, -ERANGE);
  REJECT_P_SLICE(config.delta_chroma_log2_weight_denom = 1, -ERANGE);
  REJECT_P_SLICE(config.luma_weight_flags = 1;
                 config.delta_luma_weight[0] = 128, -ERANGE);
  REJECT_P_SLICE(config.luma_weight_flags = 1;
                 config.luma_offset[0] = -129, -ERANGE);
  REJECT_P_SLICE(config.chroma_weight_flags = 1;
                 config.delta_chroma_weight[0][0] = 128, -ERANGE);
  REJECT_P_SLICE(config.chroma_weight_flags = 1;
                 config.delta_chroma_offset[0][0] = -1025, -ERANGE);
  REJECT_P_SLICE(config.nal_type = 10, -ENOTSUP);
  REJECT_P_SLICE(config.nal_type = 16, -EINVAL);
  REJECT_P_SLICE(config.slice_type = 3, -EINVAL);
  REJECT_P_SLICE(config.override_active = true; config.l0_active_minus1 = 15,
                 -ERANGE);
  REJECT_P_SLICE(config.short_term_ref_pic_set_sps_flag = true, -EINVAL);
  REJECT_P_SLICE(sps.num_short_term_ref_pic_sets = 3;
                 config.short_term_ref_pic_set_sps_flag = true;
                 config.short_term_ref_pic_set_idx = 3, -ERANGE);
  REJECT_P_SLICE(sps.log2_max_pic_order_cnt_lsb = 3, -EINVAL);

#define REJECT_B_SLICE(setup, error)                                          \
  do                                                                          \
    {                                                                         \
      sps = base_sps;                                                         \
      pps = base_pps;                                                         \
      default_b_slice(&config);                                               \
      setup;                                                                  \
      size = build_slice(nal, &config, &sps, &pps);                           \
      slice = sentinel;                                                       \
      assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice)   \
             == (error));                                                     \
      assert(memcmp(&slice, &sentinel, sizeof(slice)) == 0);                  \
    }                                                                         \
  while (0)

  REJECT_B_SLICE(config.override_active = true;
                 config.l0_active_minus1 = 15, -ERANGE);
  REJECT_B_SLICE(config.override_active = true;
                 config.l1_active_minus1 = 15, -ERANGE);
  REJECT_B_SLICE(config.positive_used[0] = false;
                 config.override_active = true;
                 config.l1_active_minus1 = 1, -EINVAL);
  REJECT_B_SLICE(config.negative_pics = 2;
                 config.negative_delta_minus1[1] = 0;
                 config.negative_used[1] = true;
                 config.used_refs = 3; config.l0_active_minus1 = 1;
                 config.l1_active_minus1 = 1;
                 config.collocated_from_l0 = false;
                 config.collocated_ref_idx = 2, -ERANGE);
  sps = base_sps;
  pps = base_pps;
  pps.lists_modification_present = true;
  default_b_slice(&config);
  config.negative_pics = 2;
  config.negative_delta_minus1[1] = 0;
  config.negative_used[1] = true;
  config.used_refs = 3;
  config.list_modification = true;
  config.list_entry_l0[0] = 2;
  config.list_modification_l1 = true;
  config.list_entry_l1[0] = 1;
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(slice.ref_pic_list_modification_l0_flag &&
         slice.ref_pic_list_modification_l1_flag &&
         slice.list_entry_l0[0] == 2 && slice.list_entry_l1[0] == 1);
  config.list_entry_l1[0] = 3;
  size = build_slice(nal, &config, &sps, &pps);
  slice = sentinel;
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) ==
         -ERANGE);
  assert(memcmp(&slice, &sentinel, sizeof(slice)) == 0);
  REJECT_B_SLICE(pps.weighted_bipred = true;
                 config.l1_luma_weight_flags = 1;
                 config.l1_delta_luma_weight[0] = 128, -ERANGE);
  REJECT_B_SLICE(pps.weighted_bipred = true;
                 config.l1_chroma_weight_flags = 1;
                 config.l1_delta_chroma_offset[0][0] = -1025, -ERANGE);
  REJECT_B_SLICE(config.nal_type = 16, -EINVAL);

  sps = base_sps;
  pps = base_pps;

  default_slice(&config);
  size = build_slice(nal, &config, &sps, &pps);
  nal[0] |= 0x80;
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) ==
         -EINVAL);
  nal[0] &= 0x7f;
  nal[1] = 0;
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) ==
         -EINVAL);
  nal[1] = 1;
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, slice.data_byte_offset,
                                         &sps, &pps, &slice) == -EINVAL);

  pps.slice_segment_header_extension_present = true;
  default_slice(&config);
  size = build_slice(nal, &config, &sps, &pps);
  assert(bcm2711_rpivid_hevc_slice_parse(nal, size, &sps, &pps, &slice) ==
         -ENOTSUP);
  return 0;
}
