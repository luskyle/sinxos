/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_pps.h"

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

struct pps_config_s
{
  uint32_t pps_id;
  uint32_t sps_id;
  bool dependent;
  bool output_flag;
  uint32_t extra_bits;
  bool sign_data_hiding;
  bool cabac_init;
  uint32_t l0_refs;
  uint32_t l1_refs;
  int32_t init_qp_minus26;
  bool constrained_intra;
  bool transform_skip;
  bool cu_qp_delta;
  uint32_t qp_delta_depth;
  int32_t cb_qp_offset;
  int32_t cr_qp_offset;
  bool chroma_qp_offsets;
  bool weighted_pred;
  bool weighted_bipred;
  bool transquant;
  bool tiles;
  bool wpp;
  uint32_t tile_cols_minus1;
  uint32_t tile_rows_minus1;
  bool uniform_tiles;
  uint32_t first_col_minus1;
  uint32_t first_row_minus1;
  bool loop_filter_tiles;
  bool loop_filter_slices;
  bool deblock_control;
  bool deblock_override;
  bool deblock_disabled;
  int32_t beta;
  int32_t tc;
  bool scaling_present;
  bool lists_modification;
  uint32_t merge_minus2;
  bool slice_extension;
  bool pps_extension;
  bool trailing_stop;
};

