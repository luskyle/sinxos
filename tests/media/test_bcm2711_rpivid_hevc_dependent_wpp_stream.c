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

struct nal_s { uint8_t data[512]; size_t size; };

bool up_interrupt_context(void) { return false; }

static int fake_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  (void)context;
  assert(buffer != NULL && bytes > 0 && (bytes & 63u) == 0);
  return 0;
}

static size_t split_annexb(const uint8_t *file, size_t size,
                           struct nal_s *nals, size_t capacity)
{
  size_t starts[MAX_NALS], prefix[MAX_NALS], count = 0;
  for (size_t p = 0; p + 3u <= size; )
    {
      if (!file[p] && !file[p + 1u] && file[p + 2u] == 1u)
        {
          assert(count < capacity); starts[count] = p + 3u;
          prefix[count++] = 3u; p += 3u;
        }
      else if (p + 4u <= size && !file[p] && !file[p + 1u] &&
               !file[p + 2u] && file[p + 3u] == 1u)
        {
          assert(count < capacity); starts[count] = p + 4u;
          prefix[count++] = 4u; p += 4u;
        }
      else p++;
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

static uint32_t off(const uint8_t *d, unsigned int i)
{
  size_t p = i * 8u;
  return (uint32_t)d[p] | ((uint32_t)d[p + 1u] << 8) |
         ((uint32_t)d[p + 2u] << 16) | ((uint32_t)d[p + 3u] << 24);
}

static uint32_t val(const uint8_t *d, unsigned int i)
{
  size_t p = i * 8u + 4u;
  return (uint32_t)d[p] | ((uint32_t)d[p + 1u] << 8) |
         ((uint32_t)d[p + 2u] << 16) | ((uint32_t)d[p + 3u] << 24);
}

int main(int argc, char **argv)
{
  static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT) uint8_t commands[2048];
  static const struct bcm2711_rpivid_command_ops_s ops = { .flush = fake_flush };
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s slices[4];
  struct bcm2711_rpivid_hevc_slice_packet_s packets[4];
  struct bcm2711_rpivid_hevc_picture_plan_s plan;
  struct bcm2711_rpivid_phase1_plan_s phase1;
  struct bcm2711_rpivid_phase1_scratch_s scratch;
  struct bcm2711_rpivid_command_s command;
  struct nal_s *sps_nal = NULL, *pps_nal = NULL;
  struct nal_s nals[MAX_NALS];
  uint8_t file[MAX_FILE];
  FILE *input;
  size_t size, count;
  uint32_t slice_count = 0;

  assert(argc == 2);
  input = fopen(argv[1], "rb"); assert(input != NULL);
  size = fread(file, 1, sizeof(file), input);
  assert(!ferror(input) && feof(input) && size < sizeof(file));
  fclose(input);
  count = split_annexb(file, size, nals, MAX_NALS);
  for (size_t i = 0; i < count; i++)
    {
      unsigned int t = (nals[i].data[0] >> 1) & 0x3fu;
      if (t == 33) sps_nal = &nals[i];
      if (t == 34) pps_nal = &nals[i];
    }
  assert(sps_nal && pps_nal);
  assert(bcm2711_rpivid_hevc_sps_parse(sps_nal->data, sps_nal->size,
                                       &sps) == 0);
  assert(bcm2711_rpivid_hevc_pps_parse(pps_nal->data, pps_nal->size,
                                       &sps, &pps) == 0);
  assert(pps.entropy_coding_sync_enabled &&
         pps.dependent_slice_segments_enabled && !pps.tiles_enabled);
  for (size_t i = 0; i < count; i++)
    {
      unsigned int t = (nals[i].data[0] >> 1) & 0x3fu;
      if (t == 19 || t == 20)
        {
          assert(slice_count < 4);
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
  assert(slice_count == 4 && !slices[0].dependent_slice_segment &&
         slices[0].slice_segment_address == 0 &&
         slices[0].num_entry_point_offsets == 3 && slices[0].slice_type == 2);
  for (unsigned int i = 1; i < 4; i++)
    {
      assert(slices[i].dependent_slice_segment && !slices[i].first_slice_segment_in_pic &&
             slices[i].slice_segment_address == i * 4u &&
             slices[i].num_entry_point_offsets == 0);
    }
  assert(bcm2711_rpivid_hevc_picture_command_count(&sps, &pps, packets,
                                                   4) == 136);

  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &ops, NULL, commands,
                                           UINT64_C(0x100000),
                                           sizeof(commands)) == 0);
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 4, &plan) == 0);
  assert(command.count == 136 && plan.commands == 136 && plan.slices == 4 &&
         plan.final_status == UINT32_C(0x000c0061));
  assert(off(commands, 44) == BCM2711_RPIVID_CMD_REG_SLICECMDS &&
         val(commands, 44) == 3 &&
         off(commands, 53) == BCM2711_RPIVID_CMD_REG_TILEEND &&
         val(commands, 53) == 3 &&
         off(commands, 54) == BCM2711_RPIVID_CMD_REG_BEGINTILEEND);
  assert(val(commands, 59) == UINT32_C(0x25) &&
         val(commands, 60) == BCM2711_RPIVID_HEVC_PROB_BACKUP &&
         val(commands, 63) == UINT32_C(0x61));
  assert(off(commands, 68) == BCM2711_RPIVID_CMD_REG_TRANSFER &&
         val(commands, 68) == BCM2711_RPIVID_HEVC_PROB_RELOAD &&
         off(commands, 69) == BCM2711_RPIVID_CMD_REG_SLICECMDS &&
         val(commands, 69) == UINT32_C(0x0103) &&
         off(commands, 76) == BCM2711_RPIVID_CMD_REG_SLICESTART &&
         val(commands, 76) == 0 &&
         off(commands, 78) == BCM2711_RPIVID_CMD_REG_TILEEND &&
         val(commands, 78) == UINT32_C(0x00010003));
  assert(off(commands, 79) == BCM2711_RPIVID_CMD_REG_SLICE &&
         off(commands, 82) == BCM2711_RPIVID_CMD_REG_CONTROL &&
         val(commands, 82) == UINT32_C(0x00010000));
  for (unsigned int i = 0; i < 4; i++)
    {
      if (i != 0)
        {
          unsigned int base = 64u + (i - 1u) * 24u;

          assert(off(commands, base + 13u) ==
                   BCM2711_RPIVID_CMD_REG_TILESTART &&
                 off(commands, base + 14u) ==
                   BCM2711_RPIVID_CMD_REG_TILEEND &&
                 off(commands, base + 15u) == BCM2711_RPIVID_CMD_REG_SLICE &&
                 off(commands, base + 18u) == BCM2711_RPIVID_CMD_REG_CONTROL);
        }
    }
  assert(val(commands, 87) == UINT32_C(0x00040061) &&
         val(commands, 111) == UINT32_C(0x00080061) &&
         val(commands, 131) == UINT32_C(0x000c0025) &&
         val(commands, 135) == UINT32_C(0x000c0061));

  assert(bcm2711_rpivid_command_seal(&command) == 0);
  scratch.pu_address = UINT64_C(0x300000);
  scratch.coeff_address = UINT64_C(0x310000);
  scratch.pu_size = 4096; scratch.coeff_size = 4096;
  scratch.pic_height_in_ctbs_y = 4;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &phase1) == 0);
  assert(phase1.cmd_count == 136);
  assert(bcm2711_rpivid_command_reset(&command) == 0);

  slices[0].dependent_slice_segment = true;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 4, &plan) == -EINVAL &&
         command.count == 0);
  slices[0].dependent_slice_segment = false;
  pps.dependent_slice_segments_enabled = false;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 4, &plan) == -EINVAL &&
         command.count == 0);
  pps.dependent_slice_segments_enabled = true;
  slices[0].num_entry_point_offsets = 2;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 4, &plan) == -EINVAL &&
         command.count == 0);
  slices[0].num_entry_point_offsets = 3;
  slices[1].num_entry_point_offsets = 1;
  assert(bcm2711_rpivid_hevc_picture_append(
           &command, NULL, &sps, &pps, packets, 4, &plan) == -EINVAL &&
         command.count == 0);
  slices[1].num_entry_point_offsets = 0;
  assert(bcm2711_rpivid_command_close(&command) == 0);
  return 0;
}
