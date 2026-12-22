/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_pps.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Strict baseline PPS parser following ITU-T H.265 7.3.2.3.1 and 7.4.3.2.
 * Explicit syntax outside the current subset is rejected without publishing.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_hevc_pps.h"

struct rpivid_pps_reader_s
{
  const uint8_t *data;
  size_t size;
  size_t position;
  uint8_t current;
  uint8_t bits_left;
  uint8_t zero_run;
};

static int rpivid_pps_byte(struct rpivid_pps_reader_s *reader, uint8_t *byte)
{
  while (reader->position < reader->size)
    {
      uint8_t value = reader->data[reader->position++];

      if (reader->zero_run >= 2 && value == 3u)
        {
          reader->zero_run = 0;
          continue;
        }
      reader->zero_run = value == 0 ? reader->zero_run + 1u : 0;
      *byte = value;
      return 0;
    }
  return -ENODATA;
}

static int rpivid_pps_bit(struct rpivid_pps_reader_s *reader, bool *value)
{
  if (reader->bits_left == 0)
    {
      int ret = rpivid_pps_byte(reader, &reader->current);

      if (ret < 0)
        {
          return ret;
        }
      reader->bits_left = 8;
    }
  reader->bits_left--;
  *value = ((reader->current >> reader->bits_left) & 1u) != 0;
  return 0;
}

static int rpivid_pps_bits(struct rpivid_pps_reader_s *reader,
                           unsigned int count, uint64_t *value)
{
  uint64_t result = 0;
  unsigned int index;

  if (count > 64)
    {
      return -EINVAL;
    }
  for (index = 0; index < count; index++)
    {
      bool bit;
      int ret = rpivid_pps_bit(reader, &bit);

      if (ret < 0)
        {
          return ret;
        }
      result = (result << 1) | (uint64_t)bit;
    }
  *value = result;
  return 0;
}

static int rpivid_pps_ue(struct rpivid_pps_reader_s *reader, uint32_t *value)
{
  unsigned int leading = 0;
  uint64_t suffix = 0;
  uint64_t result;
  bool bit;
  int ret;

  for (;;)
    {
      ret = rpivid_pps_bit(reader, &bit);
      if (ret < 0)
        {
          return ret;
        }
      if (bit)
        {
          break;
        }
      leading++;
      if (leading > 31)
        {
          return -EOVERFLOW;
        }
    }
  if (leading != 0)
    {
      ret = rpivid_pps_bits(reader, leading, &suffix);
      if (ret < 0)
        {
          return ret;
        }
    }
  result = ((UINT64_C(1) << leading) - 1u) + suffix;
  if (result > UINT32_MAX)
    {
      return -EOVERFLOW;
    }
  *value = (uint32_t)result;
  return 0;
}

static int rpivid_pps_se(struct rpivid_pps_reader_s *reader, int32_t *value)
{
  uint32_t code;
  int ret = rpivid_pps_ue(reader, &code);

  if (ret < 0)
    {
      return ret;
    }
  if ((code & 1u) != 0)
    {
      *value = (int32_t)((code + 1u) / 2u);
    }
  else
    {
      *value = -(int32_t)(code / 2u);
    }
  return 0;
}

static int rpivid_pps_trailing_bits(struct rpivid_pps_reader_s *reader)
{
  bool bit;
  int ret = rpivid_pps_bit(reader, &bit);

  if (ret < 0)
    {
      return ret;
    }
  if (!bit)
    {
      return -EINVAL;
    }
  while (reader->bits_left != 0)
    {
      ret = rpivid_pps_bit(reader, &bit);
      if (ret < 0)
        {
          return ret;
        }
      if (bit)
        {
          return -EINVAL;
        }
    }
  return reader->position == reader->size ? 0 : -EINVAL;
}

