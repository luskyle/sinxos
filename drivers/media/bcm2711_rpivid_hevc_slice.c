/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_slice.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Slice_segment_header parser following ITU-T H.265 7.3.6.1 for I-, P- and
 * B-slices. Optional inter syntax outside the current decoder subset is
 * rejected rather than skipped.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_hevc_slice.h"

struct rpivid_slice_reader_s
{
  const uint8_t *data;
  size_t size;
  size_t position;
  uint8_t current;
  uint8_t bits_left;
  uint8_t zero_run;
};

static int rpivid_slice_byte(struct rpivid_slice_reader_s *reader,
                             uint8_t *byte)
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

static int rpivid_slice_bit(struct rpivid_slice_reader_s *reader, bool *value)
{
  if (reader->bits_left == 0)
    {
      int ret = rpivid_slice_byte(reader, &reader->current);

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

static int rpivid_slice_bits(struct rpivid_slice_reader_s *reader,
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
      int ret = rpivid_slice_bit(reader, &bit);

      if (ret < 0)
        {
          return ret;
        }
      result = (result << 1) | (uint64_t)bit;
    }
  *value = result;
  return 0;
}

static int rpivid_slice_ue(struct rpivid_slice_reader_s *reader,
                           uint32_t *value)
{
  unsigned int leading = 0;
  uint64_t suffix = 0;
  uint64_t result;
  bool bit;
  int ret;

  for (;;)
    {
      ret = rpivid_slice_bit(reader, &bit);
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
      ret = rpivid_slice_bits(reader, leading, &suffix);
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

static int rpivid_slice_se(struct rpivid_slice_reader_s *reader,
                           int32_t *value)
{
  uint32_t code;
  int64_t decoded;
  int ret = rpivid_slice_ue(reader, &code);

  if (ret < 0)
    {
      return ret;
    }
  decoded = (code & 1u) != 0 ? (int64_t)(code / 2u) + 1 :
                               -(int64_t)(code / 2u);
  if (decoded > INT32_MAX || decoded < INT32_MIN)
    {
      return -EOVERFLOW;
    }
  *value = (int32_t)decoded;
  return 0;
}

static int rpivid_slice_offsets(struct rpivid_slice_reader_s *reader,
                                int32_t limit, int8_t *value)
{
  int32_t se;
  int ret = rpivid_slice_se(reader, &se);

  if (ret < 0)
    {
      return ret;
    }
  if (se < -limit || se > limit)
    {
      return -ERANGE;
    }
  *value = (int8_t)se;
  return 0;
}

static bool rpivid_slice_defined_vcl(unsigned int type)
{
  return type <= 9u || (type >= BCM2711_RPIVID_HEVC_NAL_BLA_W_LP &&
                        type <= BCM2711_RPIVID_HEVC_NAL_CRA);
}

static bool rpivid_slice_irap(unsigned int type)
{
  return type >= BCM2711_RPIVID_HEVC_NAL_BLA_W_LP &&
         type <= BCM2711_RPIVID_HEVC_NAL_CRA;
}

static bool rpivid_slice_idr(unsigned int type)
{
  return type == BCM2711_RPIVID_HEVC_NAL_IDR_W_RADL ||
         type == BCM2711_RPIVID_HEVC_NAL_IDR_N_LP;
}

static int rpivid_slice_explicit_rps(
  struct rpivid_slice_reader_s *reader,
  struct bcm2711_rpivid_hevc_st_rps_s *rps)
{
  int32_t poc = 0;
  uint32_t ue;
  bool used;
  int ret;

  memset(rps, 0, sizeof(*rps));
  ret = rpivid_slice_ue(reader, &ue);
  if (ret < 0 || ue > BCM2711_RPIVID_HEVC_MAX_RPS_PICS)
    {
      return ret < 0 ? ret : -ENOTSUP;
    }
  rps->num_negative_pics = (uint8_t)ue;
  ret = rpivid_slice_ue(reader, &ue);
  if (ret < 0 ||
      ue > BCM2711_RPIVID_HEVC_MAX_RPS_PICS - rps->num_negative_pics)
    {
      return ret < 0 ? ret : -ENOTSUP;
    }
  rps->num_positive_pics = (uint8_t)ue;

  for (unsigned int i = 0; i < rps->num_negative_pics; i++)
    {
      ret = rpivid_slice_ue(reader, &ue);
      if (ret == 0 && ue > 32767u)
        {
          ret = -ERANGE;
        }
      if (ret == 0)
        {
          ret = rpivid_slice_bit(reader, &used);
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
      ret = rpivid_slice_ue(reader, &ue);
      if (ret == 0 && ue > 32767u)
        {
          ret = -ERANGE;
        }
      if (ret == 0)
        {
          ret = rpivid_slice_bit(reader, &used);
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

static int rpivid_slice_add_rps_entry(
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

static int rpivid_slice_predicted_rps(
  struct rpivid_slice_reader_s *reader,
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
  ret = rpivid_slice_bit(reader, &delta_sign);
  if (ret == 0)
    {
      ret = rpivid_slice_ue(reader, &ue);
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
      ret = rpivid_slice_bit(reader, &used[index]);
      include[index] = used[index];
      if (ret == 0 && !used[index])
        {
          ret = rpivid_slice_bit(reader, &include[index]);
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
          ret = rpivid_slice_add_rps_entry(
            rps, false, &negative_count, delta_poc, used[index]);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  if (delta_rps < 0 && include[source_count])
    {
      ret = rpivid_slice_add_rps_entry(rps, false, &negative_count,
                                       delta_rps, used[source_count]);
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
          ret = rpivid_slice_add_rps_entry(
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
          ret = rpivid_slice_add_rps_entry(
            rps, true, &positive_count, delta_poc, used[index]);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  if (delta_rps > 0 && include[source_count])
    {
      ret = rpivid_slice_add_rps_entry(rps, true, &positive_count,
                                       delta_rps, used[source_count]);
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
          ret = rpivid_slice_add_rps_entry(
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

static int rpivid_slice_select_rps(
  struct rpivid_slice_reader_s *reader,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  struct bcm2711_rpivid_hevc_slice_s *slice)
{
  uint64_t value = 0;
  uint32_t ue;
  uint32_t index_bits = 0;
  bool from_sps;
  int ret;

  ret = rpivid_slice_bit(reader, &from_sps);
  if (ret < 0)
    {
      return ret;
    }
  slice->short_term_ref_pic_set_sps_flag = from_sps;
  if (!from_sps)
    {
      bool predicted = false;

      if (sps->num_short_term_ref_pic_sets > BCM2711_RPIVID_HEVC_MAX_RPS)
        {
          return -EINVAL;
        }
      if (sps->num_short_term_ref_pic_sets != 0u)
        {
          ret = rpivid_slice_bit(reader, &predicted);
          if (ret < 0)
            {
              return ret;
            }
        }
      if (predicted)
        {
          uint32_t reference_index;

          ret = rpivid_slice_ue(reader, &ue);
          if (ret == 0 && ue >= sps->num_short_term_ref_pic_sets)
            {
              ret = -ERANGE;
            }
          if (ret < 0)
            {
              return ret;
            }
          reference_index = sps->num_short_term_ref_pic_sets - ue - 1u;
          return rpivid_slice_predicted_rps(
            reader, &sps->short_term_ref_pic_set[reference_index],
            &slice->short_term_ref_pic_set);
        }
      return rpivid_slice_explicit_rps(
        reader, &slice->short_term_ref_pic_set);
    }
  if (sps->num_short_term_ref_pic_sets == 0 ||
      sps->num_short_term_ref_pic_sets > BCM2711_RPIVID_HEVC_MAX_RPS)
    {
      return -EINVAL;
    }
  for (uint32_t probe = sps->num_short_term_ref_pic_sets - 1u;
       probe != 0; probe >>= 1)
    {
      index_bits++;
    }
  if (index_bits != 0)
    {
      ret = rpivid_slice_bits(reader, index_bits, &value);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (value >= sps->num_short_term_ref_pic_sets)
    {
      return -ERANGE;
    }
  slice->short_term_ref_pic_set_idx = (uint8_t)value;
  slice->short_term_ref_pic_set =
    sps->short_term_ref_pic_set[slice->short_term_ref_pic_set_idx];
  return 0;
}

static uint32_t rpivid_slice_used_refs(
  const struct bcm2711_rpivid_hevc_st_rps_s *rps)
{
  uint32_t count = 0;

  for (unsigned int i = 0; i < rps->num_negative_pics; i++)
    {
      count += rps->used_by_curr_pic_s0[i] ? 1u : 0u;
    }
  for (unsigned int i = 0; i < rps->num_positive_pics; i++)
    {
      count += rps->used_by_curr_pic_s1[i] ? 1u : 0u;
    }
  return count;
}

static uint32_t rpivid_slice_ceil_log2(uint32_t value)
{
  uint32_t bits = 0;

  if (value > 1u)
    {
      value--;
      while (value != 0)
        {
          bits++;
          value >>= 1;
        }
    }
  return bits;
}

static uint32_t rpivid_slice_used_long_term_refs(
  const struct bcm2711_rpivid_hevc_slice_s *slice)
{
  uint32_t count = 0;

  for (uint32_t index = 0; index < slice->num_long_term_total; index++)
    {
      count += slice->long_term_ref[index].used_by_current ? 1u : 0u;
    }
  return count;
}

static int rpivid_slice_long_term_rps(
  struct rpivid_slice_reader_s *reader,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  struct bcm2711_rpivid_hevc_slice_s *slice)
{
  uint32_t maximum_lsb = 1u << sps->log2_max_pic_order_cnt_lsb;
  uint32_t cumulative_cycle = 0;
  uint32_t total;
  uint64_t value;
  uint32_t ue;
  int ret;

  if (!sps->long_term_ref_pics_present)
    {
      return 0;
    }
  if (sps->num_long_term_ref_pics_sps > BCM2711_RPIVID_HEVC_MAX_LT_REFS ||
      sps->log2_max_pic_order_cnt_lsb < 4u ||
      sps->log2_max_pic_order_cnt_lsb > 16u)
    {
      return -EINVAL;
    }
  if (sps->num_long_term_ref_pics_sps != 0u)
    {
      ret = rpivid_slice_ue(reader, &ue);
      if (ret == 0 && ue > sps->num_long_term_ref_pics_sps)
        {
          ret = -ERANGE;
        }
      if (ret < 0)
        {
          return ret;
        }
      slice->num_long_term_sps = (uint8_t)ue;
    }
  ret = rpivid_slice_ue(reader, &ue);
  if (ret == 0 && ue > BCM2711_RPIVID_HEVC_MAX_LT_CURRENT)
    {
      ret = -ENOTSUP;
    }
  if (ret < 0)
    {
      return ret;
    }
  slice->num_long_term_pics = (uint8_t)ue;
  total = (uint32_t)slice->num_long_term_sps +
          slice->num_long_term_pics;
  if (total > BCM2711_RPIVID_HEVC_MAX_LT_CURRENT ||
      (uint32_t)slice->short_term_ref_pic_set.num_negative_pics +
        slice->short_term_ref_pic_set.num_positive_pics + total >
        BCM2711_RPIVID_HEVC_MAX_LT_CURRENT)
    {
      return -ENOTSUP;
    }
  slice->num_long_term_total = (uint8_t)total;

  for (uint32_t index = 0; index < total; index++)
    {
      struct bcm2711_rpivid_hevc_lt_ref_s *entry =
        &slice->long_term_ref[index];
      uint32_t delta_cycle = 0;

      if (index < slice->num_long_term_sps)
        {
          uint32_t bits = rpivid_slice_ceil_log2(
            sps->num_long_term_ref_pics_sps);
          uint32_t sps_index = 0;

          if (bits != 0u)
            {
              ret = rpivid_slice_bits(reader, bits, &value);
              if (ret < 0)
                {
                  return ret;
                }
              sps_index = (uint32_t)value;
            }
          if (sps_index >= sps->num_long_term_ref_pics_sps)
            {
              return -ERANGE;
            }
          entry->poc_lsb = sps->lt_ref_pic_poc_lsb_sps[sps_index];
          entry->used_by_current =
            sps->used_by_curr_pic_lt_sps_flag[sps_index];
        }
      else
        {
          ret = rpivid_slice_bits(reader,
                                  sps->log2_max_pic_order_cnt_lsb, &value);
          if (ret == 0)
            {
              entry->poc_lsb = (uint16_t)value;
              ret = rpivid_slice_bit(reader,
                                     &entry->used_by_current);
            }
          if (ret < 0)
            {
              return ret;
            }
        }
      ret = rpivid_slice_bit(reader, &entry->delta_poc_msb_present);
      if (ret == 0 && entry->delta_poc_msb_present)
        {
          ret = rpivid_slice_ue(reader, &delta_cycle);
        }
      if (ret < 0)
        {
          return ret;
        }
      if (index == 0 || index == slice->num_long_term_sps)
        {
          cumulative_cycle = delta_cycle;
        }
      else
        {
          if (delta_cycle > UINT32_MAX - cumulative_cycle)
            {
              return -EOVERFLOW;
            }
          cumulative_cycle += delta_cycle;
        }
      if (cumulative_cycle > (uint32_t)INT32_MAX / maximum_lsb)
        {
          return -ERANGE;
        }
      entry->delta_poc_msb_cycle = cumulative_cycle;
    }
  return 0;
}

static int rpivid_slice_weight_value(struct rpivid_slice_reader_s *reader,
                                     int8_t *value)
{
  int32_t se;
  int ret = rpivid_slice_se(reader, &se);

  if (ret < 0)
    {
      return ret;
    }
  if (se < INT8_MIN || se > INT8_MAX)
    {
      return -ERANGE;
    }
  *value = (int8_t)se;
  return 0;
}

struct rpivid_slice_weight_view_s
{
  bool *luma_weight_flag;
  bool *chroma_weight_flag;
  int8_t *delta_luma_weight;
  int8_t *luma_offset;
  int8_t (*delta_chroma_weight)[2];
  int32_t (*delta_chroma_offset)[2];
};

static int rpivid_slice_weight_denoms(
  struct rpivid_slice_reader_s *reader,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  uint8_t *luma_log2,
  int8_t *delta_chroma_log2)
{
  uint32_t ue;
  int32_t se;
  int ret;

  ret = rpivid_slice_ue(reader, &ue);
  if (ret == 0 && ue > 7u)
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      return ret;
    }
  *luma_log2 = (uint8_t)ue;
  *delta_chroma_log2 = 0;
  if (sps->chroma_format_idc != 0)
    {
      ret = rpivid_slice_se(reader, &se);
      if (ret == 0 &&
          ((int32_t)*luma_log2 + se < 0 ||
           (int32_t)*luma_log2 + se > 7))
        {
          ret = -ERANGE;
        }
      if (ret < 0)
        {
          return ret;
        }
      *delta_chroma_log2 = (int8_t)se;
    }
  return 0;
}

static int rpivid_slice_pred_weight_list(
  struct rpivid_slice_reader_s *reader,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  uint32_t refs, const struct rpivid_slice_weight_view_s *weight)
{
  int64_t chroma_limit;
  int32_t se;
  int ret;

  for (uint32_t i = 0; i < refs; i++)
    {
      ret = rpivid_slice_bit(reader, &weight->luma_weight_flag[i]);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (sps->chroma_format_idc != 0)
    {
      for (uint32_t i = 0; i < refs; i++)
        {
          ret = rpivid_slice_bit(reader, &weight->chroma_weight_flag[i]);
          if (ret < 0)
            {
              return ret;
            }
        }
    }

  chroma_limit = INT64_C(4) << (sps->bit_depth_chroma_minus8 + 8u);
  for (uint32_t i = 0; i < refs; i++)
    {
      if (weight->luma_weight_flag[i])
        {
          ret = rpivid_slice_weight_value(
            reader, &weight->delta_luma_weight[i]);
          if (ret == 0)
            {
              ret = rpivid_slice_weight_value(reader,
                                               &weight->luma_offset[i]);
            }
          if (ret < 0)
            {
              return ret;
            }
        }
      if (weight->chroma_weight_flag[i])
        {
          for (unsigned int component = 0; component < 2u; component++)
            {
              ret = rpivid_slice_weight_value(
                reader, &weight->delta_chroma_weight[i][component]);
              if (ret == 0)
                {
                  ret = rpivid_slice_se(reader, &se);
                }
              if (ret == 0 &&
                  ((int64_t)se < -chroma_limit ||
                   (int64_t)se >= chroma_limit))
                {
                  ret = -ERANGE;
                }
              if (ret < 0)
                {
                  return ret;
                }
              weight->delta_chroma_offset[i][component] = se;
            }
        }
    }
  return 0;
}

static int rpivid_slice_pred_weight_tables(
  struct rpivid_slice_reader_s *reader,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  struct bcm2711_rpivid_hevc_slice_s *slice,
  uint32_t l0_refs, uint32_t l1_refs)
{
  struct rpivid_slice_weight_view_s weight;
  uint8_t luma_log2;
  int8_t delta_chroma_log2;
  int ret;

  ret = rpivid_slice_weight_denoms(reader, sps, &luma_log2,
                                   &delta_chroma_log2);
  if (ret < 0)
    {
      return ret;
    }
  slice->pred_weight_l0.luma_log2_weight_denom = luma_log2;
  slice->pred_weight_l0.delta_chroma_log2_weight_denom =
    delta_chroma_log2;
  weight.luma_weight_flag = slice->pred_weight_l0.luma_weight_l0_flag;
  weight.chroma_weight_flag = slice->pred_weight_l0.chroma_weight_l0_flag;
  weight.delta_luma_weight = slice->pred_weight_l0.delta_luma_weight_l0;
  weight.luma_offset = slice->pred_weight_l0.luma_offset_l0;
  weight.delta_chroma_weight =
    slice->pred_weight_l0.delta_chroma_weight_l0;
  weight.delta_chroma_offset =
    slice->pred_weight_l0.delta_chroma_offset_l0;
  ret = rpivid_slice_pred_weight_list(reader, sps, l0_refs, &weight);
  if (ret < 0 || l1_refs == 0u)
    {
      return ret;
    }
  slice->pred_weight_l1.luma_log2_weight_denom = luma_log2;
  slice->pred_weight_l1.delta_chroma_log2_weight_denom =
    delta_chroma_log2;
  weight.luma_weight_flag = slice->pred_weight_l1.luma_weight_l1_flag;
  weight.chroma_weight_flag = slice->pred_weight_l1.chroma_weight_l1_flag;
  weight.delta_luma_weight = slice->pred_weight_l1.delta_luma_weight_l1;
  weight.luma_offset = slice->pred_weight_l1.luma_offset_l1;
  weight.delta_chroma_weight =
    slice->pred_weight_l1.delta_chroma_weight_l1;
  weight.delta_chroma_offset =
    slice->pred_weight_l1.delta_chroma_offset_l1;
  return rpivid_slice_pred_weight_list(reader, sps, l1_refs, &weight);
}

static int rpivid_slice_parse_header(
  const uint8_t *nal, size_t nal_size,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  struct bcm2711_rpivid_hevc_slice_s *slice)
{
  struct rpivid_slice_reader_s reader;
  uint64_t value;
  uint32_t ue;
  uint32_t offset_len;
  uint32_t address_bits;
  uint32_t ctb_columns;
  uint32_t ctb_rows;
  uint32_t ctb_count;
  uint32_t ctb_size;
  uint64_t wide_columns;
  uint64_t wide_rows;
  bool bit;
  unsigned int index;
  int ret;

  memset(&reader, 0, sizeof(reader));
  reader.data = nal + 2;
  reader.size = nal_size - 2;

  ret = rpivid_slice_bit(&reader, &slice->first_slice_segment_in_pic);
  if (ret == 0 && rpivid_slice_irap(slice->nal_unit_type))
    {
      /* Every IRAP NAL carries this bit, including subsequent segments. */
      ret = rpivid_slice_bit(&reader, &slice->no_output_of_prior_pics);
    }
  if (ret == 0)
    {
      ret = rpivid_slice_ue(&reader, &ue);
    }
  if (ret < 0)
    {
      return ret;
    }
  if (ue != pps->pps_id)
    {
      return -EINVAL;
    }
  slice->pps_id = (uint8_t)ue;

  if (!slice->first_slice_segment_in_pic)
    {
      if (pps->dependent_slice_segments_enabled)
        {
          ret = rpivid_slice_bit(&reader, &bit);
          if (ret < 0)
            {
              return ret;
            }
          if (bit)
            {
              slice->dependent_slice_segment = true;
            }
        }
      if (sps->log2_ctb_size < 3 || sps->log2_ctb_size > 6)
        {
          return -EINVAL;
        }
      ctb_size = 1u << sps->log2_ctb_size;
      wide_columns = ((uint64_t)sps->width + ctb_size - 1u) >>
                     sps->log2_ctb_size;
      wide_rows = ((uint64_t)sps->height + ctb_size - 1u) >>
                  sps->log2_ctb_size;
      if (wide_columns == 0 || wide_rows == 0 ||
          wide_columns > UINT32_MAX || wide_rows > UINT32_MAX)
        {
          return -EINVAL;
        }
      ctb_columns = (uint32_t)wide_columns;
      ctb_rows = (uint32_t)wide_rows;
      if (ctb_columns > UINT32_MAX / ctb_rows)
        {
          return -EINVAL;
        }
      ctb_count = ctb_columns * ctb_rows;
      if (ctb_count <= 1u)
        {
          return -EINVAL;
        }
      address_bits = 0;
      for (uint32_t probe = ctb_count - 1u; probe != 0; probe >>= 1)
        {
          address_bits++;
        }
      if (address_bits > 32u)
        {
          return -ERANGE;
        }
      ret = rpivid_slice_bits(&reader, address_bits, &value);
      if (ret < 0)
        {
          return ret;
        }
      if (value == 0 || value >= ctb_count)
        {
          return -ERANGE;
        }
      slice->slice_segment_address = (uint32_t)value;
    }
  else
    {
      slice->slice_segment_address = 0;
    }

  if (!slice->dependent_slice_segment)
    {
      for (index = 0; index < pps->num_extra_slice_header_bits; index++)
        {
          ret = rpivid_slice_bit(&reader, &bit);
          if (ret < 0)
            {
              return ret;
            }
          slice->reserved_header_bits =
            (uint16_t)((slice->reserved_header_bits << 1) | (uint16_t)bit);
        }
      ret = rpivid_slice_ue(&reader, &ue);
      if (ret < 0)
        {
          return ret;
        }
      if (ue > 2u)
        {
          return -EINVAL;
        }
      if (rpivid_slice_irap(slice->nal_unit_type) && ue != 2u)
        {
          return -EINVAL;
        }
      slice->slice_type = (uint8_t)ue;
      if (pps->output_flag_present)
        {
          ret = rpivid_slice_bit(&reader, &slice->output_flag);
          if (ret < 0)
            {
              return ret;
            }
        }
      if (sps->separate_colour_plane)
        {
          ret = rpivid_slice_bits(&reader, 2, &value);
          if (ret < 0)
            {
              return ret;
            }
          slice->colour_plane_id = (uint8_t)value;
        }

      if (!rpivid_slice_idr(slice->nal_unit_type))
        {
          uint32_t poc_bits = sps->log2_max_pic_order_cnt_lsb;

          if (poc_bits < 4u || poc_bits > 12u)
            {
              return -EINVAL;
            }
          ret = rpivid_slice_bits(&reader, poc_bits, &value);
          if (ret == 0)
            {
              ret = rpivid_slice_select_rps(&reader, sps, slice);
            }
          if (ret == 0)
            {
              ret = rpivid_slice_long_term_rps(&reader, sps, slice);
            }
          if (ret == 0 && sps->temporal_mvp_enabled)
            {
              ret = rpivid_slice_bit(
                &reader, &slice->slice_temporal_mvp_enabled);
            }
          if (ret < 0)
            {
              return ret;
            }
          slice->pic_order_cnt_lsb = (uint16_t)value;
        }

      if (sps->sample_adaptive_offset_enabled)
        {
          ret = rpivid_slice_bit(&reader, &slice->sao_luma);
          if (ret == 0 && sps->chroma_format_idc != 0)
            {
              ret = rpivid_slice_bit(&reader, &slice->sao_chroma);
            }
          if (ret < 0)
            {
              return ret;
            }
        }

      if (slice->slice_type == 1u || slice->slice_type == 0u)
        {
          uint32_t l0_minus1 = pps->num_ref_idx_l0_default_active_minus1;
          uint32_t l1_minus1 = pps->num_ref_idx_l1_default_active_minus1;
          bool bipred = slice->slice_type == 0u;
          uint32_t used_refs =
            rpivid_slice_used_refs(&slice->short_term_ref_pic_set) +
            rpivid_slice_used_long_term_refs(slice);

          ret = rpivid_slice_bit(&reader,
                                 &slice->num_ref_idx_active_override);
          if (ret == 0 && slice->num_ref_idx_active_override)
            {
              ret = rpivid_slice_ue(&reader, &ue);
              if (ret == 0 && ue > 14u)
                {
                  ret = -ERANGE;
                }
              if (ret == 0)
                {
                  l0_minus1 = ue;
                }
              if (ret == 0 && bipred)
                {
                  ret = rpivid_slice_ue(&reader, &ue);
                  if (ret == 0 && ue > 14u)
                    {
                      ret = -ERANGE;
                    }
                  if (ret == 0)
                    {
                      l1_minus1 = ue;
                    }
                }
            }
          if (ret < 0)
            {
              return ret;
            }
          slice->num_ref_idx_l0_active_minus1 = (uint8_t)l0_minus1;
          slice->num_ref_idx_l1_active_minus1 =
            bipred ? (uint8_t)l1_minus1 : 0;
          if (used_refs == 0 || l0_minus1 + 1u > used_refs ||
              (bipred && l1_minus1 + 1u > used_refs))
            {
              return -EINVAL;
            }

          if (pps->lists_modification_present && used_refs > 1u)
            {
              uint32_t entry_bits = rpivid_slice_ceil_log2(used_refs);

              ret = rpivid_slice_bit(
                &reader, &slice->ref_pic_list_modification_l0_flag);
              if (ret == 0 && slice->ref_pic_list_modification_l0_flag)
                {
                  for (uint32_t entry_index = 0;
                       entry_index <= l0_minus1; entry_index++)
                    {
                      ret = rpivid_slice_bits(&reader, entry_bits, &value);
                      if (ret == 0 && value >= used_refs)
                        {
                          ret = -ERANGE;
                        }
                      if (ret < 0)
                        {
                          break;
                        }
                      slice->list_entry_l0[entry_index] = (uint8_t)value;
                    }
                }
              if (ret == 0 && bipred)
                {
                  ret = rpivid_slice_bit(
                    &reader, &slice->ref_pic_list_modification_l1_flag);
                  if (ret == 0 &&
                      slice->ref_pic_list_modification_l1_flag)
                    {
                      for (uint32_t entry_index = 0;
                           entry_index <= l1_minus1; entry_index++)
                        {
                          ret = rpivid_slice_bits(&reader, entry_bits,
                                                  &value);
                          if (ret == 0 && value >= used_refs)
                            {
                              ret = -ERANGE;
                            }
                          if (ret < 0)
                            {
                              break;
                            }
                          slice->list_entry_l1[entry_index] = (uint8_t)value;
                        }
                    }
                }
              if (ret < 0)
                {
                  return ret;
                }
            }
          if (bipred)
            {
              ret = rpivid_slice_bit(&reader, &slice->mvd_l1_zero_flag);
              if (ret < 0)
                {
                  return ret;
                }
            }
          if (pps->cabac_init_present)
            {
              ret = rpivid_slice_bit(&reader, &slice->cabac_init_flag);
              if (ret < 0)
                {
                  return ret;
                }
            }
          slice->collocated_from_l0_flag = true;
          if (slice->slice_temporal_mvp_enabled)
            {
              uint32_t selected_minus1;

              if (bipred)
                {
                  ret = rpivid_slice_bit(
                    &reader, &slice->collocated_from_l0_flag);
                  if (ret < 0)
                    {
                      return ret;
                    }
                }
              selected_minus1 = slice->collocated_from_l0_flag ?
                                l0_minus1 : l1_minus1;
              if (selected_minus1 > 0u)
                {
                  ret = rpivid_slice_ue(&reader, &ue);
                  if (ret == 0 && ue > selected_minus1)
                    {
                      ret = -ERANGE;
                    }
                  if (ret < 0)
                    {
                      return ret;
                    }
                  slice->collocated_ref_idx = (uint8_t)ue;
                }
            }
          if ((!bipred && pps->weighted_pred) ||
              (bipred && pps->weighted_bipred))
            {
              ret = rpivid_slice_pred_weight_tables(
                &reader, sps, slice, l0_minus1 + 1u,
                bipred ? l1_minus1 + 1u : 0u);
              if (ret < 0)
                {
                  return ret;
                }
            }
          ret = rpivid_slice_ue(&reader, &ue);
          if (ret == 0 && ue > 4u)
            {
              ret = -ERANGE;
            }
          if (ret < 0)
            {
              return ret;
            }
          slice->five_minus_max_num_merge_cand = (uint8_t)ue;
        }
      {
        int32_t delta;
        int32_t slice_qp;

        ret = rpivid_slice_se(&reader, &delta);
        if (ret == 0)
          {
            slice_qp = 26 + pps->init_qp_minus26 + delta;
            if (slice_qp < 0 || slice_qp > 51)
              {
                ret = -ERANGE;
              }
            else
              {
                slice->slice_qp_delta = (int8_t)delta;
              }
          }
        if (ret < 0)
          {
            return ret;
          }
      }
      if (pps->slice_chroma_qp_offsets_present)
        {
          ret = rpivid_slice_offsets(&reader, 12, &slice->cb_qp_offset);
          if (ret == 0)
            {
              ret = rpivid_slice_offsets(&reader, 12, &slice->cr_qp_offset);
            }
          if (ret < 0)
            {
              return ret;
            }
        }

      slice->deblocking_filter_disabled = pps->deblocking_filter_disabled;
      slice->beta_offset_div2 = pps->beta_offset_div2;
      slice->tc_offset_div2 = pps->tc_offset_div2;
      if (pps->deblocking_filter_override_enabled)
        {
          ret = rpivid_slice_bit(&reader,
                                 &slice->deblocking_filter_disabled);
          if (ret == 0 && !slice->deblocking_filter_disabled)
            {
              ret = rpivid_slice_offsets(&reader, 6,
                                         &slice->beta_offset_div2);
              if (ret == 0)
                {
                  ret = rpivid_slice_offsets(&reader, 6,
                                             &slice->tc_offset_div2);
                }
            }
          if (ret < 0)
            {
              return ret;
            }
        }
      if (pps->loop_filter_across_slices_enabled &&
          (slice->sao_luma || slice->sao_chroma ||
           !slice->deblocking_filter_disabled))
        {
          ret = rpivid_slice_bit(&reader,
                                 &slice->loop_filter_across_slices);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  if (pps->tiles_enabled || pps->entropy_coding_sync_enabled)
    {
      ret = rpivid_slice_ue(&reader, &ue);
      if (ret == 0 && ue > BCM2711_RPIVID_HEVC_MAX_ENTRY_POINTS)
        {
          ret = -ENOTSUP;
        }
      if (ret < 0)
        {
          return ret;
        }
      slice->num_entry_point_offsets = (uint16_t)ue;
      if (ue != 0)
        {
          ret = rpivid_slice_ue(&reader, &offset_len);
          if (ret < 0)
            {
              return ret;
            }
          if (offset_len > 31u)
            {
              return -ERANGE;
            }
          slice->entry_point_offset_len_minus1 = (uint8_t)offset_len;
          for (index = 0; index < ue; index++)
            {
              ret = rpivid_slice_bits(&reader,
                                      (unsigned int)offset_len + 1u,
                                      &value);
              if (ret < 0)
                {
                  return ret;
                }
              if (value > UINT32_MAX)
                {
                  return -EOVERFLOW;
                }
              slice->entry_point_offset_minus1[index] = (uint32_t)value;
            }
        }
    }
  if (pps->slice_segment_header_extension_present)
    {
      return -ENOTSUP;
    }

  /* byte_alignment(): one stop bit followed by zeroes to byte boundary. */
  ret = rpivid_slice_bit(&reader, &bit);
  if (ret < 0 || !bit)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  while (reader.bits_left != 0)
    {
      ret = rpivid_slice_bit(&reader, &bit);
      if (ret < 0 || bit)
        {
          return ret < 0 ? ret : -EINVAL;
        }
    }
  if (reader.position >= reader.size)
    {
      return -EINVAL;
    }
  slice->data_byte_offset = (uint32_t)(2u + reader.position);
  slice->bit_size = (uint64_t)nal_size * 8u;
  return 0;
}

int bcm2711_rpivid_hevc_slice_parse(
  const uint8_t *nal, size_t nal_size,
  const struct bcm2711_rpivid_hevc_sps_s *sps,
  const struct bcm2711_rpivid_hevc_pps_s *pps,
  struct bcm2711_rpivid_hevc_slice_s *slice)
{
  struct bcm2711_rpivid_hevc_slice_s local;
  uint8_t temporal_id_plus1;
  int ret;

  if (nal == NULL || sps == NULL || pps == NULL || slice == NULL ||
      nal_size < 4 || nal_size > BCM2711_RPIVID_HEVC_SPS_MAX_INPUT ||
      pps->sps_id != sps->sps_id)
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
  if (!rpivid_slice_defined_vcl(local.nal_unit_type))
    {
      return -ENOTSUP;
    }
  local.layer_id = (uint8_t)(((nal[0] & 1u) << 5) | (nal[1] >> 3));
  local.temporal_id_plus1 = temporal_id_plus1;

  ret = rpivid_slice_parse_header(nal, nal_size, sps, pps, &local);
  if (ret == -ENODATA)
    {
      ret = -EINVAL;
    }
  if (ret < 0)
    {
      return ret;
    }
  *slice = local;
  return 0;
}
