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

struct fake_flush_s
{
  unsigned int calls;
  unsigned int fail_call;
};

bool up_interrupt_context(void)
{
  return false;
}

static int fake_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  struct fake_flush_s *fake = context;

  assert(buffer != NULL && bytes > 0 && (bytes & 63u) == 0);
  if (fake->calls++ == fake->fail_call)
    {
      return -EIO;
    }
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
  static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT) uint8_t commands[16384];
  static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT) uint8_t small[512];
  static _Alignas(BCM2711_RPIVID_BITSTREAM_ALIGNMENT) uint8_t bounce_data[128];
  static const struct bcm2711_rpivid_command_ops_s ops = { .flush = fake_flush };
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s slices[BCM2711_RPIVID_HEVC_MAX_SLICES];
  struct bcm2711_rpivid_hevc_slice_packet_s packets[
    BCM2711_RPIVID_HEVC_MAX_SLICES];
  struct bcm2711_rpivid_hevc_picture_plan_s plan;
  struct bcm2711_rpivid_phase1_plan_s phase1;
  struct bcm2711_rpivid_phase2_plan_s phase2;
  struct bcm2711_rpivid_phase1_scratch_s scratch;
  struct bcm2711_rpivid_phase2_output_s output;
  struct bcm2711_rpivid_phase2_aux_s aux;
  struct bcm2711_rpivid_bitstream_bounce_s bounce;
  struct bcm2711_rpivid_command_s command;
  struct fake_flush_s fake;
  struct nal_s *sps_nal = NULL;
  struct nal_s *pps_nal = NULL;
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
  assert(sps.width == 256 && sps.height == 256 && sps.log2_ctb_size == 6);
  assert(pps.entropy_coding_sync_enabled && !pps.tiles_enabled);
  for (size_t i = 0; i < count; i++)
    {
      unsigned int type = (nals[i].data[0] >> 1) & 0x3fu;

      if (type == 19 || type == 20)
        {
          assert(slice_count < BCM2711_RPIVID_HEVC_MAX_SLICES);
          assert(bcm2711_rpivid_hevc_slice_parse(
                   nals[i].data, nals[i].size, &sps, &pps,
                   &slices[slice_count]) == 0);
          packets[slice_count].slice = &slices[slice_count];
          packets[slice_count].nal = nals[i].data;
          packets[slice_count].dma_address =
            UINT64_C(0x200000) + (uint64_t)slice_count * 0x1000;
          slice_count++;
        }
    }
  assert(slice_count == 2 && slices[0].first_slice_segment_in_pic &&
         slices[0].slice_segment_address == 0 &&
         slices[0].num_entry_point_offsets == 1 &&
         !slices[1].first_slice_segment_in_pic &&
         slices[1].slice_segment_address == 8 &&
         slices[1].num_entry_point_offsets == 1 &&
         slices[0].data_byte_offset == 6 && slices[1].data_byte_offset == 6);
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, packets, slice_count) == 152);

  memset(&fake, 0, sizeof(fake));
  fake.fail_call = UINT32_MAX;
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &ops, &fake, commands,
                                           UINT64_C(0x100000),
                                           sizeof(commands)) == 0);
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, slice_count, &plan) == 0);
  assert(command.count == 152 && plan.commands == 152 && plan.slices == 2 &&
         plan.ctb_width == 4 && plan.ctb_height == 4 &&
         plan.final_status == UINT32_C(0x000c0061));
  assert(command_offset(commands, 0) == BCM2711_RPIVID_CMD_REG_BFBASE &&
         command_value(commands, 0) == UINT32_C(0x8000) &&
         command_offset(commands, 44) == BCM2711_RPIVID_CMD_REG_SLICECMDS &&
         command_value(commands, 44) == 3 &&
         command_offset(commands, 48) == BCM2711_RPIVID_CMD_REG_SPS0 &&
         command_offset(commands, 51) == BCM2711_RPIVID_CMD_REG_SLICESTART &&
         command_value(commands, 51) == 0 &&
         command_offset(commands, 53) == BCM2711_RPIVID_CMD_REG_TILEEND &&
         command_value(commands, 53) == 3 &&
         command_value(commands, 54) == 3);
  assert(command_offset(commands, 59) == BCM2711_RPIVID_CMD_REG_STATUS &&
         command_value(commands, 59) == UINT32_C(0x25) &&
         command_value(commands, 60) == BCM2711_RPIVID_HEVC_PROB_BACKUP &&
         command_value(commands, 61) == UINT32_C(0x30000) &&
         command_value(commands, 62) == 2 &&
         command_value(commands, 63) == UINT32_C(0x62) &&
         command_value(commands, 64) == BCM2711_RPIVID_HEVC_PROB_RELOAD &&
         command_offset(commands, 66) == BCM2711_RPIVID_CMD_REG_TILEEND &&
         command_value(commands, 66) == UINT32_C(0x00010003) &&
         command_offset(commands, 69) == BCM2711_RPIVID_CMD_REG_MODE &&
         command_value(commands, 69) == UINT32_C(0x00020001) &&
         command_value(commands, 70) == UINT32_C(0x00010000));
  assert(command_offset(commands, 71) == BCM2711_RPIVID_CMD_REG_STATUS &&
         command_value(commands, 71) == UINT32_C(0x00040025) &&
         command_value(commands, 72) == BCM2711_RPIVID_HEVC_PROB_BACKUP &&
         command_value(commands, 73) == UINT32_C(0x30000) &&
         command_value(commands, 74) == UINT32_C(0x00010002) &&
         command_offset(commands, 75) == BCM2711_RPIVID_CMD_REG_STATUS &&
         command_value(commands, 75) == UINT32_C(0x00040061));
  assert(command_offset(commands, 76) == BCM2711_RPIVID_CMD_REG_BFBASE &&
         command_value(commands, 76) == UINT32_C(0x8040) &&
         command_offset(commands, 120) == BCM2711_RPIVID_CMD_REG_SLICECMDS &&
         command_value(commands, 120) == UINT32_C(0x103) &&
         command_offset(commands, 127) == BCM2711_RPIVID_CMD_REG_SLICESTART &&
         command_value(commands, 127) == UINT32_C(0x00020000) &&
         command_offset(commands, 129) == BCM2711_RPIVID_CMD_REG_TILEEND &&
         command_value(commands, 129) == UINT32_C(0x00020003) &&
         command_offset(commands, 130) == BCM2711_RPIVID_CMD_REG_BEGINTILEEND &&
         command_value(commands, 130) == UINT32_C(0x00020003) &&
         command_value(commands, 134) == UINT32_C(0x00020000));
  assert(command_value(commands, 135) == UINT32_C(0x00080025) &&
         command_value(commands, 139) == UINT32_C(0x00080062) &&
         command_value(commands, 140) == BCM2711_RPIVID_HEVC_PROB_RELOAD &&
         command_offset(commands, 142) == BCM2711_RPIVID_CMD_REG_TILEEND &&
         command_value(commands, 142) == UINT32_C(0x00030003) &&
         command_offset(commands, 145) == BCM2711_RPIVID_CMD_REG_MODE &&
         command_value(commands, 145) == UINT32_C(0x00060001) &&
         command_value(commands, 147) == UINT32_C(0x000c0025) &&
         command_value(commands, 149) == UINT32_C(0x70000) &&
         command_offset(commands, 151) == BCM2711_RPIVID_CMD_REG_STATUS &&
         command_value(commands, 151) == UINT32_C(0x000c0061));

  assert(bcm2711_rpivid_command_seal(&command) == 0);
  scratch.pu_address = UINT64_C(0x300000);
  scratch.coeff_address = UINT64_C(0x310000);
  scratch.pu_size = 4096;
  scratch.coeff_size = 4096;
  scratch.pic_height_in_ctbs_y = 4;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &phase1) == 0);
  assert(phase1.cmd_count == 152 && phase1.pu_stride == 16 &&
         phase1.coeff_stride == 16);
  output.address = UINT64_C(0x400000);
  output.size = 98304;
  output.column_bytes = 384;
  aux.address = UINT64_C(0x410000);
  aux.size = 4096;
  assert(bcm2711_rpivid_phase2_prepare(&sps, &pps, &slices[0], &phase1,
                                       &output, &aux, &phase2) == 0);
  assert(phase2.count == 80 && phase2.num_rows == 4);
  assert(bcm2711_rpivid_command_reset(&command) == 0);

  sps.scaling_list_enabled = true;
  memset(&sps.scaling_list, 20, sizeof(sps.scaling_list));
  pps.scaling_list = sps.scaling_list;
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, packets, slice_count) == 1168 &&
         bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, slice_count, &plan) == 0 &&
         command.count == 1168 &&
         plan.commands == 1168);
  assert(bcm2711_rpivid_command_reset(&command) == 0);
  sps.scaling_list_enabled = false;

  slices[1].slice_segment_address = 9;
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, packets, slice_count) == 0 &&
         bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, slice_count, &plan) ==
           -EINVAL && command.count == 0);
  slices[1].slice_segment_address = 8;
  slices[1].first_slice_segment_in_pic = true;
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, packets, slice_count) == 0 &&
         bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, slice_count, &plan) ==
           -EINVAL && command.count == 0);
  slices[1].first_slice_segment_in_pic = false;
  slices[0].num_entry_point_offsets = 0;
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, packets, slice_count) == 0 &&
         bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, slice_count, &plan) ==
           -EINVAL && command.count == 0);
  slices[0].num_entry_point_offsets = 1;
  slices[1].slice_qp_delta = 30;
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, packets, slice_count) == 0 &&
         bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, slice_count, &plan) ==
           -ERANGE && command.count == 0);
  slices[1].slice_qp_delta = -1;
  pps.tiles_enabled = true;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, slice_count, &plan) ==
           -ENOTSUP && command.count == 0);
  pps.tiles_enabled = false;
  pps.entropy_coding_sync_enabled = false;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, slice_count, &plan) ==
           -ENOTSUP && command.count == 0);
  pps.entropy_coding_sync_enabled = true;
  assert(bcm2711_rpivid_hevc_picture_command_count(
           &sps, &pps, packets, 0) == 0 &&
         bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 0, &plan) == -EINVAL &&
         command.count == 0);
  assert(bcm2711_rpivid_command_close(&command) == 0);

  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &ops, &fake, small,
                                           UINT64_C(0x100000),
                                           sizeof(small)) == 0);
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, slice_count, &plan) ==
           -ENOSPC && command.count == 0);
  assert(bcm2711_rpivid_command_close(&command) == 0);

  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &ops, &fake, commands,
                                           UINT64_C(0x100000),
                                           sizeof(commands)) == 0);
  packets[0].dma_address = 0;
  packets[1].dma_address = 0;
  memset(&bounce, 0, sizeof(bounce));
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, bounce_data, UINT64_C(0x500000), 64) == 0);
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, &bounce, &sps, &pps, packets, slice_count, &plan) ==
           -ENOSPC && command.count == 0 && bounce.used == 0);
  assert(bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);

  memset(&fake, 0, sizeof(fake));
  fake.fail_call = 1;
  memset(&bounce, 0, sizeof(bounce));
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, bounce_data, UINT64_C(0x500000), 128) == 0);
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, &bounce, &sps, &pps, packets, slice_count, &plan) ==
           -EIO && command.count == 0 && bounce.used == 0 && bounce.fault &&
         fake.calls == 2);
  assert(bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0);
  fake.calls = 0;
  fake.fail_call = UINT32_MAX;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, &bounce, &sps, &pps, packets, slice_count, &plan) == 0 &&
         command.count == 152 && bounce.used == 128 && fake.calls == 2);
  assert(bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);

  packets[0].dma_address = UINT64_C(0x200000);
  packets[1].dma_address = UINT64_C(0x3ffffffff0);
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, slice_count, &plan) ==
           -EOVERFLOW && command.count == 0);
  assert(bcm2711_rpivid_command_close(&command) == 0);
  return 0;
}
