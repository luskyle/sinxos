/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_sps.h"

static const uint8_t g_golden_sps[27] =
{
  0x42, 0x01, 0x01, 0x01, 0x60, 0x00, 0x00, 0x03, 0x00, 0xb0,
  0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00, 0x5d, 0xa0, 0x20,
  0x81, 0x05, 0xe4, 0xe4, 0xb4, 0x9a, 0xc8
};

struct bit_writer_s
{
  uint8_t bytes[256];
  size_t bits;
};

struct sps_config_s
{
  uint8_t profile_idc;
  uint8_t max_sub_layers_minus1;
  uint32_t width;
  uint32_t height;
  bool conformance;
  uint32_t crop[4];
  uint32_t chroma_format_idc;
  uint32_t bit_depth_luma_minus8;
  uint32_t bit_depth_chroma_minus8;
  uint32_t log2_poc_minus4;
  bool ordering_present;
  bool sub_profile_present;
  uint32_t buffering_minus1;
  uint32_t reorder_pics;
  uint32_t min_cb_minus3;
  uint32_t diff_cb;
  uint32_t min_tb_minus2;
  uint32_t diff_tb;
  uint32_t depth_inter;
  uint32_t depth_intra;
  bool scaling_enabled;
  bool scaling_present;
  bool scaling_explicit;
  bool amp;
  bool sao;
  bool pcm;
  uint32_t pcm_luma_minus1;
  uint32_t pcm_chroma_minus1;
  uint32_t pcm_min_minus3;
  uint32_t pcm_diff;
  bool pcm_loop_filter;
  uint32_t short_term_rps;
  bool rps_predict;
  bool rps_delta_sign;
  uint32_t rps_abs_delta_minus1;
  uint32_t rps_used_mask;
  uint32_t rps_use_mask;
  bool long_term;
  uint32_t lt_count;
  uint16_t lt_lsb[32];
  bool lt_used[32];
  bool temporal_mvp;
  bool strong_smoothing;
  bool vui;
  bool extension;
  bool trailing_stop;
  bool bad_reserved;
};

static void writer_bits(struct bit_writer_s *writer, unsigned int count,
                        uint64_t value)
{
  unsigned int index;

  assert(count <= 64);
  for (index = 0; index < count; index++)
    {
      unsigned int bit = count - 1u - index;
      size_t position = writer->bits++;

      if (((value >> bit) & 1u) != 0)
        {
          writer->bytes[position / 8u] |=
            (uint8_t)(1u << (7u - position % 8u));
        }
    }
}

static void writer_bit(struct bit_writer_s *writer, bool value)
{
  writer_bits(writer, 1, value);
}

static void writer_ue(struct bit_writer_s *writer, uint32_t value)
{
  uint32_t code = value + 1u;
  unsigned int width = 0;
  uint32_t probe = code;

  while (probe != 0)
    {
      width++;
      probe >>= 1;
    }
  if (width > 1)
    {
      writer_bits(writer, width - 1u, 0);
    }
  writer_bits(writer, width, code);
}

static bool profile_constraints(uint8_t profile_idc)
{
  return profile_idc == 4u || profile_idc == 5u || profile_idc == 6u ||
         profile_idc == 7u || profile_idc == 8u || profile_idc == 9u ||
         profile_idc == 10u || profile_idc == 11u || profile_idc == 13u ||
         profile_idc == 14u;
}

static bool profile_14bit(uint8_t profile_idc)
{
  return profile_idc == 5u || profile_idc == 9u || profile_idc == 10u ||
         profile_idc == 11u || profile_idc == 13u;
}

static void writer_profile_fields(struct bit_writer_s *writer, uint8_t idc,
                                  bool bad_reserved)
{
  unsigned int flags;
  unsigned int reserved;

  writer_bits(writer, 2, 0);
  writer_bit(writer, false);
  writer_bits(writer, 5, idc);
  writer_bits(writer, 32, UINT32_C(0x60000000));
  writer_bit(writer, true);
  writer_bit(writer, false);
  writer_bit(writer, true);
  writer_bit(writer, true);
  if (profile_constraints(idc))
    {
      flags = profile_14bit(idc) ? 10u : 9u;
      reserved = profile_14bit(idc) ? 33u : 34u;
      writer_bits(writer, flags, bad_reserved ? 1u : 0u);
    }
  else
    {
      reserved = 43u;
    }
  if (bad_reserved)
    {
      writer_bit(writer, true);
      if (reserved > 1)
        {
          writer_bits(writer, reserved - 1u, 0);
        }
    }
  else
    {
      writer_bits(writer, reserved, 0);
    }
  writer_bit(writer, false);
}