static int rpivid_pps_expand_tiles(
  struct rpivid_pps_reader_s *reader,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  struct bcm2711_rpivid_hevc_pps_s *pps)
{
  uint32_t pic_width_ctbs;
  uint32_t pic_height_ctbs;
  uint32_t remaining;
  uint32_t ue;
  unsigned int columns;
  unsigned int rows;
  unsigned int index;
  int ret;

  if (sps->log2_ctb_size < 3 || sps->log2_ctb_size > 6)
    {
      return -EINVAL;
    }
  pic_width_ctbs = (sps->width + ((1u << sps->log2_ctb_size) - 1u)) >>
                   sps->log2_ctb_size;
  pic_height_ctbs = (sps->height + ((1u << sps->log2_ctb_size) - 1u)) >>
                    sps->log2_ctb_size;
  pps->num_tile_columns_minus1 = 0;
  pps->num_tile_rows_minus1 = 0;
  pps->uniform_spacing = true;
  pps->tile_column_width[0] = (uint16_t)pic_width_ctbs;
  pps->tile_row_height[0] = (uint16_t)pic_height_ctbs;
  if (!pps->tiles_enabled)
    {
      return 0;
    }

  ret = rpivid_pps_ue(reader, &ue);
  if (ret == 0 && (ue >= BCM2711_RPIVID_HEVC_PPS_MAX_TILES ||
                   ue >= pic_width_ctbs))
    {
      ret = ue >= pic_width_ctbs ? -EINVAL : -ENOTSUP;
    }
  if (ret < 0)
    {
      return ret;
    }
  pps->num_tile_columns_minus1 = (uint8_t)ue;
  ret = rpivid_pps_ue(reader, &ue);
  if (ret == 0 && (ue >= BCM2711_RPIVID_HEVC_PPS_MAX_TILES ||
                   ue >= pic_height_ctbs))
    {
      ret = ue >= pic_height_ctbs ? -EINVAL : -ENOTSUP;
    }
  if (ret < 0)
    {
      return ret;
    }
  pps->num_tile_rows_minus1 = (uint8_t)ue;
  ret = rpivid_pps_bit(reader, &pps->uniform_spacing);
  if (ret < 0)
    {
      return ret;
    }
  columns = pps->num_tile_columns_minus1 + 1u;
  rows = pps->num_tile_rows_minus1 + 1u;

  if (pps->uniform_spacing)
    {
      uint32_t previous = 0;

      for (index = 0; index < columns; index++)
        {
          uint32_t boundary = ((index + 1u) * pic_width_ctbs) / columns;

          pps->tile_column_width[index] = (uint16_t)(boundary - previous);
          previous = boundary;
        }
      previous = 0;
      for (index = 0; index < rows; index++)
        {
          uint32_t boundary = ((index + 1u) * pic_height_ctbs) / rows;

          pps->tile_row_height[index] = (uint16_t)(boundary - previous);
          previous = boundary;
        }
    }
  else
    {
      remaining = pic_width_ctbs;
      for (index = 0; index + 1u < columns; index++)
        {
          ret = rpivid_pps_ue(reader, &ue);
          if (ret < 0)
            {
              return ret;
            }
          if (ue + 1u >= remaining)
            {
              return -EINVAL;
            }
          pps->tile_column_width[index] = (uint16_t)(ue + 1u);
          remaining -= ue + 1u;
        }
      pps->tile_column_width[columns - 1u] = (uint16_t)remaining;

      remaining = pic_height_ctbs;
      for (index = 0; index + 1u < rows; index++)
        {
          ret = rpivid_pps_ue(reader, &ue);
          if (ret < 0)
            {
              return ret;
            }
          if (ue + 1u >= remaining)
            {
              return -EINVAL;
            }
          pps->tile_row_height[index] = (uint16_t)(ue + 1u);
          remaining -= ue + 1u;
        }
      pps->tile_row_height[rows - 1u] = (uint16_t)remaining;
    }
  return rpivid_pps_bit(reader, &pps->loop_filter_across_tiles_enabled);
}