static void writer_bits(struct bit_writer_s *writer, unsigned int count,
                        uint32_t value)
{
  unsigned int index;

  for (index = 0; index < count; index++)
    {
      size_t position = writer->bits++;
      unsigned int bit = count - 1u - index;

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

static void writer_se(struct bit_writer_s *writer, int32_t value)
{
  uint32_t code = value > 0 ? (uint32_t)(value * 2 - 1) :
                  (uint32_t)(-value * 2);

  writer_ue(writer, code);
}

static void default_pps(struct pps_config_s *config)
{
  memset(config, 0, sizeof(*config));
  config->extra_bits = 2;
  config->sign_data_hiding = true;
  config->cabac_init = true;
  config->l0_refs = 3;
  config->init_qp_minus26 = -3;
  config->cu_qp_delta = true;
  config->qp_delta_depth = 1;
  config->cb_qp_offset = -2;
  config->cr_qp_offset = 3;
  config->chroma_qp_offsets = true;
  config->weighted_pred = true;
  config->transquant = true;
  config->wpp = true;
  config->loop_filter_tiles = true;
  config->loop_filter_slices = true;
  config->deblock_control = true;
  config->deblock_override = true;
  config->beta = -2;
  config->tc = 3;
  config->lists_modification = true;
  config->merge_minus2 = 1;
  config->trailing_stop = true;
}

static size_t build_pps(uint8_t *nal, const struct pps_config_s *config)
{
  struct bit_writer_s writer;
  uint8_t zeros = 0;
  size_t rbsp_bytes;
  size_t index;
  size_t out = 2;

  memset(&writer, 0, sizeof(writer));
  writer_ue(&writer, config->pps_id);
  writer_ue(&writer, config->sps_id);
  writer_bit(&writer, config->dependent);
  writer_bit(&writer, config->output_flag);
  writer_bits(&writer, 3, config->extra_bits);
  writer_bit(&writer, config->sign_data_hiding);
  writer_bit(&writer, config->cabac_init);
  writer_ue(&writer, config->l0_refs);
  writer_ue(&writer, config->l1_refs);
  writer_se(&writer, config->init_qp_minus26);
  writer_bit(&writer, config->constrained_intra);
  writer_bit(&writer, config->transform_skip);
  writer_bit(&writer, config->cu_qp_delta);
  if (config->cu_qp_delta)
    {
      writer_ue(&writer, config->qp_delta_depth);
    }
  writer_se(&writer, config->cb_qp_offset);
  writer_se(&writer, config->cr_qp_offset);
  writer_bit(&writer, config->chroma_qp_offsets);
  writer_bit(&writer, config->weighted_pred);
  writer_bit(&writer, config->weighted_bipred);
  writer_bit(&writer, config->transquant);
  writer_bit(&writer, config->tiles);
  writer_bit(&writer, config->wpp);
  if (config->tiles)
    {
      writer_ue(&writer, config->tile_cols_minus1);
      writer_ue(&writer, config->tile_rows_minus1);
      writer_bit(&writer, config->uniform_tiles);
      if (!config->uniform_tiles)
        {
          for (index = 0; index < config->tile_cols_minus1; index++)
            {
              writer_ue(&writer, config->first_col_minus1);
            }
          for (index = 0; index < config->tile_rows_minus1; index++)
            {
              writer_ue(&writer, config->first_row_minus1);
            }
        }
      writer_bit(&writer, config->loop_filter_tiles);
    }
  writer_bit(&writer, config->loop_filter_slices);
  writer_bit(&writer, config->deblock_control);
  if (config->deblock_control)
    {
      writer_bit(&writer, config->deblock_override);
      writer_bit(&writer, config->deblock_disabled);
      if (!config->deblock_disabled)
        {
          writer_se(&writer, config->beta);
          writer_se(&writer, config->tc);
        }
    }
  writer_bit(&writer, config->scaling_present);
  if (config->scaling_present)
    {
      for (uint32_t size = 0; size < 4u; size++)
        {
          uint32_t count = size == 3u ? 2u : 6u;

          for (uint32_t matrix = 0; matrix < count; matrix++)
            {
              writer_bit(&writer, false);
              writer_ue(&writer, 0u);
            }
        }
    }
  writer_bit(&writer, config->lists_modification);
  writer_ue(&writer, config->merge_minus2);
  writer_bit(&writer, config->slice_extension);
  writer_bit(&writer, config->pps_extension);
  writer_bit(&writer, config->trailing_stop);
  while (writer.bits % 8u != 0)
    {
      writer_bit(&writer, false);
    }
  rbsp_bytes = writer.bits / 8u;

  nal[0] = 0x44;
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
  struct bcm2711_rpivid_hevc_sps_s base_sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_pps_s sentinel;
  struct pps_config_s config;
  uint8_t nal[256];
  size_t size;

  memset(&sps, 0, sizeof(sps));
  assert(bcm2711_rpivid_hevc_sps_parse(g_golden_sps,
                                       sizeof(g_golden_sps), &sps) == 0);
  base_sps = sps;
  assert(bcm2711_rpivid_hevc_pps_parse(NULL, 3, &sps, &pps) == -EINVAL);
  assert(bcm2711_rpivid_hevc_pps_parse(g_golden_sps, sizeof(g_golden_sps),
                                       &sps, &pps) == -ENOENT);
  assert(bcm2711_rpivid_hevc_pps_parse(g_golden_sps, sizeof(g_golden_sps),
                                       NULL, &pps) == -EINVAL);

  default_pps(&config);
  size = build_pps(nal, &config);
  assert(bcm2711_rpivid_hevc_pps_parse(nal, size, &sps, &pps) == 0);
  assert(pps.pps_id == 0 && pps.sps_id == 0 &&
         !pps.dependent_slice_segments_enabled && !pps.output_flag_present &&
         pps.num_extra_slice_header_bits == 2 &&
         pps.sign_data_hiding_enabled && pps.cabac_init_present &&
         pps.num_ref_idx_l0_default_active_minus1 == 3 &&
         pps.num_ref_idx_l1_default_active_minus1 == 0 &&
         pps.init_qp_minus26 == -3 && !pps.constrained_intra_pred &&
         !pps.transform_skip_enabled && pps.cu_qp_delta_enabled &&
         pps.diff_cu_qp_delta_depth == 1 && pps.cb_qp_offset == -2 &&
         pps.cr_qp_offset == 3 && pps.slice_chroma_qp_offsets_present &&
         pps.weighted_pred && !pps.weighted_bipred &&
         pps.transquant_bypass_enabled && !pps.tiles_enabled &&
         pps.entropy_coding_sync_enabled &&
         pps.tile_column_width[0] == 1 && pps.tile_row_height[0] == 1 &&
         pps.loop_filter_across_slices_enabled &&
         pps.deblocking_filter_control_present &&
         pps.deblocking_filter_override_enabled &&
         !pps.deblocking_filter_disabled && pps.beta_offset_div2 == -2 &&
         pps.tc_offset_div2 == 3 && !pps.scaling_list_data_present &&
         pps.lists_modification_present &&
         pps.log2_parallel_merge_level_minus2 == 1 &&
         !pps.slice_segment_header_extension_present &&
         !pps.extension_present);

  sps = base_sps;
  sps.scaling_list_enabled = true;
  default_pps(&config);
  config.sps_id = sps.sps_id;
  config.scaling_present = true;
  size = build_pps(nal, &config);
  assert(bcm2711_rpivid_hevc_pps_parse(nal, size, &sps, &pps) == 0);
  assert(pps.scaling_list_data_present &&
         pps.scaling_list.list4x4[0][0] == 16 &&
         pps.scaling_list.list8x8[0][10] == 17 &&
         pps.scaling_list.list16x16[5][63] == 91 &&
         pps.scaling_list.dc16[5] == 16 && pps.scaling_list.dc32[0] == 16);
  sps = base_sps;

  sps.sps_id = 2;
  sps.width = 256;
  sps.height = 128;
  default_pps(&config);
  config.sps_id = 2;
  config.tiles = true;
  config.tile_cols_minus1 = 1;
  config.tile_rows_minus1 = 1;
  config.uniform_tiles = false;
  config.first_col_minus1 = 0;
  config.first_row_minus1 = 0;
  size = build_pps(nal, &config);
  assert(bcm2711_rpivid_hevc_pps_parse(nal, size, &sps, &pps) == 0);
  assert(pps.tiles_enabled && pps.num_tile_columns_minus1 == 1 &&
         pps.num_tile_rows_minus1 == 1 && !pps.uniform_spacing &&
         pps.tile_column_width[0] == 1 && pps.tile_column_width[1] == 3 &&
         pps.tile_row_height[0] == 1 && pps.tile_row_height[1] == 1 &&
         pps.loop_filter_across_tiles_enabled);

  sps.height = 192;
  config.uniform_tiles = true;
  config.tile_cols_minus1 = 1;
  config.tile_rows_minus1 = 2;
  size = build_pps(nal, &config);
  assert(bcm2711_rpivid_hevc_pps_parse(nal, size, &sps, &pps) == 0);
  assert(pps.uniform_spacing && pps.tile_column_width[0] == 2 &&
         pps.tile_column_width[1] == 2 && pps.tile_row_height[0] == 1 &&
         pps.tile_row_height[1] == 1 && pps.tile_row_height[2] == 1);

  sps.width = 2u * 64u;
  sps.height = 64;
  memset(&sentinel, 0xa5, sizeof(sentinel));

#define REJECT_PPS(statement, error)                                          \
  do                                                                          \
    {                                                                         \
      default_pps(&config);                                                   \
      config.sps_id = sps.sps_id;                                             \
      statement;                                                              \
      size = build_pps(nal, &config);                                         \
      pps = sentinel;                                                         \
      assert(bcm2711_rpivid_hevc_pps_parse(nal, size, &sps, &pps) == (error));\
      assert(memcmp(&pps, &sentinel, sizeof(pps)) == 0);                      \
    }                                                                         \
  while (0)

  REJECT_PPS(config.sps_id = 1, -EINVAL);
  REJECT_PPS(config.l0_refs = 15, -ERANGE);
  REJECT_PPS(config.init_qp_minus26 = -27, -ERANGE);
  REJECT_PPS(config.qp_delta_depth = 4, -EINVAL);
  REJECT_PPS(config.cb_qp_offset = 13, -ERANGE);
  REJECT_PPS(config.cr_qp_offset = -13, -ERANGE);
  REJECT_PPS(config.beta = 7, -ERANGE);
  REJECT_PPS(config.tc = -7, -ERANGE);
  REJECT_PPS(config.merge_minus2 = 5, -EINVAL);
  REJECT_PPS(config.scaling_present = true, -EINVAL);
  REJECT_PPS(config.pps_extension = true, -ENOTSUP);
  REJECT_PPS(config.trailing_stop = false, -EINVAL);
  REJECT_PPS(config.tiles = true; config.tile_cols_minus1 = 1;
             config.tile_rows_minus1 = 0; config.first_col_minus1 = 1,
             -EINVAL);

  sps.width = 17u * 64u;
  default_pps(&config);
  config.sps_id = sps.sps_id;
  config.tiles = true;
  config.tile_cols_minus1 = 16;
  config.tile_rows_minus1 = 0;
  config.uniform_tiles = true;
  size = build_pps(nal, &config);
  assert(bcm2711_rpivid_hevc_pps_parse(nal, size, &sps, &pps) == -ENOTSUP);

  default_pps(&config);
  config.sps_id = sps.sps_id;
  config.deblock_control = true;
  config.deblock_disabled = true;
  size = build_pps(nal, &config);
  assert(bcm2711_rpivid_hevc_pps_parse(nal, size, &sps, &pps) == 0);
  assert(pps.deblocking_filter_disabled);

  return 0;
}
