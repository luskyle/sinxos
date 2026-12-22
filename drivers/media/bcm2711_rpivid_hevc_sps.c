/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_sps.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Strict, bounded baseline SPS parser following ITU-T H.265 7.3.2.2.1,
 * 7.3.3 and 7.4.3.1. Optional syntax outside the current decoder subset is
 * rejected rather than skipped heuristically.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_hevc_sps.h"

struct rpivid_sps_reader_s
{
  const uint8_t *data;
  size_t size;
  size_t position;
  uint8_t current;
  uint8_t bits_left;
  uint8_t zero_run;
};

static int rpivid_sps_read_rps(
  struct rpivid_sps_reader_s *reader, unsigned int index,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  struct bcm2711_rpivid_hevc_st_rps_s *rps);

static int rpivid_sps_byte(struct rpivid_sps_reader_s *reader, uint8_t *byte)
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

static int rpivid_sps_bit(struct rpivid_sps_reader_s *reader, bool *value)
{
  if (reader->bits_left == 0)
    {
      int ret = rpivid_sps_byte(reader, &reader->current);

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

static int rpivid_sps_bits(struct rpivid_sps_reader_s *reader,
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
      int ret = rpivid_sps_bit(reader, &bit);

      if (ret < 0)
        {
          return ret;
        }
      result = (result << 1) | (uint64_t)bit;
    }
  *value = result;
  return 0;
}

static int rpivid_sps_zero_bits(struct rpivid_sps_reader_s *reader,
                                unsigned int count)
{
  unsigned int index;

  for (index = 0; index < count; index++)
    {
      bool bit;
      int ret = rpivid_sps_bit(reader, &bit);

      if (ret < 0)
        {
          return ret;
        }
      if (bit)
        {
          return -EINVAL;
        }
    }
  return 0;
}

static int rpivid_sps_ue(struct rpivid_sps_reader_s *reader, uint32_t *value)
{
  unsigned int leading = 0;
  uint64_t suffix = 0;
  uint64_t result;
  bool bit;
  int ret;

  for (;;)
    {
      ret = rpivid_sps_bit(reader, &bit);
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
      ret = rpivid_sps_bits(reader, leading, &suffix);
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

static int rpivid_sps_se(struct rpivid_sps_reader_s *reader, int32_t *value)
{
  uint32_t code;
  int64_t decoded;
  int ret = rpivid_sps_ue(reader, &code);

  if (ret < 0)
    {
      return ret;
    }
  decoded = (code & 1u) != 0 ? (int64_t)(code / 2u) + 1 :
                               -(int64_t)(code / 2u);
  if (decoded < INT32_MIN || decoded > INT32_MAX)
    {
      return -EOVERFLOW;
    }
  *value = (int32_t)decoded;
  return 0;
}

static bool rpivid_sps_profile_has_constraints(uint8_t profile_idc)
{
  return profile_idc == 4u || profile_idc == 5u || profile_idc == 6u ||
         profile_idc == 7u || profile_idc == 8u || profile_idc == 9u ||
         profile_idc == 10u || profile_idc == 11u || profile_idc == 13u ||
         profile_idc == 14u;
}

static bool rpivid_sps_profile_has_14bit(uint8_t profile_idc)
{
  return profile_idc == 5u || profile_idc == 9u || profile_idc == 10u ||
         profile_idc == 11u || profile_idc == 13u;
}

static bool rpivid_sps_profile_has_inbld(uint8_t profile_idc)
{
  return profile_idc <= 5u || profile_idc == 9u || profile_idc == 11u ||
         profile_idc == 12u || profile_idc == 13u;
}

static int rpivid_sps_profile_fields(struct rpivid_sps_reader_s *reader,
                                     uint8_t *profile_space, bool *tier_flag,
                                     uint8_t *profile_idc,
                                     uint32_t *compatibility,
                                     bool *progressive, bool *interlaced,
                                     bool *non_packed, bool *frame_only)
{
  uint64_t value;
  bool bit;
  unsigned int flags;
  unsigned int reserved;
  int ret;

  ret = rpivid_sps_bits(reader, 2, &value);
  if (ret < 0)
    {
      return ret;
    }
  *profile_space = (uint8_t)value;
  ret = rpivid_sps_bit(reader, tier_flag);
  if (ret == 0)
    {
      ret = rpivid_sps_bits(reader, 5, &value);
    }
  if (ret < 0)
    {
      return ret;
    }
  *profile_idc = (uint8_t)value;
  ret = rpivid_sps_bits(reader, 32, &value);
  if (ret < 0)
    {
      return ret;
    }
  *compatibility = (uint32_t)value;
  ret = rpivid_sps_bit(reader, progressive);
  if (ret == 0)
    {
      ret = rpivid_sps_bit(reader, interlaced);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(reader, non_packed);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(reader, frame_only);
    }
  if (ret < 0)
    {
      return ret;
    }

  if (rpivid_sps_profile_has_constraints(*profile_idc))
    {
      flags = rpivid_sps_profile_has_14bit(*profile_idc) ? 10u : 9u;
      reserved = rpivid_sps_profile_has_14bit(*profile_idc) ? 33u : 34u;
      ret = rpivid_sps_bits(reader, flags, &value);
    }
  else
    {
      reserved = 43u;
      ret = 0;
    }
  if (ret == 0)
    {
      ret = rpivid_sps_zero_bits(reader, reserved);
    }
  if (ret < 0)
    {
      return ret;
    }
  ret = rpivid_sps_bit(reader, &bit);
  if (ret < 0)
    {
      return ret;
    }
  if (!rpivid_sps_profile_has_inbld(*profile_idc) && bit)
    {
      return -EINVAL;
    }
  return 0;
}

static int rpivid_sps_profile_tier_level(
  struct rpivid_sps_reader_s *reader, uint8_t max_sub_layers_minus1,
  struct bcm2711_rpivid_hevc_sps_s *sps)
{
  bool sub_profile_present[6] = { false };
  bool sub_level_present[6] = { false };
  uint64_t value;
  unsigned int index;
  int ret;

  ret = rpivid_sps_profile_fields(reader, &sps->profile_space,
                                  &sps->tier_flag, &sps->profile_idc,
                                  &sps->compatibility_flags,
                                  &sps->progressive_source,
                                  &sps->interlaced_source,
                                  &sps->non_packed_constraint,
                                  &sps->frame_only_constraint);
  if (ret == 0)
    {
      ret = rpivid_sps_bits(reader, 8, &value);
    }
  if (ret < 0)
    {
      return ret;
    }
  sps->level_idc = (uint8_t)value;

  if (max_sub_layers_minus1 != 0)
    {
      for (index = 0; index < max_sub_layers_minus1; index++)
        {
          ret = rpivid_sps_bit(reader, &sub_profile_present[index]);
          if (ret == 0)
            {
              ret = rpivid_sps_bit(reader, &sub_level_present[index]);
            }
          if (ret < 0)
            {
              return ret;
            }
        }
      for (index = max_sub_layers_minus1; index < 8u; index++)
        {
          ret = rpivid_sps_zero_bits(reader, 2);
          if (ret < 0)
            {
              return ret;
            }
        }
      for (index = 0; index < max_sub_layers_minus1; index++)
        {
          if (sub_profile_present[index])
            {
              uint8_t space;
              bool tier;
              uint8_t idc;
              uint32_t compatibility;
              bool progressive;
              bool interlaced;
              bool non_packed;
              bool frame_only;

              ret = rpivid_sps_profile_fields(
                      reader, &space, &tier, &idc, &compatibility,
                      &progressive, &interlaced, &non_packed, &frame_only);
              if (ret < 0)
                {
                  return ret;
                }
            }
          if (sub_level_present[index])
            {
              ret = rpivid_sps_bits(reader, 8, &value);
              if (ret < 0)
                {
                  return ret;
                }
            }
        }
    }
  return 0;
}

static int rpivid_sps_trailing_bits(struct rpivid_sps_reader_s *reader)
{
  bool bit;
  int ret = rpivid_sps_bit(reader, &bit);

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
      ret = rpivid_sps_bit(reader, &bit);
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

static int rpivid_sps_sub_layer_hrd(struct rpivid_sps_reader_s *reader,
                                    bool sub_pic, uint32_t cpb_count)
{
  uint32_t index;
  uint32_t value;
  bool bit;
  int ret;

  for (index = 0; index < cpb_count; index++)
    {
      ret = rpivid_sps_ue(reader, &value);
      if (ret == 0)
        {
          ret = rpivid_sps_ue(reader, &value);
        }
      if (ret == 0 && sub_pic)
        {
          ret = rpivid_sps_ue(reader, &value);
        }
      if (ret == 0 && sub_pic)
        {
          ret = rpivid_sps_ue(reader, &value);
        }
      if (ret == 0)
        {
          ret = rpivid_sps_bit(reader, &bit);
        }
      if (ret < 0)
        {
          return ret;
        }
    }
  return 0;
}

static int rpivid_sps_hrd_parameters(struct rpivid_sps_reader_s *reader,
                                     bool common, uint32_t max_sub_layers_minus1)
{
  uint32_t cpb_cnt_minus1[6] = { 0 };
  uint64_t value;
  uint32_t index;
  bool nal = false;
  bool vcl = false;
  bool sub_pic = false;
  bool bit;
  int ret = 0;

  if (common)
    {
      ret = rpivid_sps_bit(reader, &nal);
      if (ret == 0)
        {
          ret = rpivid_sps_bit(reader, &vcl);
        }
      if (ret == 0 && (nal || vcl))
        {
          ret = rpivid_sps_bit(reader, &sub_pic);
        }
      if (ret < 0)
        {
          return ret;
        }
      if (nal || vcl)
        {
          if (sub_pic)
            {
              ret = rpivid_sps_bits(reader, 8, &value);
              if (ret == 0)
                {
                  ret = rpivid_sps_bits(reader, 5, &value);
                }
              if (ret == 0)
                {
                  ret = rpivid_sps_bit(reader, &bit);
                }
              if (ret == 0)
                {
                  ret = rpivid_sps_bits(reader, 5, &value);
                }
              if (ret < 0)
                {
                  return ret;
                }
            }
          ret = rpivid_sps_bits(reader, 4, &value);
          if (ret == 0)
            {
              ret = rpivid_sps_bits(reader, 4, &value);
            }
          if (ret == 0 && sub_pic)
            {
              ret = rpivid_sps_bits(reader, 4, &value);
            }
          if (ret == 0)
            {
              ret = rpivid_sps_bits(reader, 5, &value);
            }
          if (ret == 0)
            {
              ret = rpivid_sps_bits(reader, 5, &value);
            }
          if (ret == 0)
            {
              ret = rpivid_sps_bits(reader, 5, &value);
            }
          if (ret < 0)
            {
              return ret;
            }
        }
    }

  for (index = 0; index <= max_sub_layers_minus1; index++)
    {
      bool fixed_general = false;
      bool fixed_within = false;
      bool low_delay = false;

      ret = rpivid_sps_bit(reader, &fixed_general);
      if (ret == 0 && !fixed_general)
        {
          ret = rpivid_sps_bit(reader, &fixed_within);
        }
      if (ret < 0)
        {
          return ret;
        }
      if (!fixed_general && !fixed_within)
        {
          ret = rpivid_sps_bit(reader, &low_delay);
          if (ret < 0)
            {
              return ret;
            }
        }
      if (!low_delay)
        {
          ret = rpivid_sps_ue(reader, &cpb_cnt_minus1[index]);
          if (ret == 0 && cpb_cnt_minus1[index] > 31u)
            {
              ret = -ERANGE;
            }
          if (ret < 0)
            {
              return ret;
            }
        }
      if (nal)
        {
          ret = rpivid_sps_sub_layer_hrd(reader, sub_pic,
                                         cpb_cnt_minus1[index] + 1u);
        }
      if (ret == 0 && vcl)
        {
          ret = rpivid_sps_sub_layer_hrd(reader, sub_pic,
                                         cpb_cnt_minus1[index] + 1u);
        }
      if (ret < 0)
        {
          return ret;
        }
    }
  return 0;
}

static int rpivid_sps_vui_parameters(struct rpivid_sps_reader_s *reader,
                                     uint32_t max_sub_layers_minus1,
                                     struct bcm2711_rpivid_hevc_sps_s *sps)
{
  uint64_t value;
  int ret;

  ret = rpivid_sps_bit(reader, &sps->aspect_ratio_info_present);
  if (ret == 0 && sps->aspect_ratio_info_present)
    {
      ret = rpivid_sps_bits(reader, 8, &value);
      if (ret == 0)
        {
          sps->aspect_ratio_idc = (uint8_t)value;
          if (sps->aspect_ratio_idc == 255u)
            {
              ret = rpivid_sps_bits(reader, 16, &value);
              sps->sar_width = (uint16_t)value;
            }
          if (ret == 0 && sps->aspect_ratio_idc == 255u)
            {
              ret = rpivid_sps_bits(reader, 16, &value);
              sps->sar_height = (uint16_t)value;
            }
        }
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(reader, &sps->overscan_info_present);
    }
  if (ret == 0 && sps->overscan_info_present)
    {
      ret = rpivid_sps_bit(reader, &sps->overscan_appropriate);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(reader, &sps->video_signal_type_present);
    }
  if (ret == 0 && sps->video_signal_type_present)
    {
      ret = rpivid_sps_bits(reader, 3, &value);
      sps->video_format = (uint8_t)value;
      if (ret == 0)
        {
          ret = rpivid_sps_bit(reader, &sps->video_full_range);
        }
      if (ret == 0)
        {
          ret = rpivid_sps_bit(reader, &sps->colour_description_present);
        }
      if (ret == 0 && sps->colour_description_present)
        {
          ret = rpivid_sps_bits(reader, 8, &value);
          sps->colour_primaries = (uint8_t)value;
          if (ret == 0)
            {
              ret = rpivid_sps_bits(reader, 8, &value);
              sps->transfer_characteristics = (uint8_t)value;
            }
          if (ret == 0)
            {
              ret = rpivid_sps_bits(reader, 8, &value);
              sps->matrix_coeffs = (uint8_t)value;
            }
        }
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(reader, &sps->chroma_loc_info_present);
    }
  if (ret == 0 && sps->chroma_loc_info_present)
    {
      ret = rpivid_sps_ue(reader, &sps->chroma_loc_top_field);
      if (ret == 0)
        {
          ret = rpivid_sps_ue(reader, &sps->chroma_loc_bottom_field);
        }
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(reader, &sps->neutral_chroma_indication);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(reader, &sps->field_seq_flag);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(reader, &sps->frame_field_info_present);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(reader, &sps->default_display_window);
    }
  if (ret == 0 && sps->default_display_window)
    {
      ret = rpivid_sps_ue(reader, &sps->display_left);
      if (ret == 0) ret = rpivid_sps_ue(reader, &sps->display_right);
      if (ret == 0) ret = rpivid_sps_ue(reader, &sps->display_top);
      if (ret == 0) ret = rpivid_sps_ue(reader, &sps->display_bottom);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(reader, &sps->timing_info_present);
    }
  if (ret == 0 && sps->timing_info_present)
    {
      ret = rpivid_sps_bits(reader, 32, &value);
      sps->num_units_in_tick = (uint32_t)value;
      if (ret == 0) ret = rpivid_sps_bits(reader, 32, &value);
      sps->time_scale = (uint32_t)value;
      if (ret == 0 && (sps->num_units_in_tick == 0 || sps->time_scale == 0))
        ret = -EINVAL;
      if (ret == 0)
        ret = rpivid_sps_bit(reader, &sps->poc_proportional_to_timing);
      if (ret == 0 && sps->poc_proportional_to_timing)
        ret = rpivid_sps_ue(reader, &sps->num_ticks_poc_diff_one_minus1);
      if (ret == 0)
        ret = rpivid_sps_bit(reader, &sps->hrd_parameters_present);
      if (ret == 0 && sps->hrd_parameters_present)
        ret = rpivid_sps_hrd_parameters(reader, true,
                                        max_sub_layers_minus1);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(reader, &sps->bitstream_restriction);
    }
  if (ret == 0 && sps->bitstream_restriction)
    {
      ret = rpivid_sps_bit(reader, &sps->tiles_fixed_structure);
      if (ret == 0)
        ret = rpivid_sps_bit(reader, &sps->motion_vectors_over_pic_boundaries);
      if (ret == 0)
        ret = rpivid_sps_bit(reader, &sps->restricted_ref_pic_lists);
      if (ret == 0) ret = rpivid_sps_ue(reader, &sps->min_spatial_segmentation_idc);
      if (ret == 0) ret = rpivid_sps_ue(reader, &sps->max_bytes_per_pic_denom);
      if (ret == 0) ret = rpivid_sps_ue(reader, &sps->max_bits_per_min_cu_denom);
      if (ret == 0) ret = rpivid_sps_ue(reader, &sps->log2_max_mv_length_horizontal);
      if (ret == 0) ret = rpivid_sps_ue(reader, &sps->log2_max_mv_length_vertical);
    }
  return ret;
}

static const uint8_t g_scaling_8_intra[64] = {
  16,16,16,16,16,16,16,16, 16,16,17,16,17,16,17,18,
  17,18,18,17,18,21,19,20, 21,20,19,21,24,22,22,24,
  24,22,22,24,25,25,27,30, 27,25,25,29,31,35,35,31,
  29,36,41,44,41,36,47,54, 54,47,65,70,65,88,88,115
};

static const uint8_t g_scaling_8_inter[64] = {
  16,16,16,16,16,16,16,16, 16,16,17,17,17,17,17,18,
  18,18,18,18,18,20,20,20, 20,20,20,20,24,24,24,24,
  24,24,24,24,25,25,25,25, 25,25,25,28,28,28,28,28,
  28,33,33,33,33,33,41,41, 41,41,54,54,54,71,71,91
};

static void rpivid_sps_scaling_defaults(
  struct bcm2711_rpivid_hevc_scaling_list_s *list)
{
  memset(list, 0, sizeof(*list));
  for (uint32_t matrix = 0; matrix < 6u; matrix++)
    {
      memset(list->list4x4[matrix], 16, sizeof(list->list4x4[matrix]));
      memcpy(list->list8x8[matrix], matrix < 3u ?
             g_scaling_8_intra : g_scaling_8_inter, 64);
      memcpy(list->list16x16[matrix], matrix < 3u ?
             g_scaling_8_intra : g_scaling_8_inter, 64);
      list->dc16[matrix] = 16;
    }
  memcpy(list->list32x32[0], g_scaling_8_intra, 64);
  memcpy(list->list32x32[1], g_scaling_8_inter, 64);
  list->dc32[0] = 16;
  list->dc32[1] = 16;
}

static int rpivid_sps_scaling_list(
  struct rpivid_sps_reader_s *reader,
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
          ret = rpivid_sps_bit(reader, &explicit_list);
          if (ret < 0) return ret;
          if (!explicit_list)
            {
              ret = rpivid_sps_ue(reader, &ue);
              if (ret < 0) return ret;
              if (ue > matrix) return -ERANGE;
              if (ue == 0u)
                {
                  const uint8_t *def = size == 0u ? NULL :
                    ((size == 3u ? matrix == 0u : matrix < 3u) ?
                     g_scaling_8_intra : g_scaling_8_inter);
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
                  ret = rpivid_sps_se(reader, &se);
                  if (ret < 0) return ret;
                  if (se < -7 || se > 247) return -ERANGE;
                  next = se + 8;
                  *dc = (uint8_t)next;
                }
              for (uint32_t index = 0; index < coefficients; index++)
                {
                  ret = rpivid_sps_se(reader, &se);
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

static int rpivid_sps_parse_rbsp(const uint8_t *rbsp, size_t size,
                                 struct bcm2711_rpivid_hevc_sps_s *sps)
{
  struct rpivid_sps_reader_s reader;
  uint64_t value;
  uint32_t ue;
  unsigned int first_layer;
  unsigned int index;
  int ret;

  memset(&reader, 0, sizeof(reader));
  reader.data = rbsp;
  reader.size = size;

  ret = rpivid_sps_bits(&reader, 4, &value);
  if (ret == 0)
    {
      sps->vps_id = (uint8_t)value;
      ret = rpivid_sps_bits(&reader, 3, &value);
    }
  if (ret == 0)
    {
      if (value > 6)
        {
          return -EINVAL;
        }
      sps->max_sub_layers_minus1 = (uint8_t)value;
      ret = rpivid_sps_bit(&reader, &sps->temporal_id_nesting);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_profile_tier_level(&reader,
                                          sps->max_sub_layers_minus1, sps);
    }
  if (ret < 0)
    {
      return ret;
    }

  ret = rpivid_sps_ue(&reader, &ue);
  if (ret == 0 && ue > 15)
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  sps->sps_id = (uint8_t)ue;
  ret = rpivid_sps_ue(&reader, &ue);
  if (ret == 0 && ue > 3)
    {
      ret = -EINVAL;
    }
  if (ret < 0)
    {
      return ret;
    }
  sps->chroma_format_idc = (uint8_t)ue;
  if (sps->chroma_format_idc == 3)
    {
      ret = rpivid_sps_bit(&reader, &sps->separate_colour_plane);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = rpivid_sps_ue(&reader, &ue);
  if (ret == 0 && (ue == 0 || ue > BCM2711_RPIVID_HEVC_MAX_DIMENSION))
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  sps->width = ue;
  ret = rpivid_sps_ue(&reader, &ue);
  if (ret == 0 && (ue == 0 || ue > BCM2711_RPIVID_HEVC_MAX_DIMENSION))
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  sps->height = ue;
  ret = rpivid_sps_bit(&reader, &sps->conformance_window);
  if (ret < 0)
    {
      return ret;
    }
  if (sps->conformance_window)
    {
      uint32_t *offsets[4] =
      {
        &sps->conf_win_left, &sps->conf_win_right,
        &sps->conf_win_top, &sps->conf_win_bottom
      };

      for (index = 0; index < 4; index++)
        {
          ret = rpivid_sps_ue(&reader, offsets[index]);
          if (ret < 0)
            {
              return ret;
            }
        }
      if ((uint64_t)sps->conf_win_left + sps->conf_win_right >=
            sps->width ||
          (uint64_t)sps->conf_win_top + sps->conf_win_bottom >=
            sps->height)
        {
          return -EINVAL;
        }
    }

  ret = rpivid_sps_ue(&reader, &ue);
  if (ret == 0 && ue > 8)
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  sps->bit_depth_luma_minus8 = (uint8_t)ue;
  ret = rpivid_sps_ue(&reader, &ue);
  if (ret == 0 && ue > 8)
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  sps->bit_depth_chroma_minus8 = (uint8_t)ue;
  ret = rpivid_sps_ue(&reader, &ue);
  if (ret == 0 && ue > 12)
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  sps->log2_max_pic_order_cnt_lsb = (uint8_t)(ue + 4u);
  ret = rpivid_sps_bit(&reader, &sps->sub_layer_ordering_info_present);
  if (ret < 0)
    {
      return ret;
    }
  first_layer = sps->sub_layer_ordering_info_present ? 0u :
                sps->max_sub_layers_minus1;
  for (index = first_layer; index <= sps->max_sub_layers_minus1; index++)
    {
      ret = rpivid_sps_ue(&reader, &ue);
      if (ret == 0 && ue > 15)
        {
          ret = -ERANGE;
        }
      if (ret < 0)
        {
          return ret;
        }
      sps->max_dec_pic_buffering_minus1[index] = (uint8_t)ue;
      ret = rpivid_sps_ue(&reader, &ue);
      if (ret == 0 && ue > sps->max_dec_pic_buffering_minus1[index])
        {
          ret = -EINVAL;
        }
      if (ret < 0)
        {
          return ret;
        }
      sps->max_num_reorder_pics[index] = (uint8_t)ue;
      ret = rpivid_sps_ue(&reader,
                          &sps->max_latency_increase_plus1[index]);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (!sps->sub_layer_ordering_info_present)
    {
      for (index = 0; index < first_layer; index++)
        {
          sps->max_dec_pic_buffering_minus1[index] =
            sps->max_dec_pic_buffering_minus1[first_layer];
          sps->max_num_reorder_pics[index] =
            sps->max_num_reorder_pics[first_layer];
          sps->max_latency_increase_plus1[index] =
            sps->max_latency_increase_plus1[first_layer];
        }
    }

  ret = rpivid_sps_ue(&reader, &ue);
  if (ret == 0 && ue > 3)
    {
      ret = -EINVAL;
    }
  if (ret < 0)
    {
      return ret;
    }
  sps->log2_min_luma_coding_block_size_minus3 = (uint8_t)ue;
  ret = rpivid_sps_ue(&reader, &ue);
  if (ret == 0)
    {
      uint32_t total = sps->log2_min_luma_coding_block_size_minus3 + 3u + ue;

      if (ue > 3 || total > 6)
        {
          ret = -EINVAL;
        }
      else
        {
          sps->log2_diff_max_min_luma_coding_block_size = (uint8_t)ue;
          sps->log2_ctb_size = (uint8_t)total;
        }
    }
  if (ret < 0)
    {
      return ret;
    }
  ret = rpivid_sps_ue(&reader, &ue);
  if (ret == 0 && ue > 3)
    {
      ret = -EINVAL;
    }
  if (ret < 0)
    {
      return ret;
    }
  sps->log2_min_luma_transform_block_size_minus2 = (uint8_t)ue;
  ret = rpivid_sps_ue(&reader, &ue);
  if (ret == 0)
    {
      uint32_t minimum = sps->log2_min_luma_transform_block_size_minus2 + 2u;
      uint32_t maximum = minimum + ue;

      if (ue > 3 || maximum > 5 || maximum > sps->log2_ctb_size)
        {
          ret = -EINVAL;
        }
      else
        {
          sps->log2_diff_max_min_luma_transform_block_size = (uint8_t)ue;
          sps->log2_max_luma_transform_block_size = (uint8_t)maximum;
        }
    }
  if (ret < 0)
    {
      return ret;
    }
  ret = rpivid_sps_ue(&reader,
                      &sps->max_transform_hierarchy_depth_inter);
  if (ret == 0 && sps->max_transform_hierarchy_depth_inter > 8)
    {
      ret = -ERANGE;
    }
  if (ret == 0)
    {
      ret = rpivid_sps_ue(&reader,
                          &sps->max_transform_hierarchy_depth_intra);
    }
  if (ret == 0 && sps->max_transform_hierarchy_depth_intra > 8)
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }

  ret = rpivid_sps_bit(&reader, &sps->scaling_list_enabled);
  if (ret == 0 && sps->scaling_list_enabled)
    {
      ret = rpivid_sps_bit(&reader, &sps->scaling_list_data_present);
      if (ret == 0 && sps->scaling_list_data_present)
        {
          ret = rpivid_sps_scaling_list(&reader, &sps->scaling_list);
        }
      else if (ret == 0)
        {
          rpivid_sps_scaling_defaults(&sps->scaling_list);
        }
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(&reader, &sps->amp_enabled);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(&reader,
                           &sps->sample_adaptive_offset_enabled);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(&reader, &sps->pcm_enabled);
    }
  if (ret < 0)
    {
      return ret;
    }
  if (sps->pcm_enabled)
    {
      uint32_t minimum;
      uint32_t maximum;

      ret = rpivid_sps_bits(&reader, 4u, &value);
      if (ret == 0)
        {
          sps->pcm_sample_bit_depth_luma_minus1 = (uint8_t)value;
          if (value + 1u > sps->bit_depth_luma_minus8 + 8u)
            ret = -ERANGE;
        }
      if (ret == 0 && sps->chroma_format_idc != 0u)
        {
          ret = rpivid_sps_bits(&reader, 4u, &value);
          if (ret == 0)
            {
              sps->pcm_sample_bit_depth_chroma_minus1 = (uint8_t)value;
              if (value + 1u > sps->bit_depth_chroma_minus8 + 8u)
                ret = -ERANGE;
            }
        }
      if (ret == 0)
        {
          ret = rpivid_sps_ue(&reader, &ue);
          if (ret == 0 && ue > 2u)
            ret = -ERANGE;
          else if (ret == 0)
            sps->log2_min_pcm_luma_coding_block_size_minus3 = (uint8_t)ue;
        }
      if (ret == 0)
        {
          ret = rpivid_sps_ue(&reader, &ue);
          if (ret == 0 && ue > 3u)
            ret = -ERANGE;
          else if (ret == 0)
            sps->log2_diff_max_min_pcm_luma_coding_block_size = (uint8_t)ue;
        }
      if (ret == 0)
        {
          minimum = (uint32_t)sps->log2_min_pcm_luma_coding_block_size_minus3 + 3u;
          maximum = minimum +
            sps->log2_diff_max_min_pcm_luma_coding_block_size;
          if (minimum < sps->log2_min_luma_coding_block_size_minus3 + 3u ||
              minimum > sps->log2_ctb_size || maximum > sps->log2_ctb_size)
            ret = -EINVAL;
        }
      if (ret == 0)
        ret = rpivid_sps_bit(&reader, &sps->pcm_loop_filter_disabled);
      if (ret < 0)
        return ret;
    }

  ret = rpivid_sps_ue(&reader, &ue);
  if (ret == 0 && ue > BCM2711_RPIVID_HEVC_MAX_RPS)
    {
      ret = -ENOTSUP;
    }
  if (ret < 0)
    {
      return ret;
    }
  sps->num_short_term_ref_pic_sets = (uint8_t)ue;
  for (index = 0; index < sps->num_short_term_ref_pic_sets; index++)
    {
      ret = rpivid_sps_read_rps(&reader, index, sps,
                                &sps->short_term_ref_pic_set[index]);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = rpivid_sps_bit(&reader, &sps->long_term_ref_pics_present);
  if (ret == 0 && sps->long_term_ref_pics_present)
    {
      ret = rpivid_sps_ue(&reader, &ue);
      if (ret == 0 && ue > BCM2711_RPIVID_HEVC_MAX_LT_REFS)
        {
          ret = -ERANGE;
        }
      if (ret == 0)
        {
          sps->num_long_term_ref_pics_sps = (uint8_t)ue;
        }
      for (index = 0;
           ret == 0 && index < sps->num_long_term_ref_pics_sps; index++)
        {
          ret = rpivid_sps_bits(&reader,
                                sps->log2_max_pic_order_cnt_lsb, &value);
          if (ret == 0)
            {
              sps->lt_ref_pic_poc_lsb_sps[index] = (uint16_t)value;
              ret = rpivid_sps_bit(
                &reader, &sps->used_by_curr_pic_lt_sps_flag[index]);
            }
        }
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(&reader, &sps->temporal_mvp_enabled);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(&reader, &sps->strong_intra_smoothing_enabled);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(&reader, &sps->vui_parameters_present);
    }
  if (ret == 0 && sps->vui_parameters_present)
    {
      ret = rpivid_sps_vui_parameters(&reader,
                                      sps->max_sub_layers_minus1, sps);
    }
  if (ret == 0)
    {
      ret = rpivid_sps_bit(&reader, &sps->extension_present);
    }
  if (ret == 0 && sps->extension_present)
    {
      return -ENOTSUP;
    }
  if (ret < 0)
    {
      return ret;
    }
  return rpivid_sps_trailing_bits(&reader);
}

static int rpivid_sps_add_rps_entry(
  struct bcm2711_rpivid_hevc_st_rps_s *rps, bool positive,
  uint32_t *count, int32_t delta_poc, bool used)
{
  if (delta_poc < INT16_MIN || delta_poc > INT16_MAX)
    {
      return -ERANGE;
    }
  if (*count >= BCM2711_RPIVID_HEVC_MAX_RPS_PICS)
    {
      return -ENOTSUP;
    }
  if (positive)
    {
      rps->delta_poc_s1[*count] = (int16_t)delta_poc;
      rps->used_by_curr_pic_s1[*count] = used;
    }
  else
    {
      rps->delta_poc_s0[*count] = (int16_t)delta_poc;
      rps->used_by_curr_pic_s0[*count] = used;
    }
  (*count)++;
  return 0;
}

static int rpivid_sps_predicted_rps(
  struct rpivid_sps_reader_s *reader,
  const struct bcm2711_rpivid_hevc_st_rps_s *source,
  struct bcm2711_rpivid_hevc_st_rps_s *rps)
{
  bool used[BCM2711_RPIVID_HEVC_MAX_RPS_PICS + 1u];
  bool include[BCM2711_RPIVID_HEVC_MAX_RPS_PICS + 1u];
  uint32_t source_count;
  uint32_t negative_count = 0;
  uint32_t positive_count = 0;
  uint32_t ue;
  int32_t delta_rps;
  bool delta_sign;
  int ret;

  if (source->num_negative_pics > BCM2711_RPIVID_HEVC_MAX_RPS_PICS ||
      source->num_positive_pics > BCM2711_RPIVID_HEVC_MAX_RPS_PICS ||
      (uint32_t)source->num_negative_pics +
        source->num_positive_pics > BCM2711_RPIVID_HEVC_MAX_RPS_PICS)
    {
      return -EINVAL;
    }
  source_count = (uint32_t)source->num_negative_pics +
                 source->num_positive_pics;
  ret = rpivid_sps_bit(reader, &delta_sign);
  if (ret == 0)
    {
      ret = rpivid_sps_ue(reader, &ue);
    }
  if (ret == 0 && ue > 32767u)
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  delta_rps = delta_sign ? -(int32_t)(ue + 1u) : (int32_t)(ue + 1u);
  for (uint32_t index = 0; index <= source_count; index++)
    {
      ret = rpivid_sps_bit(reader, &used[index]);
      include[index] = used[index];
      if (ret == 0 && !used[index])
        {
          ret = rpivid_sps_bit(reader, &include[index]);
        }
      if (ret < 0)
        {
          return ret;
        }
    }

  memset(rps, 0, sizeof(*rps));
  for (uint32_t probe = source->num_positive_pics; probe != 0u; probe--)
    {
      uint32_t index = (uint32_t)source->num_negative_pics + probe - 1u;
      int32_t delta_poc = (int32_t)source->delta_poc_s1[probe - 1u] +
                          delta_rps;

      if (delta_poc < 0 && include[index])
        {
          ret = rpivid_sps_add_rps_entry(
            rps, false, &negative_count, delta_poc, used[index]);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  if (delta_rps < 0 && include[source_count])
    {
      ret = rpivid_sps_add_rps_entry(rps, false, &negative_count, delta_rps,
                                     used[source_count]);
      if (ret < 0)
        {
          return ret;
        }
    }
  for (uint32_t index = 0; index < source->num_negative_pics; index++)
    {
      int32_t delta_poc = (int32_t)source->delta_poc_s0[index] + delta_rps;

      if (delta_poc < 0 && include[index])
        {
          ret = rpivid_sps_add_rps_entry(
            rps, false, &negative_count, delta_poc, used[index]);
          if (ret < 0)
            {
              return ret;
            }
        }
    }

  for (uint32_t probe = source->num_negative_pics; probe != 0u; probe--)
    {
      uint32_t index = probe - 1u;
      int32_t delta_poc = (int32_t)source->delta_poc_s0[index] + delta_rps;

      if (delta_poc > 0 && include[index])
        {
          ret = rpivid_sps_add_rps_entry(
            rps, true, &positive_count, delta_poc, used[index]);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  if (delta_rps > 0 && include[source_count])
    {
      ret = rpivid_sps_add_rps_entry(rps, true, &positive_count, delta_rps,
                                     used[source_count]);
      if (ret < 0)
        {
          return ret;
        }
    }
  for (uint32_t index = 0; index < source->num_positive_pics; index++)
    {
      uint32_t flag_index = (uint32_t)source->num_negative_pics + index;
      int32_t delta_poc = (int32_t)source->delta_poc_s1[index] + delta_rps;

      if (delta_poc > 0 && include[flag_index])
        {
          ret = rpivid_sps_add_rps_entry(
            rps, true, &positive_count, delta_poc, used[flag_index]);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  rps->num_negative_pics = (uint8_t)negative_count;
  rps->num_positive_pics = (uint8_t)positive_count;
  return 0;
}

static int rpivid_sps_explicit_rps(
  struct rpivid_sps_reader_s *reader,
  struct bcm2711_rpivid_hevc_st_rps_s *rps)
{
  int32_t poc = 0;
  uint32_t ue;
  bool used;
  int ret;

  ret = rpivid_sps_ue(reader, &ue);
  if (ret < 0 || ue > BCM2711_RPIVID_HEVC_MAX_RPS_PICS)
    {
      return ret < 0 ? ret : -ENOTSUP;
    }
  rps->num_negative_pics = (uint8_t)ue;
  ret = rpivid_sps_ue(reader, &ue);
  if (ret < 0 ||
      ue > BCM2711_RPIVID_HEVC_MAX_RPS_PICS - rps->num_negative_pics)
    {
      return ret < 0 ? ret : -ENOTSUP;
    }
  rps->num_positive_pics = (uint8_t)ue;
  for (unsigned int i = 0; i < rps->num_negative_pics; i++)
    {
      ret = rpivid_sps_ue(reader, &ue);
      if (ret == 0 && ue > 32767u)
        {
          ret = -ERANGE;
        }
      if (ret == 0)
        {
          ret = rpivid_sps_bit(reader, &used);
        }
      if (ret < 0)
        {
          return ret;
        }
      poc -= (int32_t)ue + 1;
      if (poc < -32768)
        {
          return -ERANGE;
        }
      rps->delta_poc_s0[i] = (int16_t)poc;
      rps->used_by_curr_pic_s0[i] = used;
    }
  poc = 0;
  for (unsigned int i = 0; i < rps->num_positive_pics; i++)
    {
      ret = rpivid_sps_ue(reader, &ue);
      if (ret == 0 && ue > 32767u)
        {
          ret = -ERANGE;
        }
      if (ret == 0)
        {
          ret = rpivid_sps_bit(reader, &used);
        }
      if (ret < 0)
        {
          return ret;
        }
      poc += (int32_t)ue + 1;
      if (poc > 32767)
        {
          return -ERANGE;
        }
      rps->delta_poc_s1[i] = (int16_t)poc;
      rps->used_by_curr_pic_s1[i] = used;
    }
  return 0;
}

static int rpivid_sps_read_rps(
  struct rpivid_sps_reader_s *reader, unsigned int index,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  struct bcm2711_rpivid_hevc_st_rps_s *rps)
{
  bool predicted = false;
  int ret;

  if (index != 0)
    {
      ret = rpivid_sps_bit(reader, &predicted);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (predicted)
    {
      return rpivid_sps_predicted_rps(
        reader, &sps->short_term_ref_pic_set[index - 1u], rps);
    }
  return rpivid_sps_explicit_rps(reader, rps);
}

int bcm2711_rpivid_hevc_sps_parse(
  const uint8_t *nal, size_t nal_size,
  struct bcm2711_rpivid_hevc_sps_s *sps)
{
  struct bcm2711_rpivid_hevc_sps_s local;
  uint8_t temporal_id_plus1;
  int ret;

  if (nal == NULL || sps == NULL || nal_size < 3 ||
      nal_size > BCM2711_RPIVID_HEVC_SPS_MAX_INPUT)
    {
      return -EINVAL;
    }
  if ((nal[0] & 0x80u) != 0)
    {
      return -EINVAL;
    }
  temporal_id_plus1 = nal[1] & 7u;
  if (temporal_id_plus1 == 0)
    {
      return -EINVAL;
    }

  memset(&local, 0, sizeof(local));
  local.nal_unit_type = (nal[0] >> 1) & 0x3fu;
  if (local.nal_unit_type != BCM2711_RPIVID_HEVC_NAL_SPS)
    {
      return -ENOENT;
    }
  local.layer_id = (uint8_t)(((nal[0] & 1u) << 5) | (nal[1] >> 3));
  local.temporal_id_plus1 = temporal_id_plus1;

  ret = rpivid_sps_parse_rbsp(nal + 2, nal_size - 2, &local);
  if (ret == -ENODATA)
    {
      ret = -EINVAL;
    }
  if (ret < 0)
    {
      return ret;
    }
  *sps = local;
  return 0;
}