static void default_sps(struct sps_config_s *config)
{
  memset(config, 0, sizeof(*config));
  config->profile_idc = 1;
  config->width = 64;
  config->height = 64;
  config->chroma_format_idc = 1;
  config->ordering_present = true;
  config->buffering_minus1 = 3;
  config->diff_cb = 3;
  config->diff_tb = 2;
  config->depth_inter = 1;
  config->depth_intra = 1;
  config->amp = true;
  config->sao = true;
  config->temporal_mvp = true;
  config->strong_smoothing = true;
  config->trailing_stop = true;
}

static size_t build_sps(uint8_t *nal, const struct sps_config_s *config)
{
  struct bit_writer_s writer;
  uint8_t zeros = 0;
  size_t rbsp_bytes;
  size_t out = 2;
  size_t index;
  unsigned int first_layer;
  unsigned int layer;

  memset(&writer, 0, sizeof(writer));
  writer_bits(&writer, 4, 0);
  writer_bits(&writer, 3, config->max_sub_layers_minus1);
  writer_bit(&writer, true);
  writer_profile_fields(&writer, config->profile_idc,
                        config->bad_reserved);
  writer_bits(&writer, 8, 93);
  if (config->max_sub_layers_minus1 != 0)
    {
      for (layer = 0; layer < config->max_sub_layers_minus1; layer++)
        {
          writer_bit(&writer, config->sub_profile_present && layer == 0);
          writer_bit(&writer, config->sub_profile_present && layer == 0);
        }
      for (layer = config->max_sub_layers_minus1; layer < 8; layer++)
        {
          writer_bits(&writer, 2, 0);
        }
      for (layer = 0; layer < config->max_sub_layers_minus1; layer++)
        {
          if (config->sub_profile_present && layer == 0)
            {
              writer_profile_fields(&writer, 4, config->bad_reserved);
              writer_bits(&writer, 8, 90);
            }
        }
    }

  writer_ue(&writer, 0);
  writer_ue(&writer, config->chroma_format_idc);
  if (config->chroma_format_idc == 3)
    {
      writer_bit(&writer, false);
    }
  writer_ue(&writer, config->width);
  writer_ue(&writer, config->height);
  writer_bit(&writer, config->conformance);
  if (config->conformance)
    {
      for (index = 0; index < 4; index++)
        {
          writer_ue(&writer, config->crop[index]);
        }
    }
  writer_ue(&writer, config->bit_depth_luma_minus8);
  writer_ue(&writer, config->bit_depth_chroma_minus8);
  writer_ue(&writer, config->log2_poc_minus4);
  writer_bit(&writer, config->ordering_present);
  first_layer = config->ordering_present ? 0 :
                config->max_sub_layers_minus1;
  for (layer = first_layer; layer <= config->max_sub_layers_minus1; layer++)
    {
      writer_ue(&writer, config->buffering_minus1 - layer);
      writer_ue(&writer, config->reorder_pics);
      writer_ue(&writer, layer);
    }
  writer_ue(&writer, config->min_cb_minus3);
  writer_ue(&writer, config->diff_cb);
  writer_ue(&writer, config->min_tb_minus2);
  writer_ue(&writer, config->diff_tb);
  writer_ue(&writer, config->depth_inter);
  writer_ue(&writer, config->depth_intra);
  writer_bit(&writer, config->scaling_enabled);
  if (config->scaling_enabled)
    {
      writer_bit(&writer, config->scaling_present);
      if (config->scaling_present)
        {
          for (uint32_t size = 0; size < 4u; size++)
            {
              uint32_t count = size == 3u ? 2u : 6u;

              for (uint32_t matrix = 0; matrix < count; matrix++)
                {
                  if (config->scaling_explicit && size == 0u && matrix == 0u)
                    {
                      writer_bit(&writer, true);
                      for (uint32_t coefficient = 0;
                           coefficient < 16u; coefficient++)
                        {
                          /* se(0) */
                          writer_ue(&writer, 0u);
                        }
                    }
                  else
                    {
                      writer_bit(&writer, false);
                      writer_ue(&writer, 0u);
                    }
                }
            }
        }
    }
  writer_bit(&writer, config->amp);
  writer_bit(&writer, config->sao);
  writer_bit(&writer, config->pcm);
  if (config->pcm)
    {
      writer_bits(&writer, 4, config->pcm_luma_minus1);
      if (config->chroma_format_idc != 0u)
        writer_bits(&writer, 4, config->pcm_chroma_minus1);
      writer_ue(&writer, config->pcm_min_minus3);
      writer_ue(&writer, config->pcm_diff);
      writer_bit(&writer, config->pcm_loop_filter);
    }
  writer_ue(&writer, config->short_term_rps);
  for (uint32_t i = 0; i < config->short_term_rps; i++)
    {
      if (i != 0)
        {
          writer_bit(&writer, config->rps_predict);
        }
      if (i != 0 && config->rps_predict)
        {
          writer_bit(&writer, config->rps_delta_sign);
          writer_ue(&writer, config->rps_abs_delta_minus1);
          for (uint32_t flag = 0; flag < 3u; flag++)
            {
              bool used = ((config->rps_used_mask >> flag) & 1u) != 0;

              writer_bit(&writer, used);
              if (!used)
                {
                  writer_bit(&writer,
                             ((config->rps_use_mask >> flag) & 1u) != 0);
                }
            }
          continue;
        }
      writer_ue(&writer, 1u);
      writer_ue(&writer, 1u);
      writer_ue(&writer, 0u);
      writer_bit(&writer, true);
      writer_ue(&writer, 0u);
      writer_bit(&writer, true);
    }
  writer_bit(&writer, config->long_term);
  if (config->long_term)
    {
      uint32_t poc_bits = config->log2_poc_minus4 + 4u;

      writer_ue(&writer, config->lt_count);
      for (uint32_t i = 0;
           i < config->lt_count && i < 32u; i++)
        {
          writer_bits(&writer, poc_bits, config->lt_lsb[i]);
          writer_bit(&writer, config->lt_used[i]);
        }
    }
  writer_bit(&writer, config->temporal_mvp);
  writer_bit(&writer, config->strong_smoothing);
  writer_bit(&writer, config->vui);
  if (config->vui)
    {
      /* Minimal all-absent VUI: ten presence/control flags. */
      writer_bits(&writer, 10, 0);
    }
  writer_bit(&writer, config->extension);
  writer_bit(&writer, config->trailing_stop);
  while (writer.bits % 8u != 0)
    {
      writer_bit(&writer, false);
    }
  rbsp_bytes = writer.bits / 8u;

  nal[0] = 0x42;
  nal[1] = 0x01;
  zeros = 0;
  for (index = 0; index < rbsp_bytes; index++)
    {
      uint8_t byte = writer.bytes[index];

      if (zeros >= 2 && byte <= 3)
        {
          nal[out++] = 3;
          zeros = 0;
        }
      nal[out++] = byte;
      zeros = byte == 0 ? zeros + 1u : 0;
    }
  return out;
}

