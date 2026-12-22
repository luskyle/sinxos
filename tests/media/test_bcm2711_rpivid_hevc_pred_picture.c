/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_job.h"
#include "drivers/media/bcm2711_rpivid_hevc_prob.h"

#define MAX_FILE 4096u
#define MAX_NALS 16u

struct nal_s
{
  uint8_t data[256];
  size_t size;
};

static _Alignas(64) uint8_t g_commands[32768];
static _Alignas(64) uint8_t g_bounce[4096];
static unsigned int g_flushes;

bool up_interrupt_context(void)
{
  return false;
}

static int fake_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  (void)context;
  assert(buffer != NULL && bytes != 0u && (bytes & 63u) == 0u);
  g_flushes++;
  return 0;
}

static const struct bcm2711_rpivid_command_ops_s g_command_ops =
{
  .flush = fake_flush
};

static uint32_t command_word(const uint8_t *commands, unsigned int index,
                             unsigned int word)
{
  const uint8_t *entry = commands + (size_t)index * 8u + word * 4u;

  return (uint32_t)entry[0] | ((uint32_t)entry[1] << 8) |
         ((uint32_t)entry[2] << 16) | ((uint32_t)entry[3] << 24);
}

static size_t split_annexb(const uint8_t *file, size_t size,
                           struct nal_s *nals, size_t capacity)
{
  size_t starts[MAX_NALS];
  size_t prefix[MAX_NALS];
  size_t count = 0;
  size_t position = 0;

