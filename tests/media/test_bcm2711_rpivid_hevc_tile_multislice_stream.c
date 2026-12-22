/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_job_runner.h"
#include "drivers/media/bcm2711_rpivid_hevc_prob.h"

#define MAX_FILE 4096u
#define MAX_NALS 16u

struct nal_s
{
  uint8_t data[512];
  size_t size;
};

bool up_interrupt_context(void)
{
  return false;
}

static int fake_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  (void)context;
  assert(buffer != NULL && bytes > 0 && (bytes & 63u) == 0);
  return 0;
}

static size_t split_annexb(const uint8_t *file, size_t size,
                           struct nal_s *nals, size_t capacity)
{
  size_t starts[MAX_NALS];
  size_t prefix[MAX_NALS];
  size_t count = 0;

  for (size_t position = 0; position + 3u <= size; )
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
  for (size_t i = 0; i < count; i++)
    {
      size_t end = i + 1u < count ? starts[i + 1u] - prefix[i + 1u] : size;
      assert(end > starts[i] && end - starts[i] <= sizeof(nals[i].data));
      nals[i].size = end - starts[i];
      memcpy(nals[i].data, file + starts[i], nals[i].size);
    }
  return count;
}

static uint32_t command_offset(const uint8_t *data, unsigned int index)
{
  size_t offset = index * 8u;
  return (uint32_t)data[offset] | ((uint32_t)data[offset + 1u] << 8) |
         ((uint32_t)data[offset + 2u] << 16) |
         ((uint32_t)data[offset + 3u] << 24);
}

static uint32_t command_value(const uint8_t *data, unsigned int index)
{
  size_t offset = index * 8u + 4u;
  return (uint32_t)data[offset] | ((uint32_t)data[offset + 1u] << 8) |
         ((uint32_t)data[offset + 2u] << 16) |
         ((uint32_t)data[offset + 3u] << 24);
}