int main(void)
{
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_sps_s sentinel;
  struct sps_config_s config;
  uint8_t nal[256];
  uint8_t bad[256];
  size_t size;

  memset(&sps, 0xa5, sizeof(sps));
  assert(bcm2711_rpivid_hevc_sps_parse(NULL, sizeof(g_golden_sps),
                                       &sps) == -EINVAL);
  assert(bcm2711_rpivid_hevc_sps_parse(g_golden_sps, sizeof(g_golden_sps),
                                       NULL) == -EINVAL);
  assert(bcm2711_rpivid_hevc_sps_parse(g_golden_sps, 2, &sps) == -EINVAL);
  assert(bcm2711_rpivid_hevc_sps_parse(g_golden_sps, sizeof(g_golden_sps),
                                       &sps) == 0);
  assert(sps.nal_unit_type == 33 && sps.layer_id == 0 &&
         sps.temporal_id_plus1 == 1 && sps.vps_id == 0 &&
         sps.max_sub_layers_minus1 == 0 && sps.temporal_id_nesting);
  assert(sps.profile_space == 0 && !sps.tier_flag && sps.profile_idc == 1 &&
         sps.compatibility_flags == UINT32_C(0x60000000) &&
         sps.level_idc == 93 && sps.progressive_source &&
         !sps.interlaced_source && sps.non_packed_constraint &&
         sps.frame_only_constraint);
  assert(sps.sps_id == 0 && sps.chroma_format_idc == 1 &&
         !sps.separate_colour_plane && sps.width == 64 && sps.height == 64 &&
         !sps.conformance_window && sps.bit_depth_luma_minus8 == 0 &&
         sps.bit_depth_chroma_minus8 == 0 &&
         sps.log2_max_pic_order_cnt_lsb == 4);
  assert(sps.sub_layer_ordering_info_present &&
         sps.max_dec_pic_buffering_minus1[0] == 3 &&
         sps.max_num_reorder_pics[0] == 0 &&
         sps.max_latency_increase_plus1[0] == 0);
  assert(sps.log2_min_luma_coding_block_size_minus3 == 0 &&
         sps.log2_diff_max_min_luma_coding_block_size == 3 &&
         sps.log2_ctb_size == 6 &&
         sps.log2_min_luma_transform_block_size_minus2 == 0 &&
         sps.log2_diff_max_min_luma_transform_block_size == 2 &&
         sps.log2_max_luma_transform_block_size == 4 &&
         sps.max_transform_hierarchy_depth_inter == 1 &&
         sps.max_transform_hierarchy_depth_intra == 1);
  assert(!sps.scaling_list_enabled && sps.amp_enabled &&
         sps.sample_adaptive_offset_enabled && !sps.pcm_enabled &&
         sps.num_short_term_ref_pic_sets == 0 &&
         !sps.long_term_ref_pics_present && sps.temporal_mvp_enabled &&
         sps.strong_intra_smoothing_enabled &&
         !sps.vui_parameters_present && !sps.extension_present);

  memset(&sentinel, 0xa5, sizeof(sentinel));
  sps = sentinel;
  memcpy(bad, g_golden_sps, sizeof(g_golden_sps));
  bad[0] = 0x84;
  assert(bcm2711_rpivid_hevc_sps_parse(bad, sizeof(g_golden_sps),
                                       &sps) == -EINVAL &&
         memcmp(&sps, &sentinel, sizeof(sps)) == 0);
  memcpy(bad, g_golden_sps, sizeof(g_golden_sps));
  bad[1] = 0;
  assert(bcm2711_rpivid_hevc_sps_parse(bad, sizeof(g_golden_sps),
                                       &sps) == -EINVAL);
  memcpy(bad, g_golden_sps, sizeof(g_golden_sps));
  bad[0] = 0x40;
  assert(bcm2711_rpivid_hevc_sps_parse(bad, sizeof(g_golden_sps),
                                       &sps) == -ENOENT);
  assert(bcm2711_rpivid_hevc_sps_parse(g_golden_sps, 10, &sps) == -EINVAL &&
         memcmp(&sps, &sentinel, sizeof(sps)) == 0);

  default_sps(&config);
  config.profile_idc = 5;
  config.max_sub_layers_minus1 = 1;
  config.width = 1920;
  config.height = 1080;
  config.conformance = true;
  config.crop[2] = 2;
  config.crop[3] = 3;
  config.bit_depth_luma_minus8 = 2;
  config.bit_depth_chroma_minus8 = 2;
  config.log2_poc_minus4 = 4;
  config.ordering_present = false;
  config.sub_profile_present = true;
  config.chroma_format_idc = 3;
  size = build_sps(nal, &config);
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == 0);
  assert(sps.profile_idc == 5 && sps.max_sub_layers_minus1 == 1 &&
         sps.width == 1920 && sps.height == 1080 && sps.conformance_window &&
         sps.conf_win_top == 2 && sps.conf_win_bottom == 3 &&
         sps.chroma_format_idc == 3 && !sps.separate_colour_plane &&
         sps.bit_depth_luma_minus8 == 2 &&
         sps.bit_depth_chroma_minus8 == 2 &&
         sps.log2_max_pic_order_cnt_lsb == 8 &&
         !sps.sub_layer_ordering_info_present &&
         sps.max_dec_pic_buffering_minus1[0] == 2 &&
         sps.max_dec_pic_buffering_minus1[1] == 2 &&
         sps.max_latency_increase_plus1[0] == 1 &&
         sps.max_latency_increase_plus1[1] == 1);

