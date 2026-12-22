/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_slice.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Baseline slice_segment_header parser following ITU-T H.265 7.3.6.1 for
 * independent IDR I-slices. Dependent slices and syntax outside this decoder
 * subset are rejected.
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
  int ret = rpivid_slice_ue(reader, &code);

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
  if (ret == 0)
    {
      /* Both accepted IDR NAL types are IRAP and carry this bit even for a
       * subsequent slice segment in the picture. */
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
      if (ue != 2u)
        {
          return -ENOTSUP;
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

      /* IDR_W_RADL/IDR_N_LP carry no POC or reference-picture-set syntax. */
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
  if (local.nal_unit_type != BCM2711_RPIVID_HEVC_NAL_IDR_W_RADL &&
      local.nal_unit_type != BCM2711_RPIVID_HEVC_NAL_IDR_N_LP)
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
