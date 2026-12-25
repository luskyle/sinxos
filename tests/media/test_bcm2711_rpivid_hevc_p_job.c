/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_job.h"
#include "drivers/media/bcm2711_rpivid_phase1.h"
#include "drivers/media/bcm2711_rpivid_phase2.h"

#define MAX_FILE 4096u
#define MAX_NALS 8u

struct nal_s
{
  uint8_t data[128];
  size_t size;
};

struct command_context_s
{
  unsigned int flushes;
};

struct phase2_fake_s
{
  unsigned int writes;
  uint32_t offsets[96];
  uint32_t values[96];
};

static unsigned int g_flushes;

bool up_interrupt_context(void)
{
  return false;
}

static int fake_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  struct command_context_s *state = context;

  (void)state;
  assert(buffer != NULL && bytes > 0 && (bytes & 63u) == 0);
  g_flushes++;
  return 0;
}

static const struct bcm2711_rpivid_command_ops_s g_command_ops =
{
  .flush = fake_flush
};

static int fake_phase2_write(void *context, uintptr_t address, uint32_t value)
{
  struct phase2_fake_s *fake = context;
  unsigned int index = fake->writes++;

  assert(address >= UINT64_C(0x00400000) &&
         address <= UINT64_C(0x004093fc) && index < 96);
  fake->offsets[index] = (uint32_t)(address - UINT64_C(0x00400000));
  fake->values[index] = value;
  return 0;
}