  while (position + 3u <= size)
    {
      if (file[position] == 0u && file[position + 1u] == 0u &&
          file[position + 2u] == 1u)
        {
          assert(count < capacity);
          starts[count] = position + 3u;
          prefix[count++] = 3u;
          position += 3u;
        }
      else if (position + 4u <= size && file[position] == 0u &&
               file[position + 1u] == 0u && file[position + 2u] == 0u &&
               file[position + 3u] == 1u)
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

static void defaults(struct bcm2711_rpivid_hevc_dpb_config_s *config)
{
  memset(config, 0, sizeof(*config));
  config->surface_count = 3;
  for (uint32_t index = 0; index < config->surface_count; index++)
    {
      config->surface[index].address =
        UINT64_C(0x01000000) + (uint64_t)index * UINT64_C(0x00010000);
      config->surface[index].size = 12288;
      config->surface[index].aux_address =
        UINT64_C(0x01800000) + (uint64_t)index * UINT64_C(0x00001000);
      config->surface[index].aux_size = 256;
    }
}

static void test_b_picture(const char *path)
{
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s idr;
  struct bcm2711_rpivid_hevc_slice_s p;
  struct bcm2711_rpivid_hevc_slice_s b0;
  struct bcm2711_rpivid_hevc_slice_s b1;
  struct bcm2711_rpivid_hevc_slice_packet_s packets[2];
  struct bcm2711_rpivid_hevc_dpb_config_s config;
  struct bcm2711_rpivid_hevc_dpb_s dpb;
  struct bcm2711_rpivid_hevc_dpb_plan_s dpb_plan;
  struct bcm2711_rpivid_hevc_pred_picture_plan_s plan;
  struct bcm2711_rpivid_command_s command;
  struct bcm2711_rpivid_bitstream_bounce_s bounce;
  struct nal_s nals[MAX_NALS];
  struct nal_s *idr_nal = NULL;
  struct nal_s *type1[4] = { NULL, NULL, NULL, NULL };
  struct nal_s *b_nal[2] = { NULL, NULL };
  uint8_t file[MAX_FILE];
  uint32_t b_messages;
  uint32_t expected;
  unsigned int type1_count = 0u;
  size_t count;
  size_t size;
  FILE *input;

  input = fopen(path, "rb");
  assert(input != NULL);
  size = fread(file, 1, sizeof(file), input);
  assert(ferror(input) == 0 && feof(input) && size < sizeof(file));
  fclose(input);
  count = split_annexb(file, size, nals, MAX_NALS);
  {
    struct nal_s *sps_nal = NULL;
    struct nal_s *pps_nal = NULL;

    for (size_t index = 0; index < count; index++)
      {
        unsigned int type = (nals[index].data[0] >> 1) & 0x3fu;

        if (type == 33u) sps_nal = &nals[index];
        else if (type == 34u) pps_nal = &nals[index];
        else if (type == 20u && idr_nal == NULL) idr_nal = &nals[index];
        else if (type == 1u && type1_count < 4u)
          type1[type1_count++] = &nals[index];
      }
    assert(sps_nal != NULL && pps_nal != NULL && idr_nal != NULL &&
           type1_count == 4u);
    assert(bcm2711_rpivid_hevc_sps_parse(sps_nal->data, sps_nal->size,
                                         &sps) == 0);
    assert(bcm2711_rpivid_hevc_pps_parse(pps_nal->data, pps_nal->size, &sps,
                                         &pps) == 0);
  }
  assert(bcm2711_rpivid_hevc_slice_parse(idr_nal->data, idr_nal->size,
                                         &sps, &pps, &idr) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(type1[0]->data, type1[0]->size,
                                         &sps, &pps, &p) == 0);
  b_nal[0] = type1[2];
  b_nal[1] = type1[3];
  assert(bcm2711_rpivid_hevc_slice_parse(b_nal[0]->data, b_nal[0]->size,
                                         &sps, &pps, &b0) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(b_nal[1]->data, b_nal[1]->size,
                                         &sps, &pps, &b1) == 0);
  assert(b0.slice_type == 0u && b1.slice_type == 0u &&
         b0.pic_order_cnt_lsb == 2u && b1.pic_order_cnt_lsb == 2u &&
         b0.slice_temporal_mvp_enabled &&
         b0.num_entry_point_offsets == 1u &&
         b1.num_entry_point_offsets == 1u);

  defaults(&config);
  memset(&dpb, 0, sizeof(dpb));
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == 0 &&
         bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &idr,
                                         &dpb_plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &dpb_plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &p,
                                         &dpb_plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &dpb_plan) == 0);
  b_messages = 3u +
    (((uint32_t)b0.num_ref_idx_l0_active_minus1 + 1u) +
     ((uint32_t)b0.num_ref_idx_l1_active_minus1 + 1u)) *
    (pps.weighted_bipred ? 8u : 2u);
  expected = (56u + b_messages) * 2u + 2u * (8u + 4u) + 5u + 5u;
  packets[0] = (struct bcm2711_rpivid_hevc_slice_packet_s)
    { &b0, b_nal[0]->data, 0u };
  packets[1] = (struct bcm2711_rpivid_hevc_slice_packet_s)
    { &b1, b_nal[1]->data, 0u };
  assert(bcm2711_rpivid_hevc_pred_picture_command_count(
           &sps, &pps, packets, 2u, BCM2711_RPIVID_HEVC_SLICE_B) == expected);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, NULL,
                                           g_commands, UINT64_C(0x100000),
                                           sizeof(g_commands)) == 0 &&
         bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, UINT64_C(0x220000), sizeof(g_bounce)) == 0 &&
         bcm2711_rpivid_hevc_pred_picture_append(
           &command, &bounce, &dpb, &sps, &pps, packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_B, &dpb_plan, &plan) == 0);
  assert(plan.commands == expected && plan.slices == 2u &&
         plan.ctb_width == 4u && plan.ctb_height == 4u &&
         command.count == expected && dpb_plan.current_poc == 2 &&
         dpb_plan.current_slice_type == 0u &&
         command_word(g_commands, 44u, 0u) == UINT32_C(0x0060) &&
         command_word(g_commands, 44u, 1u) == b_messages &&
         command_word(g_commands, 56u + b_messages + 17u + 44u, 0u) ==
           UINT32_C(0x0060) &&
         command_word(g_commands, 56u + b_messages + 17u + 44u, 1u) ==
           (b_messages | UINT32_C(0x100)) &&
         command_word(g_commands, expected - 1u, 0u) == UINT32_C(0x0038));
  assert(bcm2711_rpivid_command_close(&command) == 0 &&
         bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);
  bcm2711_rpivid_hevc_dpb_close(&dpb);
}