static const uint8_t g_pps_scaling_intra[64] = {
  16,16,16,16,16,16,16,16, 16,16,17,16,17,16,17,18,
  17,18,18,17,18,21,19,20, 21,20,19,21,24,22,22,24,
  24,22,22,24,25,25,27,30, 27,25,25,29,31,35,35,31,
  29,36,41,44,41,36,47,54, 54,47,65,70,65,88,88,115
};

static const uint8_t g_pps_scaling_inter[64] = {
  16,16,16,16,16,16,16,16, 16,16,17,17,17,17,17,18,
  18,18,18,18,18,20,20,20, 20,20,20,20,24,24,24,24,
  24,24,24,24,25,25,25,25, 25,25,25,28,28,28,28,28,
  28,33,33,33,33,33,41,41, 41,41,54,54,54,71,71,91
};

static int rpivid_pps_scaling_list(
  struct rpivid_pps_reader_s *reader,
  struct bcm2711_rpivid_hevc_scaling_list_s *list)
{
  for (uint32_t size = 0; size < 4u; size++)
    {
      uint32_t count = size == 3u ? 2u : 6u;
      uint32_t coefficients = size == 0u ? 16u : 64u;

      for (uint32_t matrix = 0; matrix < count; matrix++)
        {
          uint8_t *dst;
          uint8_t *dc;
          bool explicit_list;
          uint32_t ue;
          int ret;

          if (size == 0u) dst = list->list4x4[matrix], dc = NULL;
          else if (size == 1u) dst = list->list8x8[matrix], dc = NULL;
          else if (size == 2u) dst = list->list16x16[matrix],
            dc = &list->dc16[matrix];
          else dst = list->list32x32[matrix], dc = &list->dc32[matrix];
          ret = rpivid_pps_bit(reader, &explicit_list);
          if (ret < 0) return ret;
          if (!explicit_list)
            {
              ret = rpivid_pps_ue(reader, &ue);
              if (ret < 0) return ret;
              if (ue > matrix) return -ERANGE;
              if (ue == 0u)
                {
                  const uint8_t *def = size == 0u ? NULL :
                    ((size == 3u ? matrix == 0u : matrix < 3u) ?
                     g_pps_scaling_intra : g_pps_scaling_inter);
                  if (size == 0u) memset(dst, 16, coefficients);
                  else memcpy(dst, def, coefficients);
                  if (dc != NULL) *dc = 16;
                }
              else
                {
                  uint8_t *source;
                  if (size == 0u) source = list->list4x4[matrix - ue];
                  else if (size == 1u) source = list->list8x8[matrix - ue];
                  else if (size == 2u) source = list->list16x16[matrix - ue];
                  else source = list->list32x32[matrix - ue];
                  memcpy(dst, source, coefficients);
                  if (dc != NULL) *dc = size == 2u ?
                    list->dc16[matrix - ue] : list->dc32[matrix - ue];
                }
            }
          else
            {
              int32_t se;
              int32_t next = 8;

              if (dc != NULL)
                {
                  ret = rpivid_pps_se(reader, &se);
                  if (ret < 0) return ret;
                  if (se < -7 || se > 247) return -ERANGE;
                  next = se + 8;
                  *dc = (uint8_t)next;
                }
              for (uint32_t index = 0; index < coefficients; index++)
                {
                  ret = rpivid_pps_se(reader, &se);
                  if (ret < 0) return ret;
                  if (se < -128 || se > 127) return -ERANGE;
                  next = (next + se + 256) & 255;
                  dst[index] = (uint8_t)next;
                }
            }
        }
    }
  return 0;
}

static int rpivid_pps_parse_rbsp(const uint8_t *rbsp, size_t size,
                                 const struct bcm2711_rpivid_hevc_sps_s *sps,
                                 struct bcm2711_rpivid_hevc_pps_s *pps)
{
  struct rpivid_pps_reader_s reader;
  uint64_t bits;
  uint32_t ue;
  int32_t se;
  int ret;

