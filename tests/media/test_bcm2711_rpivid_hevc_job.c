/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_job.h"
#include "drivers/media/bcm2711_rpivid_hevc_prob.h"

static const uint8_t g_sps[27] =
{
  0x42, 0x01, 0x01, 0x01, 0x60, 0x00, 0x00, 0x03, 0x00, 0xb0,
  0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00, 0x5d, 0xa0, 0x20,
  0x81, 0x05, 0xe4, 0xe4, 0xb4, 0x9a, 0xc8
};
static const uint8_t g_pps_no_wpp[10] =
{
  0x44, 0x01, 0xc5, 0x92, 0x72, 0x8a, 0x6d, 0x38, 0xa6, 0x51
};
static const uint8_t g_slice[11] =
{
  0x26, 0x01, 0xb3, 0xc4, 0x32, 0x19, 0x30, 0xde, 0xad, 0xbe, 0xef
};

struct fake_flush_s
{
  unsigned int calls;
  size_t bytes;
  int error;
};

static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT) uint8_t g_command[16384];
static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT) uint8_t g_small[448];
static _Alignas(BCM2711_RPIVID_BITSTREAM_ALIGNMENT) uint8_t g_bounce[128];

bool up_interrupt_context(void)
{
  return false;
}

static int fake_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  struct fake_flush_s *fake = context;

  (void)buffer;
  fake->calls++;
  fake->bytes = bytes;
  return fake->error;
}

static const struct bcm2711_rpivid_command_ops_s g_ops =
{
  .flush = fake_flush
};

static uint32_t read_word(const uint8_t *data, unsigned int index)
{
  size_t offset = index * 4u;

  return (uint32_t)data[offset] | ((uint32_t)data[offset + 1u] << 8) |
         ((uint32_t)data[offset + 2u] << 16) |
         ((uint32_t)data[offset + 3u] << 24);
}

static uint32_t command_offset(const uint8_t *data, unsigned int index)
{
  return read_word(data, index * 2u);
}

static uint32_t command_value(const uint8_t *data, unsigned int index)
{
  return read_word(data, index * 2u + 1u);
}

static void initialize_command(struct bcm2711_rpivid_command_s *command,
                               struct fake_flush_s *fake, uint8_t *buffer,
                               size_t size)
{
  memset(command, 0, sizeof(*command));
  memset(fake, 0, sizeof(*fake));
  memset(buffer, 0xcc, size);
  assert(bcm2711_rpivid_command_initialize(command, &g_ops, fake, buffer,
                                           UINT64_C(0x00100000), size) == 0);
}