int main(int argc, char **argv)
{
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_sps_s scale_sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_pps_s scale_pps;
  struct bcm2711_rpivid_hevc_pps_s tile_pps;
  struct bcm2711_rpivid_hevc_pps_s dep_pps;
  struct bcm2711_rpivid_hevc_pps_s tile_dep_pps;
  struct bcm2711_rpivid_hevc_slice_s idr;
  struct bcm2711_rpivid_hevc_slice_s p0;
  struct bcm2711_rpivid_hevc_slice_s p1;
  struct bcm2711_rpivid_hevc_slice_s bad;
  struct bcm2711_rpivid_hevc_slice_s dep_first;
  struct bcm2711_rpivid_hevc_slice_s dep_second;
  struct bcm2711_rpivid_hevc_slice_s dep_third;
  struct bcm2711_rpivid_hevc_slice_s dep_fourth;
  struct bcm2711_rpivid_hevc_slice_packet_s packets[2];
  struct bcm2711_rpivid_hevc_slice_packet_s tile_packets[2];
  struct bcm2711_rpivid_hevc_slice_packet_s dep_packets[4];
  struct bcm2711_rpivid_hevc_slice_packet_s tile_dep_packets[3];
  struct bcm2711_rpivid_hevc_dpb_config_s config;
  struct bcm2711_rpivid_hevc_dpb_s dpb;
  struct bcm2711_rpivid_hevc_dpb_plan_s dpb_plan;
  struct bcm2711_rpivid_hevc_pred_picture_plan_s plan;
  struct bcm2711_rpivid_command_s command;
  struct bcm2711_rpivid_bitstream_bounce_s bounce;
  struct nal_s nals[MAX_NALS];
  struct nal_s *idr_nal = NULL;
  struct nal_s *p_nal[4] = { NULL, NULL, NULL, NULL };
  uint8_t file[MAX_FILE];
  uint32_t expected;
  size_t count;
  size_t size;
  FILE *input;

  assert(argc == 2 || argc == 3);
  input = fopen(argv[1], "rb");
  assert(input != NULL);
  size = fread(file, 1, sizeof(file), input);
  assert(ferror(input) == 0 && feof(input) && size < sizeof(file));
  fclose(input);
  count = split_annexb(file, size, nals, MAX_NALS);
  {
    struct nal_s *sps_nal = NULL;
    struct nal_s *pps_nal = NULL;
    unsigned int p_count = 0;

    for (size_t index = 0; index < count; index++)
      {
        unsigned int type = (nals[index].data[0] >> 1) & 0x3fu;

        if (type == 33u) sps_nal = &nals[index];
        else if (type == 34u) pps_nal = &nals[index];
        else if (type == 20u && idr_nal == NULL) idr_nal = &nals[index];
        else if (type == 1u && p_count < 2u) p_nal[p_count++] = &nals[index];
      }
    assert(sps_nal != NULL && pps_nal != NULL && idr_nal != NULL &&
           p_nal[0] != NULL && p_nal[1] != NULL);
    assert(bcm2711_rpivid_hevc_sps_parse(sps_nal->data, sps_nal->size,
                                         &sps) == 0);
    assert(bcm2711_rpivid_hevc_pps_parse(pps_nal->data, pps_nal->size, &sps,
                                         &pps) == 0);
  }
  assert(bcm2711_rpivid_hevc_slice_parse(idr_nal->data, idr_nal->size,
                                         &sps, &pps, &idr) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(p_nal[0]->data, p_nal[0]->size,
                                         &sps, &pps, &p0) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(p_nal[1]->data, p_nal[1]->size,
                                         &sps, &pps, &p1) == 0);
  assert(sps.width == 256u && sps.height == 256u &&
         pps.entropy_coding_sync_enabled && !pps.tiles_enabled &&
         idr.slice_type == 2u && p0.slice_type == 1u &&
         p1.slice_type == 1u && p0.slice_segment_address == 0u &&
         p1.slice_segment_address == 8u && p0.num_entry_point_offsets == 1u &&
         p1.num_entry_point_offsets == 1u);

  defaults(&config);
  memset(&dpb, 0, sizeof(dpb));
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == 0 &&
         bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &idr,
                                         &dpb_plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &dpb_plan) == 0);

  packets[0] = (struct bcm2711_rpivid_hevc_slice_packet_s)
    { &p0, p_nal[0]->data, 0u };
  packets[1] = (struct bcm2711_rpivid_hevc_slice_packet_s)
    { &p1, p_nal[1]->data, 0u };
  expected = (56u + 11u) * 2u + 2u * (8u + 4u) + 5u + 5u;
  assert(expected == 168u);
  assert(bcm2711_rpivid_hevc_pred_picture_command_count(
           &sps, &pps, packets, 2u, BCM2711_RPIVID_HEVC_SLICE_P) == expected);

  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, NULL,
                                           g_commands, UINT64_C(0x100000),
                                           sizeof(g_commands)) == 0 &&
         bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, UINT64_C(0x200000), sizeof(g_bounce)) == 0);
  assert(bcm2711_rpivid_hevc_pred_picture_append(
           &command, &bounce, &dpb, &sps, &pps, packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P, &dpb_plan, &plan) == 0);
  assert(plan.commands == 168u && plan.slices == 2u &&
         plan.ctb_width == 4u && plan.ctb_height == 4u &&
         command.count == 168u && dpb.generation == 1u &&
         dpb_plan.current_slot == 1u && dpb_plan.current_poc == 1u &&
         dpb_plan.l0_count == 1u && dpb_plan.l0[0] == 0u &&
         command_word(g_commands, 44u, 0u) == UINT32_C(0x0060) &&
         command_word(g_commands, 44u, 1u) == 11u &&
         command_word(g_commands, 62u, 0u) == UINT32_C(0x0064) &&
         command_word(g_commands, 62u, 1u) == 3u &&
         command_word(g_commands, 128u, 0u) == UINT32_C(0x0060) &&
         command_word(g_commands, 128u, 1u) == UINT32_C(0x10b) &&
         command_word(g_commands, 167u, 0u) == UINT32_C(0x0038) &&
         command_word(g_commands, 167u, 1u) == plan.final_status);
  assert(bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_command_close(&command) == 0 &&
         bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);

  packets[0].dma_address = UINT64_C(0x200000);
  packets[1].dma_address = UINT64_C(0x200100);

  bad = p1;
  bad.temporal_id_plus1 = 2u;
  assert(bcm2711_rpivid_hevc_pred_picture_command_count(
           &sps, &pps, packets, 2u, BCM2711_RPIVID_HEVC_SLICE_P) == expected);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, NULL,
                                           g_commands, UINT64_C(0x100000),
                                           sizeof(g_commands)) == 0 &&
         bcm2711_rpivid_hevc_pred_picture_append(
           &command, NULL, &dpb, &sps, &pps, packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P, &dpb_plan, &plan) == 0 &&
         bcm2711_rpivid_command_reset(&command) == 0);
  packets[1].slice = &bad;
  assert(bcm2711_rpivid_hevc_pred_picture_append(
           &command, NULL, &dpb, &sps, &pps, packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P, &dpb_plan, &plan) == -EINVAL &&
         command.count == 0u);
  packets[1].slice = &p1;
  bad = p1;
  bad.num_entry_point_offsets = 0u;
  packets[1].slice = &bad;
  assert(bcm2711_rpivid_hevc_pred_picture_command_count(
           &sps, &pps, packets, 2u, BCM2711_RPIVID_HEVC_SLICE_P) == 0u &&
         bcm2711_rpivid_hevc_pred_picture_append(
           &command, NULL, &dpb, &sps, &pps, packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P, &dpb_plan, &plan) == -EINVAL);
  bad = p1;
  bad.dependent_slice_segment = true;
  packets[1].slice = &bad;
  assert(bcm2711_rpivid_hevc_pred_picture_command_count(
           &sps, &pps, packets, 2u, BCM2711_RPIVID_HEVC_SLICE_P) == 0u &&
         bcm2711_rpivid_hevc_pred_picture_append(
           &command, NULL, &dpb, &sps, &pps, packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P, &dpb_plan, &plan) == -EINVAL);
  bad = p1;
  bad.nal_unit_type = BCM2711_RPIVID_HEVC_NAL_RASL_N;
  packets[1].slice = &bad;
  assert(bcm2711_rpivid_hevc_pred_picture_command_count(
           &sps, &pps, packets, 2u, BCM2711_RPIVID_HEVC_SLICE_P) == 0u &&
         bcm2711_rpivid_hevc_pred_picture_append(
           &command, NULL, &dpb, &sps, &pps, packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P, &dpb_plan, &plan) == -ENOTSUP);
  packets[1].slice = &p1;
  assert(bcm2711_rpivid_hevc_pred_picture_command_count(
           &sps, &pps, packets, 2u, BCM2711_RPIVID_HEVC_SLICE_B) == 0u);
  assert(bcm2711_rpivid_command_close(&command) == 0);

  scale_sps = sps;
  scale_pps = pps;
  scale_sps.scaling_list_enabled = true;
  memset(&scale_sps.scaling_list, 20, sizeof(scale_sps.scaling_list));
  scale_pps.scaling_list = scale_sps.scaling_list;
  assert(bcm2711_rpivid_hevc_pred_picture_command_count(
           &scale_sps, &scale_pps, packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P) == 1184u);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, NULL,
                                           g_commands, UINT64_C(0x100000),
                                           sizeof(g_commands)) == 0 &&
         bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, UINT64_C(0x210000), sizeof(g_bounce)) == 0 &&
         bcm2711_rpivid_hevc_pred_picture_append(
           &command, &bounce, &dpb, &scale_sps, &scale_pps, packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P, &dpb_plan, &plan) == 0);
  assert(plan.commands == 1184u && command.count == 1184u &&
         command_word(g_commands, 59u, 0u) == UINT32_C(0x2000) &&
         command_word(g_commands, 1074u, 0u) == UINT32_C(0x2fdc) &&
         command_word(g_commands, 1144u, 0u) == UINT32_C(0x0060) &&
         command_word(g_commands, 1144u, 1u) == UINT32_C(0x10b) &&
         command_word(g_commands, 1183u, 0u) == UINT32_C(0x0038));
  assert(bcm2711_rpivid_command_close(&command) == 0 &&
         bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);

  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(
           &command, &g_command_ops, NULL, g_commands, UINT64_C(0x100000),
           ((expected - 1u) / 8u) * 64u) == 0 &&
         bcm2711_rpivid_hevc_pred_picture_append(
           &command, NULL, &dpb, &sps, &pps, packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P, &dpb_plan, &plan) == -ENOSPC &&
         command.count == 0u);
  assert(bcm2711_rpivid_command_close(&command) == 0);

  dep_pps = pps;
  dep_pps.dependent_slice_segments_enabled = true;
  dep_first = p0;
  dep_first.num_entry_point_offsets = 0u;
  dep_second = p1;
  dep_second.dependent_slice_segment = true;
  dep_second.slice_type = 0u;
  dep_second.slice_segment_address = 4u;
  dep_second.num_entry_point_offsets = 0u;
  dep_third = dep_second;
  dep_third.slice_segment_address = 8u;
  dep_fourth = dep_second;
  dep_fourth.slice_segment_address = 12u;
  dep_packets[0] = packets[0];
  dep_packets[0].slice = &dep_first;
  dep_packets[1] = packets[1];
  dep_packets[1].slice = &dep_second;
  dep_packets[2] = packets[1];
  dep_packets[2].slice = &dep_third;
  dep_packets[3] = packets[1];
  dep_packets[3].slice = &dep_fourth;
  assert(bcm2711_rpivid_hevc_pred_picture_command_count(
           &sps, &pps, dep_packets, 4u,
           BCM2711_RPIVID_HEVC_SLICE_P) == 0u &&
         bcm2711_rpivid_hevc_pred_picture_append(
           &command, NULL, &dpb, &sps, &pps, dep_packets, 4u,
           BCM2711_RPIVID_HEVC_SLICE_P, &dpb_plan, &plan) == -EINVAL);
  assert(bcm2711_rpivid_hevc_pred_picture_command_count(
           &sps, &dep_pps, dep_packets, 4u,
           BCM2711_RPIVID_HEVC_SLICE_P) == 168u);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, NULL,
                                           g_commands, UINT64_C(0x100000),
                                           sizeof(g_commands)) == 0 &&
         bcm2711_rpivid_hevc_pred_picture_append(
           &command, NULL, &dpb, &sps, &dep_pps, dep_packets, 4u,
           BCM2711_RPIVID_HEVC_SLICE_P, &dpb_plan, &plan) == 0);
  assert(plan.commands == 168u && command.count == 168u &&
         command_word(g_commands, 77u, 0u) == UINT32_C(0x0060) &&
         command_word(g_commands, 77u, 1u) == UINT32_C(0x10b) &&
         command_word(g_commands, 95u, 0u) == UINT32_C(0x000c) &&
         command_word(g_commands, 96u, 0u) == UINT32_C(0x0030) &&
         command_word(g_commands, 109u, 0u) == UINT32_C(0x0060) &&
         command_word(g_commands, 109u, 1u) == UINT32_C(0x20b) &&
         command_word(g_commands, 167u, 0u) == UINT32_C(0x0038));
  assert(bcm2711_rpivid_command_close(&command) == 0);

  tile_pps = pps;
  tile_pps.entropy_coding_sync_enabled = false;
  tile_pps.tiles_enabled = true;
  tile_pps.num_tile_columns_minus1 = 1u;
  tile_pps.num_tile_rows_minus1 = 1u;
  tile_pps.tile_column_width[0] = 2u;
  tile_pps.tile_column_width[1] = 2u;
  tile_pps.tile_row_height[0] = 2u;
  tile_pps.tile_row_height[1] = 2u;
  bad = p1;
  bad.slice_segment_address = 8u;
  tile_packets[0] = packets[0];
  tile_packets[1] = packets[1];
  tile_packets[1].slice = &bad;
  assert(bcm2711_rpivid_hevc_pred_picture_command_count(
           &sps, &tile_pps, tile_packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P) == 152u);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, NULL,
                                           g_commands, UINT64_C(0x100000),
                                           sizeof(g_commands)) == 0 &&
         bcm2711_rpivid_hevc_pred_picture_append(
           &command, NULL, &dpb, &sps, &tile_pps, tile_packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P, &dpb_plan, &plan) == 0);
  assert(plan.commands == 152u && plan.ctb_width == 4u &&
         plan.ctb_height == 4u && command.count == 152u &&
         command_word(g_commands, 120u, 0u) == UINT32_C(0x0060) &&
         command_word(g_commands, 120u, 1u) == UINT32_C(0x10b) &&
         command_word(g_commands, 151u, 0u) == UINT32_C(0x0038));
  assert(bcm2711_rpivid_command_close(&command) == 0);

  tile_dep_pps = tile_pps;
  tile_dep_pps.dependent_slice_segments_enabled = true;
  dep_first = p0;
  dep_first.num_entry_point_offsets = 0u;
  dep_second = p1;
  dep_second.dependent_slice_segment = true;
  dep_second.slice_type = 0u;
  dep_second.slice_segment_address = 1u;
  dep_second.num_entry_point_offsets = 0u;
  dep_third = p1;
  dep_third.slice_segment_address = 8u;
  dep_third.num_entry_point_offsets = 1u;
  tile_dep_packets[0] = dep_packets[0];
  tile_dep_packets[0].slice = &dep_first;
  tile_dep_packets[1] = dep_packets[1];
  tile_dep_packets[2] = packets[1];
  tile_dep_packets[2].slice = &dep_third;
  assert(bcm2711_rpivid_hevc_pred_picture_command_count(
           &sps, &tile_dep_pps, tile_dep_packets, 3u,
           BCM2711_RPIVID_HEVC_SLICE_P) == 178u);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, NULL,
                                           g_commands, UINT64_C(0x100000),
                                           sizeof(g_commands)) == 0 &&
         bcm2711_rpivid_hevc_pred_picture_append(
           &command, NULL, &dpb, &sps, &tile_dep_pps, tile_dep_packets, 3u,
           BCM2711_RPIVID_HEVC_SLICE_P, &dpb_plan, &plan) == 0);
  assert(plan.commands == 178u && command.count == 178u &&
         command_word(g_commands, 72u, 0u) == UINT32_C(0x0060) &&
         command_word(g_commands, 72u, 1u) == UINT32_C(0x10b) &&
         command_word(g_commands, 89u, 0u) == UINT32_C(0x0014) &&
         command_word(g_commands, 90u, 0u) == UINT32_C(0x000c) &&
         command_word(g_commands, 91u, 0u) == UINT32_C(0x001c) &&
         command_word(g_commands, 146u, 0u) == UINT32_C(0x0060) &&
         command_word(g_commands, 177u, 0u) == UINT32_C(0x0038));
  assert(bcm2711_rpivid_command_close(&command) == 0);
  bcm2711_rpivid_hevc_dpb_close(&dpb);
  if (argc == 3)
    {
      test_b_picture(argv[2]);
    }
  return 0;
}
