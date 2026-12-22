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
  bool sao_luma;
  bool sao_chroma;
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
  bit(&w, c->no_output_prior);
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
      if (sps->sample_adaptive_offset_enabled)
        {
          bit(&w, c->sao_luma);
          if (sps->chroma_format_idc != 0)
            {
              bit(&w, c->sao_chroma);
            }
        }
      if (c->slice_type == 2)
        {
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
              (c->sao_luma || c->sao_chroma || !c->deblock_disabled))
            {
              bit(&w, c->loop_filter);
            }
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
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s slice;
  struct bcm2711_rpivid_hevc_slice_s sentinel;
  struct slice_config_s config;
  uint8_t nal[128];
  size_t size;

  assert(bcm2711_rpivid_hevc_sps_parse(g_sps, sizeof(g_sps), &sps) == 0);
  assert(bcm2711_rpivid_hevc_pps_parse(g_pps, sizeof(g_pps), &sps, &pps) == 0);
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
  REJECT_SLICE(config.slice_type = 1, -ENOTSUP);
  REJECT_SLICE(config.pps_id = 1, -EINVAL);
  REJECT_SLICE(config.qp_delta = 29, -ERANGE);
  REJECT_SLICE(config.cb_qp = 13, -ERANGE);
  REJECT_SLICE(config.beta = 7, -ERANGE);
  REJECT_SLICE(config.entry_points = 17, -ENOTSUP);
  REJECT_SLICE(config.entry_points = 1; config.entry_len_minus1 = 32,
               -ERANGE);
  REJECT_SLICE(config.alignment_stop = false, -EINVAL);
  REJECT_SLICE(config.include_data = false, -EINVAL);
  REJECT_SLICE(config.nal_type = 1, -ENOTSUP);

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