  memset(&reader, 0, sizeof(reader));
  reader.data = rbsp;
  reader.size = size;

  ret = rpivid_pps_ue(&reader, &ue);
  if (ret == 0 && ue > 63)
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  pps->pps_id = (uint8_t)ue;
  ret = rpivid_pps_ue(&reader, &ue);
  if (ret == 0 && ue > 15)
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  if (ue != sps->sps_id)
    {
      return -EINVAL;
    }
  pps->sps_id = (uint8_t)ue;

  ret = rpivid_pps_bit(&reader, &pps->dependent_slice_segments_enabled);
  if (ret == 0)
    {
      ret = rpivid_pps_bit(&reader, &pps->output_flag_present);
    }
  if (ret == 0)
    {
      ret = rpivid_pps_bits(&reader, 3, &bits);
      if (ret == 0)
        {
          pps->num_extra_slice_header_bits = (uint8_t)bits;
        }
    }
  if (ret < 0)
    {
      return ret;
    }
  ret = rpivid_pps_bit(&reader, &pps->sign_data_hiding_enabled);
  if (ret == 0)
    {
      ret = rpivid_pps_bit(&reader, &pps->cabac_init_present);
    }
  if (ret < 0)
    {
      return ret;
    }

  ret = rpivid_pps_ue(&reader, &ue);
  if (ret == 0 && ue > 14)
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  pps->num_ref_idx_l0_default_active_minus1 = (uint8_t)ue;
  ret = rpivid_pps_ue(&reader, &ue);
  if (ret == 0 && ue > 14)
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  pps->num_ref_idx_l1_default_active_minus1 = (uint8_t)ue;

  ret = rpivid_pps_se(&reader, &se);
  if (ret == 0 && (se > 25 ||
                   se < -(26 + 6 * (int32_t)sps->bit_depth_luma_minus8)))
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  pps->init_qp_minus26 = (int8_t)se;
  ret = rpivid_pps_bit(&reader, &pps->constrained_intra_pred);
  if (ret == 0)
    {
      ret = rpivid_pps_bit(&reader, &pps->transform_skip_enabled);
    }
  if (ret == 0)
    {
      ret = rpivid_pps_bit(&reader, &pps->cu_qp_delta_enabled);
    }
  if (ret < 0)
    {
      return ret;
    }
  if (pps->cu_qp_delta_enabled)
    {
      ret = rpivid_pps_ue(&reader, &ue);
      if (ret == 0 &&
          ue > sps->log2_diff_max_min_luma_coding_block_size)
        {
          ret = -EINVAL;
        }
      if (ret < 0)
        {
          return ret;
        }
      pps->diff_cu_qp_delta_depth = (uint8_t)ue;
    }

  ret = rpivid_pps_se(&reader, &se);
  if (ret == 0 && (se < -12 || se > 12))
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  pps->cb_qp_offset = (int8_t)se;
  ret = rpivid_pps_se(&reader, &se);
  if (ret == 0 && (se < -12 || se > 12))
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  pps->cr_qp_offset = (int8_t)se;
  ret = rpivid_pps_bit(&reader, &pps->slice_chroma_qp_offsets_present);
  if (ret == 0)
    {
      ret = rpivid_pps_bit(&reader, &pps->weighted_pred);
    }
  if (ret == 0)
    {
      ret = rpivid_pps_bit(&reader, &pps->weighted_bipred);
    }
  if (ret == 0)
    {
      ret = rpivid_pps_bit(&reader, &pps->transquant_bypass_enabled);
    }
  if (ret == 0)
    {
      ret = rpivid_pps_bit(&reader, &pps->tiles_enabled);
    }
  if (ret == 0)
    {
      ret = rpivid_pps_bit(&reader, &pps->entropy_coding_sync_enabled);
    }
  if (ret < 0)
    {
      return ret;
    }
  ret = rpivid_pps_expand_tiles(&reader, sps, pps);
  if (ret < 0)
    {
      return ret;
    }