#define REJECT_CONFIG(field, value, error)                                    \
  do                                                                          \
    {                                                                         \
      default_sps(&config);                                                   \
      config.field = (value);                                                 \
      size = build_sps(nal, &config);                                         \
      sps = sentinel;                                                         \
      assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == (error));      \
      assert(memcmp(&sps, &sentinel, sizeof(sps)) == 0);                      \
    }                                                                         \
  while (0)

  REJECT_CONFIG(width, 0, -ERANGE);
  REJECT_CONFIG(width, 16385, -ERANGE);
  REJECT_CONFIG(height, 0, -ERANGE);
  REJECT_CONFIG(bit_depth_luma_minus8, 9, -ERANGE);
  REJECT_CONFIG(log2_poc_minus4, 13, -ERANGE);
  REJECT_CONFIG(buffering_minus1, 16, -ERANGE);
  REJECT_CONFIG(reorder_pics, 4, -EINVAL);
  REJECT_CONFIG(diff_cb, 4, -EINVAL);
  REJECT_CONFIG(min_cb_minus3, 4, -EINVAL);
  REJECT_CONFIG(diff_tb, 4, -EINVAL);
  REJECT_CONFIG(depth_inter, 9, -ERANGE);
  REJECT_CONFIG(extension, true, -ENOTSUP);
  REJECT_CONFIG(trailing_stop, false, -EINVAL);
  REJECT_CONFIG(bad_reserved, true, -EINVAL);

  default_sps(&config);
  config.pcm = true;
  config.pcm_luma_minus1 = 7;
  config.pcm_chroma_minus1 = 7;
  config.pcm_min_minus3 = 0;
  config.pcm_diff = 3;
  config.pcm_loop_filter = true;
  size = build_sps(nal, &config);
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == 0 &&
         sps.pcm_enabled && sps.pcm_sample_bit_depth_luma_minus1 == 7 &&
         sps.pcm_sample_bit_depth_chroma_minus1 == 7 &&
         sps.log2_min_pcm_luma_coding_block_size_minus3 == 0 &&
         sps.log2_diff_max_min_pcm_luma_coding_block_size == 3 &&
         sps.pcm_loop_filter_disabled);
  default_sps(&config);
  config.pcm = true;
  config.pcm_luma_minus1 = 7;
  config.pcm_chroma_minus1 = 7;
  config.min_cb_minus3 = 2;
  config.diff_cb = 1;
  config.pcm_min_minus3 = 0;
  config.pcm_diff = 2;
  size = build_sps(nal, &config);
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == -EINVAL);

  default_sps(&config);
  config.long_term = true;
  config.lt_count = 2;
  config.lt_lsb[0] = 1;
  config.lt_used[0] = true;
  config.lt_lsb[1] = 9;
  config.lt_used[1] = false;
  size = build_sps(nal, &config);
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == 0);
  assert(sps.long_term_ref_pics_present &&
         sps.num_long_term_ref_pics_sps == 2 &&
         sps.lt_ref_pic_poc_lsb_sps[0] == 1 &&
         sps.used_by_curr_pic_lt_sps_flag[0] &&
         sps.lt_ref_pic_poc_lsb_sps[1] == 9 &&
         !sps.used_by_curr_pic_lt_sps_flag[1]);

  default_sps(&config);
  config.long_term = true;
  config.lt_count = 33;
  size = build_sps(nal, &config);
  sps = sentinel;
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == -ERANGE);
  assert(memcmp(&sps, &sentinel, sizeof(sps)) == 0);

  default_sps(&config);
  config.short_term_rps = 2;
  config.rps_predict = true;
  config.rps_delta_sign = true;
  config.rps_abs_delta_minus1 = 1;
  config.rps_used_mask = 7;
  size = build_sps(nal, &config);
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == 0);
  assert(sps.short_term_ref_pic_set[1].num_negative_pics == 3 &&
         sps.short_term_ref_pic_set[1].num_positive_pics == 0 &&
         sps.short_term_ref_pic_set[1].delta_poc_s0[0] == -1 &&
         sps.short_term_ref_pic_set[1].delta_poc_s0[1] == -2 &&
         sps.short_term_ref_pic_set[1].delta_poc_s0[2] == -3 &&
         sps.short_term_ref_pic_set[1].used_by_curr_pic_s0[0] &&
         sps.short_term_ref_pic_set[1].used_by_curr_pic_s0[1] &&
         sps.short_term_ref_pic_set[1].used_by_curr_pic_s0[2]);

  default_sps(&config);
  config.short_term_rps = 2;
  config.rps_predict = true;
  config.rps_abs_delta_minus1 = 1;
  config.rps_used_mask = 5;
  size = build_sps(nal, &config);
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == 0);
  assert(sps.short_term_ref_pic_set[1].num_negative_pics == 0 &&
         sps.short_term_ref_pic_set[1].num_positive_pics == 2 &&
         sps.short_term_ref_pic_set[1].delta_poc_s1[0] == 1 &&
         sps.short_term_ref_pic_set[1].delta_poc_s1[1] == 2 &&
         sps.short_term_ref_pic_set[1].used_by_curr_pic_s1[0] &&
         sps.short_term_ref_pic_set[1].used_by_curr_pic_s1[1]);

  default_sps(&config);
  config.short_term_rps = 2;
  config.rps_predict = true;
  config.rps_abs_delta_minus1 = 32768;
  size = build_sps(nal, &config);
  sps = sentinel;
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == -ERANGE);
  assert(memcmp(&sps, &sentinel, sizeof(sps)) == 0);

  default_sps(&config);
  config.short_term_rps = 1;
  size = build_sps(nal, &config);
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == 0);
  assert(sps.num_short_term_ref_pic_sets == 1 &&
         sps.short_term_ref_pic_set[0].num_negative_pics == 1 &&
         sps.short_term_ref_pic_set[0].num_positive_pics == 1 &&
         sps.short_term_ref_pic_set[0].delta_poc_s0[0] == -1 &&
         sps.short_term_ref_pic_set[0].delta_poc_s1[0] == 1 &&
         sps.short_term_ref_pic_set[0].used_by_curr_pic_s0[0] &&
         sps.short_term_ref_pic_set[0].used_by_curr_pic_s1[0]);

  default_sps(&config);
  config.vui = true;
  size = build_sps(nal, &config);
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == 0);
  assert(sps.vui_parameters_present && !sps.timing_info_present &&
         !sps.hrd_parameters_present && !sps.bitstream_restriction);

  default_sps(&config);
  config.conformance = true;
  config.crop[0] = 64;
  size = build_sps(nal, &config);
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == -EINVAL);
  default_sps(&config);
  config.scaling_enabled = true;
  config.scaling_present = true;
  config.scaling_explicit = true;
  size = build_sps(nal, &config);
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == 0);
  assert(sps.scaling_list_enabled && sps.scaling_list_data_present &&
         sps.scaling_list.list4x4[0][0] == 8 &&
         sps.scaling_list.list8x8[0][1] == 16 &&
         sps.scaling_list.list8x8[0][10] == 17 &&
         sps.scaling_list.list16x16[5][63] == 91 &&
         sps.scaling_list.dc16[0] == 16 && sps.scaling_list.dc32[1] == 16);
  default_sps(&config);
  config.scaling_enabled = true;
  config.scaling_present = false;
  size = build_sps(nal, &config);
  assert(bcm2711_rpivid_hevc_sps_parse(nal, size, &sps) == 0);

  return 0;
}