int main(int argc, char **argv)
{
  static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT) uint8_t commands[2048];
  static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT) uint8_t small[512];
  static const struct bcm2711_rpivid_command_ops_s ops = { .flush = fake_flush };
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s slices[4];
  struct bcm2711_rpivid_hevc_slice_packet_s packets[4];
  struct bcm2711_rpivid_hevc_picture_plan_s plan;
  struct bcm2711_rpivid_phase1_plan_s phase1;
  struct bcm2711_rpivid_phase2_plan_s phase2;
  struct bcm2711_rpivid_phase1_scratch_s scratch;
  struct bcm2711_rpivid_phase2_output_s output;
  struct bcm2711_rpivid_phase2_aux_s aux;
  struct bcm2711_rpivid_command_s command;
  struct nal_s *sps_nal = NULL;
  struct nal_s *pps_nal = NULL;
  struct nal_s *slice_nals[4];
  struct nal_s nals[MAX_NALS];
  uint8_t file[MAX_FILE];
  FILE *input;
  size_t size;
  size_t count;
  uint32_t slice_count = 0;

  assert(argc == 2);
  input = fopen(argv[1], "rb");
  assert(input != NULL);
  size = fread(file, 1, sizeof(file), input);
  assert(ferror(input) == 0 && feof(input) && size < sizeof(file));
  fclose(input);
  count = split_annexb(file, size, nals, MAX_NALS);
  for (size_t i = 0; i < count; i++)
    {
      unsigned int type = (nals[i].data[0] >> 1) & 0x3fu;

      if (type == 33) sps_nal = &nals[i];
      if (type == 34) pps_nal = &nals[i];
    }
  assert(sps_nal != NULL && pps_nal != NULL);
  assert(bcm2711_rpivid_hevc_sps_parse(sps_nal->data, sps_nal->size,
                                       &sps) == 0);
  assert(bcm2711_rpivid_hevc_pps_parse(pps_nal->data, pps_nal->size,
                                       &sps, &pps) == 0);
  assert(sps.width == 512 && sps.height == 256 && sps.log2_ctb_size == 6);
  assert(pps.tiles_enabled && !pps.entropy_coding_sync_enabled &&
         pps.num_tile_columns_minus1 == 1 &&
         pps.num_tile_rows_minus1 == 1 &&
         pps.tile_column_width[0] == 4 && pps.tile_column_width[1] == 4 &&
         pps.tile_row_height[0] == 2 && pps.tile_row_height[1] == 2);
  for (size_t i = 0; i < count; i++)
    {
      unsigned int type = (nals[i].data[0] >> 1) & 0x3fu;

      if (type == 19 || type == 20)
        {
          assert(slice_count < 4);
          assert(bcm2711_rpivid_hevc_slice_parse(
                   nals[i].data, nals[i].size, &sps, &pps,
                   &slices[slice_count]) == 0);
          slice_nals[slice_count] = &nals[i];
          packets[slice_count].slice = &slices[slice_count];
          packets[slice_count].nal = nals[i].data;
          packets[slice_count].dma_address =
            UINT64_C(0x200000) + (uint64_t)slice_count * 0x1000;
          slice_count++;
        }
    }
  assert(slice_count == 4 && slices[0].first_slice_segment_in_pic &&
         slices[0].slice_segment_address == 0 &&
         slices[1].slice_segment_address == 4 &&
         slices[2].slice_segment_address == 16 &&
         slices[3].slice_segment_address == 20);
  for (unsigned int i = 0; i < 4; i++)
    {
      assert(slices[i].num_entry_point_offsets == 0 &&
             slices[i].data_byte_offset == 5 && slices[i].bit_size == 168);
      if (i != 0)
        {
          assert(!slices[i].first_slice_segment_in_pic);
        }
    }
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, packets, 4) == 240);

  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &ops, NULL, commands,
                                           UINT64_C(0x100000),
                                           sizeof(commands)) == 0);
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 4, &plan) == 0);
  assert(command.count == 240 && plan.commands == 240 && plan.slices == 4 &&
         plan.ctb_width == 8 && plan.ctb_height == 4 &&
         plan.final_status == UINT32_C(0x000c00e1));

  static const uint32_t starts[4] = { 0, 4, 0x20000, 0x20004 };
  static const uint32_t ends[4] = { 0x10003, 0x10007, 0x30003, 0x30007 };
  static const uint32_t modes[4] = {
    UINT32_C(0xffff), UINT32_C(0x2ffff),
    UINT32_C(0x4ffff), UINT32_C(0x6ffff)
  };
  static const unsigned int bases[4] = { 0, 60, 120, 180 };

  for (unsigned int i = 0; i < 4; i++)
    {
      unsigned int base = bases[i];

      assert(command_offset(commands, base) == BCM2711_RPIVID_CMD_REG_BFBASE &&
             command_value(commands, base) ==
               UINT32_C(0x8000) + i * UINT32_C(0x40) &&
             command_offset(commands, base + 44u) ==
               BCM2711_RPIVID_CMD_REG_SLICECMDS &&
             command_value(commands, base + 44u) ==
               (3u | (i << 8)) &&
             command_offset(commands, base + 51u) ==
               BCM2711_RPIVID_CMD_REG_SLICESTART &&
             command_value(commands, base + 51u) == starts[i] &&
             command_offset(commands, base + 52u) ==
               BCM2711_RPIVID_CMD_REG_TILESTART &&
             command_value(commands, base + 52u) == starts[i] &&
             command_offset(commands, base + 53u) ==
               BCM2711_RPIVID_CMD_REG_TILEEND &&
             command_value(commands, base + 53u) == ends[i] &&
             command_offset(commands, base + 54u) ==
               BCM2711_RPIVID_CMD_REG_BEGINTILEEND &&
             command_value(commands, base + 54u) == ends[i] &&
             command_offset(commands, base + 57u) ==
               BCM2711_RPIVID_CMD_REG_MODE &&
             command_value(commands, base + 57u) == modes[i] &&
             command_offset(commands, base + 58u) ==
               BCM2711_RPIVID_CMD_REG_CONTROL &&
             command_value(commands, base + 58u) == starts[i]);
    }
  assert(command_value(commands, 59) == UINT32_C(0x00040061) &&
         command_value(commands, 119) == UINT32_C(0x000400e1) &&
         command_value(commands, 179) == UINT32_C(0x000c0061) &&
         command_value(commands, 239) == UINT32_C(0x000c00e1));

  assert(bcm2711_rpivid_command_seal(&command) == 0);
  scratch.pu_address = UINT64_C(0x300000);
  scratch.coeff_address = UINT64_C(0x310000);
  scratch.pu_size = 4096;
  scratch.coeff_size = 4096;
  scratch.pic_height_in_ctbs_y = 4;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &phase1) == 0);
  assert(phase1.cmd_count == 240);
  output.address = UINT64_C(0x400000);
  output.size = 196608;
  output.column_bytes = 384;
  aux.address = UINT64_C(0x410000);
  aux.size = 4096;
  assert(bcm2711_rpivid_phase2_prepare(&sps, &pps, &slices[0], &phase1,
                                       &output, &aux, &phase2) == 0);
  assert(phase2.count == 80 && phase2.num_rows == 4);
  assert(bcm2711_rpivid_command_reset(&command) == 0);

  slices[1].slice_segment_address = 0;
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, packets, 4) == 0 &&
         bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 4, &plan) == -EINVAL &&
         command.count == 0);
  slices[1].slice_segment_address = 4;
  slices[1].first_slice_segment_in_pic = true;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 4, &plan) == -EINVAL &&
         command.count == 0);
  slices[1].first_slice_segment_in_pic = false;
  slices[1].slice_segment_address = 0;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 4, &plan) == -EINVAL &&
         command.count == 0);
  slices[1].slice_segment_address = 4;
  slices[0].num_entry_point_offsets = 1;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 4, &plan) == -EINVAL &&
         command.count == 0);
  slices[0].num_entry_point_offsets = 0;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 0, &plan) == -EINVAL &&
         command.count == 0);
  assert(bcm2711_rpivid_command_close(&command) == 0);

  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &ops, NULL, small,
                                           UINT64_C(0x100000),
                                           sizeof(small)) == 0);
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 4, &plan) == -ENOSPC &&
         command.count == 0);
  assert(bcm2711_rpivid_command_close(&command) == 0);

  struct bcm2711_rpivid_hevc_slice_s pair_slices[2];
  struct bcm2711_rpivid_hevc_slice_packet_s pair_packets[2];

  pair_slices[0] = slices[0];
  pair_slices[0].num_entry_point_offsets = 1;
  pair_slices[1] = slices[2];
  pair_slices[1].num_entry_point_offsets = 1;
  pair_packets[0].slice = &pair_slices[0];
  pair_packets[0].nal = slice_nals[0]->data;
  pair_packets[0].dma_address = UINT64_C(0x200000);
  pair_packets[1].slice = &pair_slices[1];
  pair_packets[1].nal = slice_nals[2]->data;
  pair_packets[1].dma_address = UINT64_C(0x204000);
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, pair_packets, 2) == 136);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &ops, NULL, commands,
                                           UINT64_C(0x100000),
                                           sizeof(commands)) == 0);
  pair_slices[0].num_entry_point_offsets = 0;
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, pair_packets, 2) == 0 &&
         bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, pair_packets, 2, &plan) == -EINVAL &&
         command.count == 0);
  pair_slices[0].num_entry_point_offsets = 1;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, pair_packets, 2, &plan) == 0 &&
         command.count == 136);
  assert(command_value(commands, 59) == UINT32_C(0x00040062) &&
         command_value(commands, 60) == BCM2711_RPIVID_HEVC_PROB_RELOAD &&
         command_offset(commands, 61) == BCM2711_RPIVID_CMD_REG_TILESTART &&
         command_value(commands, 61) == 4 &&
         command_value(commands, 65) == UINT32_C(0x0002ffff) &&
         command_offset(commands, 66) == BCM2711_RPIVID_CMD_REG_CONTROL &&
         command_value(commands, 66) == 4 &&
         command_value(commands, 67) == UINT32_C(0x000400e1) &&
         command_value(commands, 127) == UINT32_C(0x000c0062) &&
         command_value(commands, 128) == BCM2711_RPIVID_HEVC_PROB_RELOAD &&
         command_value(commands, 133) == UINT32_C(0x0006ffff) &&
         command_value(commands, 135) == UINT32_C(0x000c00e1));
  assert(bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_command_close(&command) == 0);

  struct bcm2711_rpivid_hevc_slice_s dependent_slice = slices[1];
  struct bcm2711_rpivid_hevc_slice_packet_s dependent_packets[2];

  dependent_slice.dependent_slice_segment = true;
  dependent_slice.slice_type = 0;
  dependent_slice.slice_segment_address = 1;
  dependent_slice.num_entry_point_offsets = 0;
  dependent_packets[0].slice = &slices[0];
  dependent_packets[0].nal = slice_nals[0]->data;
  dependent_packets[0].dma_address = UINT64_C(0x200000);
  dependent_packets[1].slice = &dependent_slice;
  dependent_packets[1].nal = slice_nals[1]->data;
  dependent_packets[1].dma_address = UINT64_C(0x201000);
  pps.dependent_slice_segments_enabled = true;
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, dependent_packets, 2) == 102);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &ops, NULL, commands,
                                           UINT64_C(0x100000),
                                           sizeof(commands)) == 0);
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, dependent_packets, 2, &plan) == 0 &&
         command.count == 102);
  assert(command_offset(commands, 59) == BCM2711_RPIVID_CMD_REG_STATUS &&
         command_value(commands, 59) == 1 &&
         command_offset(commands, 64) == BCM2711_RPIVID_CMD_REG_SLICECMDS &&
         command_value(commands, 64) == UINT32_C(0x103) &&
         command_offset(commands, 71) == BCM2711_RPIVID_CMD_REG_SLICESTART &&
         command_value(commands, 71) == 0 &&
         command_offset(commands, 72) == BCM2711_RPIVID_CMD_REG_TILESTART &&
         command_value(commands, 72) == 0 &&
         command_offset(commands, 73) == BCM2711_RPIVID_CMD_REG_TILEEND &&
         command_value(commands, 73) == UINT32_C(0x00010003) &&
         command_offset(commands, 74) == BCM2711_RPIVID_CMD_REG_SLICE &&
         command_offset(commands, 75) == BCM2711_RPIVID_CMD_REG_MODE &&
         command_value(commands, 75) == UINT32_C(0xffff) &&
         command_offset(commands, 76) == BCM2711_RPIVID_CMD_REG_CONTROL &&
         command_value(commands, 76) == 1 &&
         command_value(commands, 101) == UINT32_C(0x000c00e1));
  assert(bcm2711_rpivid_command_reset(&command) == 0);
  dependent_slice.slice_segment_address = 5;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, dependent_packets, 2, &plan) ==
           -EINVAL && command.count == 0);
  dependent_slice.slice_segment_address = 1;
  pps.dependent_slice_segments_enabled = false;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, dependent_packets, 2, &plan) ==
           -EINVAL && command.count == 0);
  assert(bcm2711_rpivid_command_close(&command) == 0);

  struct bcm2711_rpivid_hevc_slice_s second_independent = slices[1];
  struct bcm2711_rpivid_hevc_slice_packet_s independent_packets[2];

  second_independent.dependent_slice_segment = false;
  second_independent.slice_type = 2;
  second_independent.slice_segment_address = 1;
  second_independent.num_entry_point_offsets = 3;
  independent_packets[0] = packets[0];
  independent_packets[0].dma_address = UINT64_C(0x200000);
  independent_packets[1].slice = &second_independent;
  independent_packets[1].nal = slice_nals[1]->data;
  independent_packets[1].dma_address = UINT64_C(0x201000);
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, independent_packets, 2) == 144);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &ops, NULL, commands,
                                           UINT64_C(0x100000),
                                           sizeof(commands)) == 0);
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, independent_packets, 2, &plan) == 0 &&
         command.count == 144);
  assert(command_value(commands, 59) == 1 &&
         command_offset(commands, 111) == BCM2711_RPIVID_CMD_REG_SLICESTART &&
         command_value(commands, 111) == 1 &&
         command_offset(commands, 112) == BCM2711_RPIVID_CMD_REG_TILESTART &&
         command_value(commands, 112) == 0 &&
         command_value(commands, 114) == UINT32_C(0x00010003) &&
         command_value(commands, 118) == 1 &&
         command_value(commands, 143) == UINT32_C(0x000c00e1));
  assert(bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_command_close(&command) == 0);
  return 0;
}