  ret = rpivid_pps_bit(&reader,
                       &pps->loop_filter_across_slices_enabled);
  if (ret == 0)
    {
      ret = rpivid_pps_bit(&reader,
                           &pps->deblocking_filter_control_present);
    }
  if (ret < 0)
    {
      return ret;
    }
  if (pps->deblocking_filter_control_present)
    {
      ret = rpivid_pps_bit(&reader,
                           &pps->deblocking_filter_override_enabled);
      if (ret == 0)
        {
          ret = rpivid_pps_bit(&reader, &pps->deblocking_filter_disabled);
        }
      if (ret < 0)
        {
          return ret;
        }
      if (!pps->deblocking_filter_disabled)
        {
          ret = rpivid_pps_se(&reader, &se);
          if (ret == 0 && (se < -6 || se > 6))
            {
              ret = -ERANGE;
            }
          if (ret < 0)
            {
              return ret;
            }
          pps->beta_offset_div2 = (int8_t)se;
          ret = rpivid_pps_se(&reader, &se);
          if (ret == 0 && (se < -6 || se > 6))
            {
              ret = -ERANGE;
            }
          if (ret < 0)
            {
              return ret;
            }
          pps->tc_offset_div2 = (int8_t)se;
        }
    }

  ret = rpivid_pps_bit(&reader, &pps->scaling_list_data_present);
  if (ret == 0 && pps->scaling_list_data_present)
    {
      if (!sps->scaling_list_enabled)
        {
          return -EINVAL;
        }
      ret = rpivid_pps_scaling_list(&reader, &pps->scaling_list);
    }
  else if (ret == 0 && sps->scaling_list_enabled)
    {
      pps->scaling_list = sps->scaling_list;
    }
  if (ret == 0)
    {
      ret = rpivid_pps_bit(&reader, &pps->lists_modification_present);
    }
  if (ret < 0)
    {
      return ret;
    }
  ret = rpivid_pps_ue(&reader, &ue);
  if (ret == 0 && ue > sps->log2_ctb_size - 2u)
    {
      ret = -EINVAL;
    }
  if (ret < 0)
    {
      return ret;
    }
  pps->log2_parallel_merge_level_minus2 = (uint8_t)ue;
  ret = rpivid_pps_bit(&reader,
                       &pps->slice_segment_header_extension_present);
  if (ret == 0)
    {
      ret = rpivid_pps_bit(&reader, &pps->extension_present);
    }
  if (ret == 0 && pps->extension_present)
    {
      return -ENOTSUP;
    }
  if (ret < 0)
    {
      return ret;
    }
  return rpivid_pps_trailing_bits(&reader);
}

int bcm2711_rpivid_hevc_pps_parse(
  const uint8_t *nal, size_t nal_size,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  struct bcm2711_rpivid_hevc_pps_s *pps)
{
  struct bcm2711_rpivid_hevc_pps_s local;
  uint8_t temporal_id_plus1;
  int ret;

  if (nal == NULL || sps == NULL || pps == NULL || nal_size < 3 ||
      nal_size > BCM2711_RPIVID_HEVC_SPS_MAX_INPUT)
    {
      return -EINVAL;
    }
  if ((nal[0] & 0x80u) != 0)
    {
      return -EINVAL;
    }
  temporal_id_plus1 = nal[1] & 7u;
  if (temporal_id_plus1 == 0 || ((nal[0] >> 1) & 0x3fu) !=
      BCM2711_RPIVID_HEVC_NAL_PPS)
    {
      return temporal_id_plus1 == 0 ? -EINVAL : -ENOENT;
    }

  memset(&local, 0, sizeof(local));
  ret = rpivid_pps_parse_rbsp(nal + 2, nal_size - 2, sps, &local);
  if (ret == -ENODATA)
    {
      ret = -EINVAL;
    }
  if (ret < 0)
    {
      return ret;
    }
  *pps = local;
  return 0;
}