static const struct bcm2711_rpivid_phase2_ops_s g_phase2_ops =
{
  .write32 = fake_phase2_write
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

int main(int argc, char **argv)
{
  static _Alignas(64) uint8_t commands[16384];
  static _Alignas(64) uint8_t bounce_buffer[1024];
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_pps_s no_weight;
  struct bcm2711_rpivid_hevc_sps_s tile_sps;
  struct bcm2711_rpivid_hevc_sps_s wpp_sps;
  struct bcm2711_rpivid_hevc_pps_s tile_pps;
  struct bcm2711_rpivid_hevc_pps_s wpp_pps;
  struct bcm2711_rpivid_hevc_slice_s idr;
  struct bcm2711_rpivid_hevc_slice_s p;
  struct bcm2711_rpivid_hevc_slice_s tile_p;
  struct bcm2711_rpivid_hevc_slice_s wpp_p;
  struct bcm2711_rpivid_hevc_slice_s invalid;
  struct bcm2711_rpivid_hevc_dpb_config_s config;
  struct bcm2711_rpivid_hevc_dpb_s dpb;
  struct bcm2711_rpivid_hevc_dpb_plan_s dpb_plan;
  struct bcm2711_rpivid_hevc_p_plan_s plan;
  struct bcm2711_rpivid_command_s command;
  struct bcm2711_rpivid_bitstream_bounce_s bounce;
  struct bcm2711_rpivid_phase1_scratch_s scratch;
  struct bcm2711_rpivid_phase1_plan_s phase1;
  struct bcm2711_rpivid_phase2_output_s output;
  struct bcm2711_rpivid_phase2_aux_s aux;
  struct bcm2711_rpivid_phase2_references_s references;
  struct bcm2711_rpivid_phase2_plan_s phase2_plan;
  struct bcm2711_rpivid_phase2_s phase2;
  struct bcm2711_rpivid_irq_s irq;
  struct phase2_fake_s phase2_fake;
  struct command_context_s context = { 0 };
  struct nal_s nals[MAX_NALS];
  struct nal_s *sps_nal = NULL;
  struct nal_s *pps_nal = NULL;
  struct nal_s *idr_nal = NULL;
  struct nal_s *p_nal = NULL;
  uint8_t file[MAX_FILE];
  size_t count;
  size_t size;
  FILE *input;

  assert(argc == 2);
  input = fopen(argv[1], "rb");
  assert(input != NULL);
  size = fread(file, 1, sizeof(file), input);
  assert(ferror(input) == 0 && feof(input) && size < sizeof(file));
  fclose(input);
  count = split_annexb(file, size, nals, MAX_NALS);
  for (size_t index = 0; index < count; index++)
    {
      unsigned int type = (nals[index].data[0] >> 1) & 0x3fu;

      if (type == 33)
        sps_nal = &nals[index];
      else if (type == 34)
        pps_nal = &nals[index];
      else if (type == 20)
        idr_nal = &nals[index];
      else if (type == 1)
        p_nal = &nals[index];
    }
  assert(sps_nal != NULL && pps_nal != NULL && idr_nal != NULL &&
         p_nal != NULL);
  assert(bcm2711_rpivid_hevc_sps_parse(sps_nal->data, sps_nal->size,
                                       &sps) == 0);
  assert(bcm2711_rpivid_hevc_pps_parse(pps_nal->data, pps_nal->size, &sps,
                                       &pps) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(idr_nal->data, idr_nal->size,
                                         &sps, &pps, &idr) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(p_nal->data, p_nal->size, &sps,
                                         &pps, &p) == 0);
  defaults(&config);
  memset(&dpb, 0, sizeof(dpb));
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == 0);
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &idr,
                                         &dpb_plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &dpb_plan) == 0);

  assert(bcm2711_rpivid_hevc_p_command_count(&sps, &pps, &p) == 68);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, &context,
                                           commands, UINT64_C(0x100000),
                                           sizeof(commands)) == 0);
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, bounce_buffer, UINT64_C(0x200000),
           sizeof(bounce_buffer)) == 0);
  assert(bcm2711_rpivid_hevc_p_job_append(
           &command, &bounce, &dpb, &sps, &pps, &p, p_nal->data, 0,
           &dpb_plan, &plan) == 0);
  assert(plan.commands == 68 && plan.message_count == 11 &&
         plan.ctb_width == 1 && plan.ctb_height == 1 &&
         plan.slice_const == UINT32_C(0x4080d013) &&
         plan.messages[0] == UINT16_C(0x5c06) &&
         plan.messages[1] == UINT16_C(0x60) &&
         plan.messages[2] == 0 && plan.messages[3] == UINT16_C(0x407) &&
         plan.messages[4] == 0 && plan.messages[5] == UINT16_C(0x206) &&
         plan.messages[6] == 0 && plan.messages[7] == UINT16_C(0x206) &&
         plan.messages[8] == 0 &&
         plan.messages[9] ==
           (UINT16_C(0x200) |
            (uint16_t)(pps.loop_filter_across_tiles_enabled << 10)) &&
         plan.messages[10] == 0 && command.count == 68 &&
         bounce.used == 64 && dpb.generation == 1 &&
         dpb_plan.current_slot == 1 && dpb_plan.current_poc == 1 &&
         dpb_plan.l0_count == 1 && dpb_plan.l0[0] == 0 &&
         dpb_plan.no_backward_prediction && dpb_plan.collocated_valid);
  assert(command_word(commands, 44, 0) == UINT32_C(0x0060) &&
         command_word(commands, 44, 1) == 11u &&
         command_word(commands, 45, 0) == UINT32_C(0x4000) &&
         command_word(commands, 45, 1) == UINT32_C(0x5c06) &&
         command_word(commands, 55, 0) == UINT32_C(0x4028) &&
         command_word(commands, 56, 0) == UINT32_C(0x0000) &&
         command_word(commands, 63, 0) == UINT32_C(0x000c) &&
         command_word(commands, 63, 1) == UINT32_C(0x4080d013) &&
         command_word(commands, 67, 0) == UINT32_C(0x0038) &&
         command_word(commands, 67, 1) == plan.final_status);
  assert(bcm2711_rpivid_hevc_dpb_commit(&dpb, &dpb_plan) == 0 &&
         dpb.generation == 2 && dpb.slot[1].present &&
         dpb.slot[1].pic_order_cnt == 1);

  assert(bcm2711_rpivid_command_seal(&command) == 0 && g_flushes == 2);
  memset(&scratch, 0, sizeof(scratch));
  scratch.pu_address = UINT64_C(0x00300000);
  scratch.coeff_address = UINT64_C(0x00310000);
  scratch.pu_size = 4096;
  scratch.coeff_size = 4096;
  scratch.pic_height_in_ctbs_y = 1;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &phase1) == 0 &&
         phase1.cmd_count == 68 && phase1.pu_stride == 64 &&
         phase1.coeff_stride == 64);
  output.address = config.surface[1].address;
  output.size = config.surface[1].size;
  output.column_bytes = 96;
  aux.address = config.surface[1].aux_address;
  aux.size = config.surface[1].aux_size;
  memset(&references, 0, sizeof(references));
  references.current_poc = dpb_plan.current_poc;
  references.collocated_index = dpb_plan.collocated_slot;
  references.valid_mask = dpb_plan.rps_mask;
  memcpy(&references.reference[0], &dpb_plan.references[0],
         sizeof(references.reference[0]));
  assert(bcm2711_rpivid_phase2_prepare_references(
           &sps, &pps, &p, &phase1, &output, &aux, &references,
           &phase2_plan) == 0 && phase2_plan.count == 80 &&
         phase2_plan.writes[8].value == UINT32_C(0x40000) &&
         phase2_plan.writes[10].value == UINT32_C(0x40080) &&
         phase2_plan.writes[12].value == UINT32_C(0x40400) &&
         phase2_plan.writes[14].value == UINT32_C(0x40480) &&
         phase2_plan.writes[74].offset == UINT32_C(0x8040) &&
         phase2_plan.writes[74].value == 1u &&
         phase2_plan.writes[77].value == UINT32_C(0x60040) &&
         phase2_plan.writes[78].offset == UINT32_C(0x8038) &&
         phase2_plan.writes[78].value == UINT32_C(0x60000));
  {
    struct bcm2711_rpivid_phase2_references_s bad = references;

    bad.valid_mask = 0;
    assert(bcm2711_rpivid_phase2_prepare_references(
             &sps, &pps, &p, &phase1, &output, &aux, &bad,
             &phase2_plan) == -ENODATA);
    bad = references;
    bad.reference[0].address++;
    assert(bcm2711_rpivid_phase2_prepare_references(
             &sps, &pps, &p, &phase1, &output, &aux, &bad,
             &phase2_plan) == -ERANGE);
    bad = references;
    bad.reference[0].aux_address = 0;
    assert(bcm2711_rpivid_phase2_prepare_references(
             &sps, &pps, &p, &phase1, &output, &aux, &bad,
             &phase2_plan) == -ERANGE);
  }
  memset(&phase2_fake, 0, sizeof(phase2_fake));
  memset(&phase2, 0, sizeof(phase2));
  assert(bcm2711_rpivid_phase2_initialize(
           &phase2, &g_phase2_ops, &phase2_fake,
           UINT64_C(0x00400000)) == 0);
  memset(&irq, 0, sizeof(irq));
  irq.identity = &irq;
  irq.ready = true;
  irq.attached = true;
  irq.active = true;
  irq.active2_dispatches = 4;
  assert(bcm2711_rpivid_phase2_start_references(
           &phase2, &sps, &pps, &p, &phase1, &output, &aux, &references,
           &irq) == 0 && phase2_fake.writes == 80 && phase2.busy &&
         phase2_fake.values[74] == 1u &&
         phase2_fake.values[78] == UINT32_C(0x60000));
  irq.active2_dispatches++;
  assert(bcm2711_rpivid_phase2_poll(&phase2) == 1 &&
         bcm2711_rpivid_phase2_finish(&phase2) == 0 &&
         bcm2711_rpivid_phase2_close(&phase2) == 0);
  assert(
         bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_command_close(&command) == 0);

  bcm2711_rpivid_hevc_dpb_close(&dpb);
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == 0);
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &idr,
                                         &dpb_plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &dpb_plan) == 0);
  memset(&plan, 0xa5, sizeof(plan));
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, &context,
                                           commands, UINT64_C(0x100000),
                                           64u * 8u) == 0);
  struct bcm2711_rpivid_hevc_dpb_plan_s dpb_before = dpb_plan;
  struct bcm2711_rpivid_hevc_p_plan_s plan_before = plan;
  assert(bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_hevc_p_job_append(
           &command, &bounce, &dpb, &sps, &pps, &p, p_nal->data, 0,
           &dpb_plan, &plan) == -ENOSPC && command.count == 0 &&
         bounce.used == 0 && dpb.generation == 1 &&
         memcmp(&dpb_plan, &dpb_before, sizeof(dpb_plan)) == 0 &&
         memcmp(&plan, &plan_before, sizeof(plan)) == 0);
  assert(bcm2711_rpivid_command_close(&command) == 0);

  no_weight = pps;
  no_weight.weighted_pred = false;
  assert(bcm2711_rpivid_hevc_p_command_count(&sps, &no_weight, &p) == 62);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, &context,
                                           commands, UINT64_C(0x100000),
                                           sizeof(commands)) == 0);
  assert(bcm2711_rpivid_hevc_p_job_append(
           &command, &bounce, &dpb, &sps, &no_weight, &p, p_nal->data, 0,
           &dpb_plan, &plan) == 0 && plan.commands == 62 &&
         plan.message_count == 5 && plan.messages[0] == UINT16_C(0x5c06) &&
         plan.messages[1] == 0 && plan.messages[2] == 0 &&
         plan.messages[3] == (UINT16_C(0x200) |
           (uint16_t)(pps.loop_filter_across_tiles_enabled << 10)) &&
         plan.messages[4] == 0 && command.count == 62);
  assert(bcm2711_rpivid_command_close(&command) == 0);

  tile_sps = sps;
  tile_pps = no_weight;
  tile_p = p;
  {
    uint32_t ctb_size = 1u << sps.log2_ctb_size;

    tile_sps.width = 2u * ctb_size - 16u;
    tile_sps.height = 2u * ctb_size;
  }
  tile_sps.scaling_list_enabled = true;
  memset(&tile_sps.scaling_list, 20, sizeof(tile_sps.scaling_list));
  tile_pps.scaling_list = tile_sps.scaling_list;
  tile_pps.tiles_enabled = true;
  tile_pps.entropy_coding_sync_enabled = false;
  tile_pps.num_tile_columns_minus1 = 1;
  tile_pps.num_tile_rows_minus1 = 1;
  tile_pps.tile_column_width[0] = 1;
  tile_pps.tile_column_width[1] = 1;
  tile_pps.tile_row_height[0] = 1;
  tile_pps.tile_row_height[1] = 1;
  tile_p.num_entry_point_offsets = 3;
  assert(bcm2711_rpivid_hevc_p_command_count(
           &tile_sps, &tile_pps, &tile_p) == 1102);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, &context,
                                           commands, UINT64_C(0x100000),
                                           sizeof(commands)) == 0 &&
         bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_hevc_p_job_append(
           &command, &bounce, &dpb, &tile_sps, &tile_pps, &tile_p,
           p_nal->data, 0, &dpb_plan, &plan) == 0);
  assert(plan.commands == 1102 && plan.ctb_width == 2 &&
         plan.ctb_height == 2 && plan.message_count == 5 &&
         command.count == 1102 &&
         command_word(commands, 44, 0) == UINT32_C(0x0060) &&
         command_word(commands, 44, 1) == 5u &&
         command_word(commands, 53, 0) == UINT32_C(0x2000) &&
         command_word(commands, 1068, 0) == UINT32_C(0x2fdc) &&
         command_word(commands, 1069, 0) == UINT32_C(0x0018) &&
         command_word(commands, 1081, 0) == UINT32_C(0x000c) &&
         command_word(commands, 1081, 1) ==
           ((plan.slice_const & ~(UINT32_C(0x7f) << 17)) |
            (UINT32_C(48) << 17)) &&
         command_word(commands, 1101, 0) == UINT32_C(0x0038) &&
         command_word(commands, 1101, 1) == plan.final_status);
  assert(bcm2711_rpivid_command_close(&command) == 0);
  tile_p.num_entry_point_offsets = 2;
  assert(bcm2711_rpivid_hevc_p_command_count(
           &tile_sps, &tile_pps, &tile_p) == 0);

  wpp_sps = sps;
  wpp_pps = no_weight;
  wpp_p = p;
  {
    uint32_t ctb_size = 1u << sps.log2_ctb_size;

    wpp_sps.width = 4u * ctb_size;
    wpp_sps.height = 2u * ctb_size;
  }
  wpp_sps.scaling_list_enabled = false;
  wpp_pps.tiles_enabled = false;
  wpp_pps.entropy_coding_sync_enabled = true;
  wpp_p.num_entry_point_offsets = 1;
  assert(bcm2711_rpivid_hevc_p_command_count(
           &wpp_sps, &wpp_pps, &wpp_p) == 78);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, &context,
                                           commands, UINT64_C(0x100000),
                                           sizeof(commands)) == 0 &&
         bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_hevc_p_job_append(
           &command, &bounce, &dpb, &wpp_sps, &wpp_pps, &wpp_p,
           p_nal->data, 0, &dpb_plan, &plan) == 0);
  assert(plan.commands == 78 && plan.ctb_width == 4 &&
         plan.ctb_height == 2 && plan.message_count == 5 &&
         command.count == 78 &&
         command_word(commands, 44, 0) == UINT32_C(0x0060) &&
         command_word(commands, 53, 0) == UINT32_C(0x0018) &&
         command_word(commands, 77, 0) == UINT32_C(0x0038) &&
         command_word(commands, 77, 1) == plan.final_status);
  assert(bcm2711_rpivid_command_close(&command) == 0);
  wpp_p.num_entry_point_offsets = 0;
  assert(bcm2711_rpivid_hevc_p_command_count(
           &wpp_sps, &wpp_pps, &wpp_p) == 0);

  invalid = p;
  invalid.slice_type = 0;
  assert(bcm2711_rpivid_hevc_p_command_count(&sps, &pps, &invalid) == 0);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, &context,
                                           commands, UINT64_C(0x100000),
                                           sizeof(commands)) == 0);
  assert(bcm2711_rpivid_hevc_p_job_append(
           &command, &bounce, &dpb, &sps, &pps, &invalid, p_nal->data, 0,
           &dpb_plan, &plan) == -ENOTSUP && command.count == 0);
  invalid = p;
  invalid.nal_unit_type = 19;
  assert(bcm2711_rpivid_hevc_p_command_count(&sps, &pps, &invalid) == 0);
  assert(bcm2711_rpivid_hevc_p_job_append(
           &command, &bounce, &dpb, &sps, &pps, &invalid, p_nal->data, 0,
           &dpb_plan, &plan) == -ENOTSUP && command.count == 0);
  assert(bcm2711_rpivid_command_close(&command) == 0);
  assert(bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);
  bcm2711_rpivid_hevc_dpb_close(&dpb);

  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == 0);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(&command, &g_command_ops, &context,
                                           commands, UINT64_C(0x100000),
                                           sizeof(commands)) == 0 &&
         bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, bounce_buffer, UINT64_C(0x200000),
           sizeof(bounce_buffer)) == 0);
  assert(bcm2711_rpivid_hevc_p_job_append(
           &command, &bounce, &dpb, &sps, &pps, &p, p_nal->data, 0,
           &dpb_plan, &plan) == -ENODATA && command.count == 0 &&
         bounce.used == 0);
  assert(bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);
  assert(bcm2711_rpivid_command_close(&command) == 0);
  bcm2711_rpivid_hevc_dpb_close(&dpb);
  return 0;
}