int main(void)
{
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s slice;
  struct bcm2711_rpivid_hevc_idr_plan_s plan;
  struct bcm2711_rpivid_bitstream_bounce_s bounce;
  struct bcm2711_rpivid_command_s command;
  struct fake_flush_s fake;

  assert(bcm2711_rpivid_hevc_sps_parse(g_sps, sizeof(g_sps), &sps) == 0);
  assert(bcm2711_rpivid_hevc_pps_parse(g_pps_no_wpp,
                                       sizeof(g_pps_no_wpp), &sps, &pps) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(g_slice, sizeof(g_slice), &sps,
                                          &pps, &slice) == 0);
  assert(pps.entropy_coding_sync_enabled == false);

  initialize_command(&command, &fake, g_command, sizeof(g_command));
  memset(&plan, 0xa5, sizeof(plan));
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), &plan) == 0);
  assert(command.count == BCM2711_RPIVID_HEVC_IDR_COMMANDS &&
         plan.commands == 60 && plan.ctb_width == 1 && plan.ctb_height == 1 &&
         plan.sps0 == UINT32_C(0x11884263) &&
         plan.sps1 == UINT32_C(0x00253311) &&
         plan.pps == UINT32_C(0x0005fdb5) &&
         plan.slice_const == UINT32_C(0x4080e000) &&
         plan.slice_messages[0] == UINT32_C(0x4001) &&
         plan.slice_messages[1] == UINT32_C(0x022f) &&
         plan.slice_messages[2] == UINT32_C(0x005f) &&
         plan.tile_end == 0 && plan.slice_qp_y == 27 &&
         plan.qp_register == 27 && plan.mode == UINT32_C(0x0006ffff) &&
         plan.final_status == UINT32_C(1));
  assert(command_offset(g_command, 0) == BCM2711_RPIVID_CMD_REG_BFBASE &&
         command_value(g_command, 0) == UINT32_C(0x4000) &&
         command_offset(g_command, 1) == BCM2711_RPIVID_CMD_REG_BFNUM &&
         command_value(g_command, 1) == 4 &&
         command_value(g_command, 2) == UINT32_C(0x87) &&
         command_value(g_command, 3) == UINT32_C(0x47));
  assert(command_offset(g_command, 4) == BCM2711_RPIVID_CMD_PROB_FIRST &&
         command_value(g_command, 4) == UINT32_C(0x1f00130e) &&
         command_value(g_command, 42) == UINT32_C(0x00001d00) &&
         command_offset(g_command, 43) == BCM2711_RPIVID_CMD_REG_TRANSFER &&
         command_value(g_command, 43) == BCM2711_RPIVID_HEVC_PROB_BACKUP);
  assert(command_offset(g_command, 44) == BCM2711_RPIVID_CMD_REG_SLICECMDS &&
         command_value(g_command, 44) == 3 &&
         command_offset(g_command, 45) == BCM2711_RPIVID_CMD_SLICE_MSG_FIRST &&
         command_value(g_command, 45) == UINT32_C(0x4001) &&
         command_value(g_command, 46) == UINT32_C(0x022f) &&
         command_value(g_command, 47) == UINT32_C(0x005f) &&
         command_offset(g_command, 48) == BCM2711_RPIVID_CMD_REG_SPS0 &&
         command_value(g_command, 48) == plan.sps0 &&
         command_offset(g_command, 55) == BCM2711_RPIVID_CMD_REG_SLICE &&
         command_value(g_command, 55) == plan.slice_const &&
         command_offset(g_command, 59) == BCM2711_RPIVID_CMD_REG_STATUS &&
         command_value(g_command, 59) == 1);
  assert(fake.calls == 0);

  slice.nal_unit_type = BCM2711_RPIVID_HEVC_NAL_TRAIL_R;
  initialize_command(&command, &fake, g_command, sizeof(g_command));
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), &plan) == 0 && command.count == 60);
  slice.nal_unit_type = BCM2711_RPIVID_HEVC_NAL_IDR_W_RADL;

  sps.bit_depth_luma_minus8 = 2;
  sps.bit_depth_chroma_minus8 = 2;
  initialize_command(&command, &fake, g_command, sizeof(g_command));
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), &plan) == 0);
  assert(plan.qp_register == 39 && command.count == 60);
  sps.bit_depth_luma_minus8 = 0;
  sps.bit_depth_chroma_minus8 = 0;

  sps.width = 128;
  initialize_command(&command, &fake, g_command, sizeof(g_command));
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), &plan) == 0);
  assert(plan.ctb_width == 2 && plan.ctb_height == 1 &&
         plan.tile_end == 1 && plan.final_status == 33);
  sps.width = 64;

  initialize_command(&command, &fake, g_command, sizeof(g_command));
  memset(&bounce, 0, sizeof(bounce));
  memset(g_bounce, 0xaa, sizeof(g_bounce));
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, UINT64_C(0x00400000), sizeof(g_bounce)) == 0);
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, &bounce, &sps, &pps, &slice, g_slice, 0, NULL) == 0);
  assert(command.count == 60 && bounce.used == 64 && fake.calls == 1 &&
         command_value(g_command, 0) == UINT32_C(0x10000) &&
         g_bounce[0] == 0xde && g_bounce[3] == 0xef &&
         g_bounce[63] == 0);
  assert(bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);

  initialize_command(&command, &fake, g_command, sizeof(g_command));
  fake.error = -EIO;
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, UINT64_C(0x00400000), sizeof(g_bounce)) == 0);
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, &bounce, &sps, &pps, &slice, g_slice, 0, NULL) == -EIO);
  assert(command.count == 0 && bounce.used == 0 && bounce.fault &&
         fake.calls == 1);
  assert(bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);

  initialize_command(&command, &fake, g_small, sizeof(g_small));
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), NULL) == -ENOSPC && command.count == 0);

  /* Check non-command mutations without publishing a job. */
  initialize_command(&command, &fake, g_command, sizeof(g_command));
  sps.chroma_format_idc = 2;
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), NULL) == -ENOTSUP && command.count == 0);
  sps.chroma_format_idc = 1;
  pps.tiles_enabled = true;
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), &plan) == 0 && command.count == 60 &&
         plan.mode == UINT32_C(0x0006ffff));
  assert(bcm2711_rpivid_command_reset(&command) == 0);
  pps.entropy_coding_sync_enabled = true;
  assert(bcm2711_rpivid_hevc_idr_command_count(&sps, &pps) == 0 &&
         bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), NULL) == -ENOTSUP && command.count == 0);
  pps.tiles_enabled = false;
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), &plan) == 0 && command.count == 60 &&
         plan.mode == UINT32_C(0x00060001));
  assert(bcm2711_rpivid_command_reset(&command) == 0);
  pps.entropy_coding_sync_enabled = false;
  slice.nal_unit_type = 1;
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), NULL) == 0 && command.count == 60);

  slice.nal_unit_type = 19;
  sps.scaling_list_enabled = true;
  memset(&sps.scaling_list, 20, sizeof(sps.scaling_list));
  memset(sps.scaling_list.dc16, 10, sizeof(sps.scaling_list.dc16));
  memset(sps.scaling_list.dc32, 11, sizeof(sps.scaling_list.dc32));
  pps.scaling_list = sps.scaling_list;
  assert(bcm2711_rpivid_hevc_idr_command_count(&sps, &pps) == 1076);
  initialize_command(&command, &fake, g_command, sizeof(g_command));
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), &plan) == 0 &&
         command.count == 1076 && plan.commands == 1076);
  bool first = false, dc16 = false, dc32 = false;
  for (uint32_t index = 0; index < command.count; index++)
    {
      uint32_t offset = command_offset(g_command, index);
      uint32_t value = command_value(g_command, index);
      if (offset == BCM2711_RPIVID_CMD_SCALING_FIRST)
        first = value == UINT32_C(0x14141414);
      if (offset == BCM2711_RPIVID_CMD_SCALING_FIRST + UINT32_C(0x01e0))
        dc16 = value == UINT32_C(0x1414140a);
      if (offset == BCM2711_RPIVID_CMD_SCALING_FIRST + UINT32_C(0x07e0))
        dc32 = value == UINT32_C(0x1414140b);
    }
  assert(first && dc16 && dc32);

  assert(bcm2711_rpivid_command_reset(&command) == 0);
  pps.tiles_enabled = true;
  pps.num_tile_columns_minus1 = 0;
  pps.num_tile_rows_minus1 = 0;
  pps.tile_column_width[0] = 1;
  pps.tile_row_height[0] = 1;
  assert(bcm2711_rpivid_hevc_idr_command_count(&sps, &pps) == 1076 &&
         bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), &plan) == 0 && command.count == 1076);
  assert(bcm2711_rpivid_command_reset(&command) == 0);
  sps.scaling_list_enabled = false;
  pps.entropy_coding_sync_enabled = false;
  sps.pcm_enabled = true;
  sps.pcm_sample_bit_depth_luma_minus1 = 7;
  sps.pcm_sample_bit_depth_chroma_minus1 = 7;
  sps.log2_min_pcm_luma_coding_block_size_minus3 = 0;
  sps.log2_diff_max_min_pcm_luma_coding_block_size = 3;
  assert(bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), &plan) == 0 &&
         (plan.sps1 & UINT32_C(0xffff)) ==
           (UINT32_C(8) | (UINT32_C(8) << 4) |
            (UINT32_C(3) << 8) | (UINT32_C(6) << 12)));
  assert(bcm2711_rpivid_command_reset(&command) == 0);
  sps.scaling_list_enabled = true;
  pps.tiles_enabled = false;
  pps.entropy_coding_sync_enabled = true;
  assert(bcm2711_rpivid_hevc_idr_command_count(&sps, &pps) == 1076 &&
         bcm2711_rpivid_hevc_idr_job_append(
           &command, NULL, &sps, &pps, &slice, g_slice,
           UINT64_C(0x00100000), &plan) == 0 && command.count == 1076);

  return 0;
}
