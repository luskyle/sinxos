/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_job_runner.h"

#define MAX_FILE 4096u
#define MAX_NALS 16u

struct nal_s
{
  uint8_t data[128];
  size_t size;
};

static unsigned int discard_calls;

bool up_interrupt_context(void)
{
  return false;
}

static int fake_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  (void)context;
  assert(buffer != NULL && bytes > 0 && (bytes & 63u) == 0);
  discard_calls++;
  return 0;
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
      if (file[position] == 0 && file[position + 1u] == 0 &&
          file[position + 2u] == 1)
        {
          assert(count < capacity);
          starts[count] = position + 3u;
          prefix[count] = 3u;
          count++;
          position += 3u;
        }
      else if (position + 4u <= size && file[position] == 0 &&
               file[position + 1u] == 0 && file[position + 2u] == 0 &&
               file[position + 3u] == 1)
        {
          assert(count < capacity);
          starts[count] = position + 4u;
          prefix[count] = 4u;
          count++;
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

int main(int argc, char **argv)
{
  static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT) uint8_t commands[512];
  static const struct bcm2711_rpivid_command_ops_s command_ops =
    { .flush = fake_flush };
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s slice;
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
  uint32_t word;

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

  assert(bcm2711_rpivid_hevc_sps_parse(sps_nal->data, sps_nal->size, &sps) == 0);
  assert(sps.width == 64 && sps.height == 64 && sps.log2_ctb_size == 6 &&
         sps.log2_max_luma_transform_block_size == 5 &&
         sps.sample_adaptive_offset_enabled && sps.temporal_mvp_enabled &&
         sps.strong_intra_smoothing_enabled && sps.vui_parameters_present &&
         sps.aspect_ratio_info_present && sps.aspect_ratio_idc == 1 &&
         sps.timing_info_present && sps.num_units_in_tick == 1 &&
         sps.time_scale == 1 && !sps.hrd_parameters_present &&
         !sps.bitstream_restriction);
  assert(bcm2711_rpivid_hevc_pps_parse(pps_nal->data, pps_nal->size,
                                       &sps, &pps) == 0);
  assert(pps.pps_id == 0 && pps.diff_cu_qp_delta_depth == 1 &&
         !pps.deblocking_filter_control_present &&
         !pps.deblocking_filter_override_enabled &&
         !pps.entropy_coding_sync_enabled && !pps.tiles_enabled &&
         pps.loop_filter_across_slices_enabled);
  assert(bcm2711_rpivid_hevc_slice_parse(idr_nal->data, idr_nal->size,
                                         &sps, &pps, &slice) == 0);
  assert(slice.nal_unit_type == 20 && slice.slice_type == 2 &&
         !slice.no_output_of_prior_pics && slice.sao_luma && slice.sao_chroma &&
         slice.slice_qp_delta == -1 && slice.cb_qp_offset == 0 &&
         slice.cr_qp_offset == 0 && !slice.deblocking_filter_disabled &&
         slice.beta_offset_div2 == 0 && slice.tc_offset_div2 == 0 &&
         slice.loop_filter_across_slices &&
         slice.num_entry_point_offsets == 0 && slice.data_byte_offset == 4 &&
         slice.bit_size == 112);
  assert(idr_nal->size == 14 && idr_nal->data[4] == 0xeb);

  memset(&command, 0, sizeof(command));
  discard_calls = 0;
  assert(bcm2711_rpivid_command_initialize(&command, &command_ops, NULL,
                                           commands, UINT64_C(0x100000),
                                           sizeof(commands)) == 0);
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, idr_nal->data,
           UINT64_C(0x200000), NULL) == 0);
  assert(command.count == 60 && discard_calls == 0);
  word = (uint32_t)commands[4] | ((uint32_t)commands[5] << 8) |
         ((uint32_t)commands[6] << 16) | ((uint32_t)commands[7] << 24);
  assert(word == UINT32_C(0x8000));
  word = (uint32_t)commands[12] | ((uint32_t)commands[13] << 8) |
         ((uint32_t)commands[14] << 16) | ((uint32_t)commands[15] << 24);
  assert(word == 10);
  assert((uint32_t)commands[20] == UINT32_C(0x84) &&
         commands[21] == 0 && commands[22] == 0 && commands[23] == 0);
  assert((uint32_t)commands[28] == UINT32_C(0x44) &&
         commands[29] == 0 && commands[30] == 0 && commands[31] == 0);

  memset(&scratch, 0, sizeof(scratch));
  scratch.pu_address = UINT64_C(0x300000);
  scratch.coeff_address = UINT64_C(0x310000);
  scratch.pu_size = 4096;
  scratch.coeff_size = 4096;
  scratch.pic_height_in_ctbs_y = 1;
  assert(bcm2711_rpivid_command_seal(&command) == 0 && discard_calls == 1);
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &phase1) == 0);
  assert(phase1.cmd_count == 60 && phase1.pu_stride == 64 &&
         phase1.coeff_stride == 64 && phase1.cmd_base == UINT32_C(0x4000));

  output.address = UINT64_C(0x400000);
  output.size = 12288;
  output.column_bytes = 96;
  aux.address = UINT64_C(0x410000);
  aux.size = 256;
  assert(bcm2711_rpivid_phase2_prepare(&sps, &pps, &slice, &phase1,
                                       &output, &aux, &phase2) == 0);
  assert(phase2.count == 80 && phase2.config2 == UINT32_C(0x0002d888) &&
         phase2.writes[79].offset == UINT32_C(0x8010) &&
         phase2.writes[79].value == 1);
  assert(bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_command_close(&command) == 0);
  return 0;
}
