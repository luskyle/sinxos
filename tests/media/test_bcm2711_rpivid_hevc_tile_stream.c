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
  static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT) uint8_t commands[1024];
  static const struct bcm2711_rpivid_command_ops_s ops = { .flush = fake_flush };
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s slice;
  struct bcm2711_rpivid_hevc_idr_plan_s job;
  struct bcm2711_rpivid_phase1_plan_s phase1;
  struct bcm2711_rpivid_phase2_plan_s phase2;
  struct bcm2711_rpivid_phase1_scratch_s scratch;
  struct bcm2711_rpivid_phase2_output_s output;
  struct bcm2711_rpivid_phase2_aux_s aux;
  struct bcm2711_rpivid_command_s command;
  struct nal_s *sps_nal = NULL;
  struct nal_s *pps_nal = NULL;
  struct nal_s *idr_nal = NULL;
  struct nal_s nals[MAX_NALS];
  uint8_t file[MAX_FILE];
  FILE *input;
  size_t size;
  size_t count;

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
      if (type == 19 || type == 20) idr_nal = &nals[i];
    }
  assert(sps_nal != NULL && pps_nal != NULL && idr_nal != NULL);

  assert(bcm2711_rpivid_hevc_sps_parse(sps_nal->data, sps_nal->size,
                                       &sps) == 0);
  assert(sps.width == 512 && sps.height == 256 && sps.log2_ctb_size == 6);
  assert(bcm2711_rpivid_hevc_pps_parse(pps_nal->data, pps_nal->size,
                                       &sps, &pps) == 0);
  assert(pps.tiles_enabled && !pps.entropy_coding_sync_enabled &&
         pps.num_tile_columns_minus1 == 1 &&
         pps.num_tile_rows_minus1 == 1 && pps.uniform_spacing &&
         pps.tile_column_width[0] == 4 && pps.tile_column_width[1] == 4 &&
         pps.tile_row_height[0] == 2 && pps.tile_row_height[1] == 2);
  assert(bcm2711_rpivid_hevc_slice_parse(idr_nal->data, idr_nal->size,
                                         &sps, &pps, &slice) == 0);
  assert(slice.slice_type == 2 && slice.num_entry_point_offsets == 3);
  assert(bcm2711_rpivid_hevc_idr_command_count(&sps, &pps) == 84);

  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &ops, NULL, commands,
                                           UINT64_C(0x100000),
                                           sizeof(commands)) == 0);
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, idr_nal->data,
           UINT64_C(0x200000), &job) == 0);
  assert(command.count == 84 && job.commands == 84 &&
         job.ctb_width == 8 && job.ctb_height == 4 &&
         job.tile_end == UINT32_C(0x00010003) &&
         job.mode == UINT32_C(0x0000ffff) &&
         job.final_status == UINT32_C(0x000c00e1));
  assert(command_offset(commands, 53) == BCM2711_RPIVID_CMD_REG_TILEEND &&
         command_value(commands, 53) == UINT32_C(0x00010003) &&
         command_offset(commands, 54) == BCM2711_RPIVID_CMD_REG_BEGINTILEEND &&
         command_value(commands, 54) == UINT32_C(0x00010003) &&
         command_offset(commands, 55) == BCM2711_RPIVID_CMD_REG_SLICE &&
         (command_value(commands, 55) & UINT32_C(0x00fe0000)) ==
           (64u << 17) &&
         command_offset(commands, 57) == BCM2711_RPIVID_CMD_REG_MODE &&
         command_value(commands, 57) == UINT32_C(0x0000ffff));
  assert(command_offset(commands, 59) == BCM2711_RPIVID_CMD_REG_STATUS &&
         command_value(commands, 59) == UINT32_C(0x00040062) &&
         command_offset(commands, 60) == BCM2711_RPIVID_CMD_REG_TRANSFER &&
         command_value(commands, 60) == BCM2711_RPIVID_HEVC_PROB_RELOAD &&
         command_offset(commands, 61) == BCM2711_RPIVID_CMD_REG_TILESTART &&
         command_value(commands, 61) == 4 &&
         command_offset(commands, 62) == BCM2711_RPIVID_CMD_REG_TILEEND &&
         command_value(commands, 62) == UINT32_C(0x00010007) &&
         command_offset(commands, 63) == BCM2711_RPIVID_CMD_REG_SLICE &&
         command_value(commands, 63) == command_value(commands, 55) &&
         command_value(commands, 65) == UINT32_C(0x0002ffff) &&
         command_value(commands, 66) == 4);
  assert(command_value(commands, 67) == UINT32_C(0x000400e2) &&
         command_value(commands, 68) == BCM2711_RPIVID_HEVC_PROB_RELOAD &&
         command_offset(commands, 69) == BCM2711_RPIVID_CMD_REG_TILESTART &&
         command_value(commands, 69) == UINT32_C(0x00020000) &&
         command_offset(commands, 70) == BCM2711_RPIVID_CMD_REG_TILEEND &&
         command_value(commands, 70) == UINT32_C(0x00030003) &&
         command_offset(commands, 71) == BCM2711_RPIVID_CMD_REG_SLICE &&
         command_value(commands, 71) == command_value(commands, 55) &&
         command_offset(commands, 73) == BCM2711_RPIVID_CMD_REG_MODE &&
         command_value(commands, 73) == UINT32_C(0x0004ffff) &&
         command_value(commands, 74) == UINT32_C(0x00020000));
  assert(command_value(commands, 75) == UINT32_C(0x000c0062) &&
         command_value(commands, 76) == BCM2711_RPIVID_HEVC_PROB_RELOAD &&
         command_offset(commands, 77) == BCM2711_RPIVID_CMD_REG_TILESTART &&
         command_value(commands, 77) == UINT32_C(0x00020004) &&
         command_offset(commands, 78) == BCM2711_RPIVID_CMD_REG_TILEEND &&
         command_value(commands, 78) == UINT32_C(0x00030007) &&
         command_offset(commands, 79) == BCM2711_RPIVID_CMD_REG_SLICE &&
         command_value(commands, 79) == command_value(commands, 55) &&
         command_offset(commands, 81) == BCM2711_RPIVID_CMD_REG_MODE &&
         command_value(commands, 81) == UINT32_C(0x0006ffff) &&
         command_value(commands, 82) == UINT32_C(0x00020004));
  assert(command_offset(commands, 83) == BCM2711_RPIVID_CMD_REG_STATUS &&
         command_value(commands, 83) == UINT32_C(0x000c00e1));

  assert(bcm2711_rpivid_command_seal(&command) == 0);
  scratch.pu_address = UINT64_C(0x300000);
  scratch.coeff_address = UINT64_C(0x310000);
  scratch.pu_size = 4096;
  scratch.coeff_size = 4096;
  scratch.pic_height_in_ctbs_y = 4;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &phase1) == 0);
  assert(phase1.cmd_count == 84 && phase1.pu_stride == 16 &&
         phase1.coeff_stride == 16);
  output.address = UINT64_C(0x400000);
  output.size = 196608;
  output.column_bytes = 384;
  aux.address = UINT64_C(0x410000);
  aux.size = 4096;
  assert(bcm2711_rpivid_phase2_prepare(&sps, &pps, &slice, &phase1,
                                       &output, &aux, &phase2) == 0);
  assert(phase2.count == 80 && phase2.num_rows == 4);

  assert(bcm2711_rpivid_command_reset(&command) == 0);
  sps.width = 500;
  sps.height = 200;
  pps.tile_column_width[0] = 3;
  pps.tile_column_width[1] = 5;
  pps.num_tile_columns_minus1 = 1;
  pps.tile_row_height[0] = 1;
  pps.tile_row_height[1] = 3;
  pps.num_tile_rows_minus1 = 1;
  assert(bcm2711_rpivid_hevc_idr_command_count(&sps, &pps) == 84);
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, idr_nal->data,
           UINT64_C(0x200000), &job) == 0);
  assert(command.count == 84 &&
         (command_value(commands, 55) & UINT32_C(0x00fe0000)) ==
           (64u << 17) &&
         (command_value(commands, 55) & UINT32_C(0xff000000)) ==
           (64u << 24) &&
         (command_value(commands, 79) & UINT32_C(0x00fe0000)) ==
           (52u << 17) &&
         (command_value(commands, 79) & UINT32_C(0xff000000)) ==
           (8u << 24));
  assert(bcm2711_rpivid_command_reset(&command) == 0);
  pps.tile_column_width[1] = 4;
  assert(bcm2711_rpivid_hevc_idr_command_count(&sps, &pps) == 0 &&
         bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, idr_nal->data,
           UINT64_C(0x200000), &job) == -EINVAL && command.count == 0);
  pps.tile_column_width[1] = 5;
  slice.num_entry_point_offsets = 2;
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, idr_nal->data,
           UINT64_C(0x200000), &job) == -EINVAL && command.count == 0);
  slice.num_entry_point_offsets = 3;
  pps.entropy_coding_sync_enabled = true;
  assert(bcm2711_rpivid_hevc_idr_command_count(&sps, &pps) == 0 &&
         bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, idr_nal->data,
           UINT64_C(0x200000), &job) == -ENOTSUP && command.count == 0);
  assert(bcm2711_rpivid_command_close(&command) == 0);
  return 0;
}
