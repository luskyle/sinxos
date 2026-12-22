/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_dpb.h"
#include "drivers/media/bcm2711_rpivid_hevc_job.h"
#include "drivers/media/bcm2711_rpivid_phase2.h"

#define MAX_FILE 4096u
#define MAX_NALS 8u

struct nal_s
{
  uint8_t data[128];
  size_t size;
};

static _Alignas(64) uint8_t g_commands[16384];
static _Alignas(64) uint8_t g_bounce[2048];
static unsigned int g_flushes;

static int fake_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  (void)context;
  assert(buffer != NULL && bytes > 0 && (bytes & 63u) == 0);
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

bool up_interrupt_context(void)
{
  return false;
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
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_sps_s tile_sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_pps_s tile_pps;
  struct bcm2711_rpivid_hevc_slice_s idr;
  struct bcm2711_rpivid_hevc_slice_s p;
  struct bcm2711_rpivid_hevc_slice_s b;
  struct bcm2711_rpivid_hevc_slice_s tile_b;
  struct bcm2711_rpivid_hevc_slice_s two_ref;
  struct bcm2711_rpivid_hevc_slice_s p_two_ref;
  struct bcm2711_rpivid_hevc_slice_s lt15;
  struct bcm2711_rpivid_hevc_slice_s lt16;
  struct bcm2711_rpivid_hevc_slice_s lt17;
  struct bcm2711_rpivid_hevc_slice_s lt18;
  struct bcm2711_rpivid_hevc_slice_s next;
  struct bcm2711_rpivid_hevc_dpb_config_s config;
  struct bcm2711_rpivid_hevc_dpb_s dpb;
  struct bcm2711_rpivid_hevc_dpb_plan_s plan;
  struct bcm2711_rpivid_hevc_dpb_plan_s job_dpb_plan;
  struct bcm2711_rpivid_hevc_p_plan_s job_plan;
  struct bcm2711_rpivid_command_s command;
  struct bcm2711_rpivid_bitstream_bounce_s bounce;
  struct bcm2711_rpivid_phase1_plan_s phase1;
  struct bcm2711_rpivid_phase2_output_s output;
  struct bcm2711_rpivid_phase2_aux_s aux;
  struct bcm2711_rpivid_phase2_references_s references;
  struct bcm2711_rpivid_phase2_plan_s phase2;
  struct bcm2711_rpivid_hevc_dpb_plan_s sentinel;
  struct nal_s nals[MAX_NALS];
  struct nal_s *sps_nal = NULL;
  struct nal_s *pps_nal = NULL;
  struct nal_s *idr_nal = NULL;
  struct nal_s *p_nal = NULL;
  struct nal_s *b_nal = NULL;
  uint8_t file[MAX_FILE];
  FILE *input;
  uint8_t output_slot;
  size_t size;
  size_t count;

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
      else if (type == 0)
        b_nal = &nals[index];
    }
  assert(sps_nal != NULL && pps_nal != NULL && idr_nal != NULL &&
         p_nal != NULL && b_nal != NULL);
  assert(bcm2711_rpivid_hevc_sps_parse(sps_nal->data, sps_nal->size,
                                       &sps) == 0);
  assert(bcm2711_rpivid_hevc_pps_parse(pps_nal->data, pps_nal->size, &sps,
                                       &pps) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(idr_nal->data, idr_nal->size,
                                         &sps, &pps, &idr) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(p_nal->data, p_nal->size, &sps,
                                         &pps, &p) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(b_nal->data, b_nal->size, &sps,
                                         &pps, &b) == 0);
  defaults(&config);
  memset(&dpb, 0, sizeof(dpb));
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == 0);

  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &idr, &plan) == 0 &&
         plan.current_slot == 0 && plan.current_poc == 0 &&
         plan.max_reorder_pics == 1 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0);
  assert(bcm2711_rpivid_hevc_dpb_take_output(&dpb, &output_slot) == -EAGAIN &&
         dpb.reorder_delay == 1 && dpb.display_epoch == 1);
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &p, &plan) == 0);
  assert(plan.current_slot == 1 && plan.current_poc == 2 &&
         plan.rps_count == 1 && plan.rps[0].slot == 0 &&
         plan.rps[0].delta_poc == -2 && plan.l0_count == 1 &&
         plan.l0[0] == 0 && plan.l1_count == 0 &&
         plan.no_backward_prediction && plan.collocated_slot == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0);
  assert(bcm2711_rpivid_hevc_dpb_take_output(&dpb, &output_slot) == 0 &&
         output_slot == 0 && dpb.slot[0].reference &&
         !dpb.slot[0].output_pending &&
         bcm2711_rpivid_hevc_dpb_take_output(&dpb, &output_slot) == -EAGAIN);

  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &b, &plan) == 0);
  assert(plan.current_slot == 2 && plan.current_poc == 1 &&
         !plan.current_reference && plan.rps_count == 2 &&
         plan.rps[0].slot == 0 && plan.rps[0].delta_poc == -1 &&
         plan.rps[0].used_by_current &&
         plan.rps[1].slot == 1 && plan.rps[1].delta_poc == 1 &&
         plan.rps[1].used_by_current && plan.l0_count == 1 &&
         plan.l0[0] == 0 && plan.l1_count == 1 && plan.l1[0] == 1 &&
         !plan.no_backward_prediction && plan.collocated_valid &&
         plan.collocated_slot == 1);

  two_ref = b;
  two_ref.num_ref_idx_active_override = true;
  two_ref.num_ref_idx_l0_active_minus1 = 1;
  two_ref.num_ref_idx_l1_active_minus1 = 1;
  two_ref.collocated_from_l0_flag = true;
  two_ref.collocated_ref_idx = 1;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &two_ref,
                                         &sentinel) == 0);
  assert(sentinel.current_slot == 2 && sentinel.l0_count == 2 &&
         sentinel.l0[0] == 0 && sentinel.l0[1] == 1 &&
         sentinel.l1_count == 2 && sentinel.l1[0] == 1 &&
         sentinel.l1[1] == 0 && !sentinel.no_backward_prediction &&
         sentinel.collocated_slot == 1);

  two_ref.ref_pic_list_modification_l0_flag = true;
  two_ref.list_entry_l0[0] = 1;
  two_ref.list_entry_l0[1] = 0;
  two_ref.ref_pic_list_modification_l1_flag = true;
  two_ref.list_entry_l1[0] = 1;
  two_ref.list_entry_l1[1] = 0;
  two_ref.collocated_from_l0_flag = false;
  two_ref.collocated_ref_idx = 0;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &two_ref,
                                         &sentinel) == 0);
  assert(sentinel.l0_count == 2 && sentinel.l0[0] == 1 &&
         sentinel.l0[1] == 0 && sentinel.l1_count == 2 &&
         sentinel.l1[0] == 0 && sentinel.l1[1] == 1 &&
         !sentinel.no_backward_prediction && sentinel.collocated_valid &&
         sentinel.collocated_slot == 0);
  two_ref.ref_pic_list_modification_l0_flag = false;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &two_ref,
                                         &sentinel) == 0);
  assert(sentinel.l0[0] == 0 && sentinel.l0[1] == 1 &&
         sentinel.l1[0] == 0 && sentinel.l1[1] == 1 &&
         sentinel.collocated_slot == 0);
  two_ref.ref_pic_list_modification_l0_flag = true;
  p_two_ref = two_ref;
  p_two_ref.slice_type = 1u;
  p_two_ref.num_ref_idx_l1_active_minus1 = 0;
  p_two_ref.ref_pic_list_modification_l1_flag = false;
  p_two_ref.collocated_from_l0_flag = true;
  p_two_ref.collocated_ref_idx = 0;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &p_two_ref,
                                         &sentinel) == 0);
  assert(sentinel.l0_count == 2 && sentinel.l0[0] == 1 &&
         sentinel.l0[1] == 0 && sentinel.l1_count == 0 &&
         !sentinel.no_backward_prediction && sentinel.collocated_valid &&
         sentinel.collocated_slot == 1);
  job_dpb_plan = sentinel;
  two_ref.list_entry_l1[1] = 2;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &two_ref,
                                         &sentinel) == -EINVAL &&
         memcmp(&sentinel, &job_dpb_plan, sizeof(job_dpb_plan)) == 0);
  two_ref.list_entry_l1[1] = 0;

  memset(&phase1, 0, sizeof(phase1));
  phase1.cmd_count = 1;
  phase1.pu_base = UINT32_C(0x8000);
  phase1.pu_stride = 1;
  phase1.coeff_base = UINT32_C(0xc000);
  phase1.coeff_stride = 2;
  output.address = config.surface[2].address;
  output.size = config.surface[2].size;
  output.column_bytes = 96;
  aux.address = config.surface[2].aux_address;
  aux.size = config.surface[2].aux_size;
  memset(&references, 0, sizeof(references));
  references.current_poc = plan.current_poc;
  references.valid_mask = plan.rps_mask;
  references.collocated_index = plan.collocated_slot;
  for (uint32_t slot = 0; slot < config.surface_count; slot++)
    {
      references.reference[slot].address = config.surface[slot].address;
      references.reference[slot].size = config.surface[slot].size;
      references.reference[slot].aux_address = config.surface[slot].aux_address;
      references.reference[slot].aux_size = config.surface[slot].aux_size;
    }
  assert(bcm2711_rpivid_phase2_prepare_references(
           &sps, &pps, &b, &phase1, &output, &aux, &references,
           &phase2) == 0 && phase2.count == 80 &&
         phase2.writes[8].value == UINT32_C(0x40000) &&
         phase2.writes[12].value == UINT32_C(0x40400) &&
         phase2.writes[74].value == 1u &&
         phase2.writes[77].value == UINT32_C(0x60080) &&
         phase2.writes[78].value == UINT32_C(0x60040));

  assert(bcm2711_rpivid_hevc_b_command_count(&sps, &pps, &b) == 76);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(
           &command, &g_command_ops, NULL, g_commands,
           UINT64_C(0x100000), sizeof(g_commands)) == 0);
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, UINT64_C(0x200000), sizeof(g_bounce)) == 0);
  assert(bcm2711_rpivid_hevc_b_job_append(
           &command, &bounce, &dpb, &sps, &pps, &b, b_nal->data, 0,
           &job_dpb_plan, &job_plan) == 0);
  assert(job_plan.commands == 76 && job_plan.message_count == 19 &&
         job_plan.slice_const == UINT32_C(0x4080c113) &&
         job_plan.messages[0] == UINT16_C(0x1847) &&
         job_plan.messages[1] == UINT16_C(0x60) &&
         job_plan.messages[2] == 0 && job_plan.messages[3] == UINT16_C(0x407) &&
         job_plan.messages[5] == UINT16_C(0x206) &&
         job_plan.messages[9] == UINT16_C(0x61) &&
         job_plan.messages[10] == 2 &&
         job_plan.messages[11] == UINT16_C(0x407) &&
         job_plan.messages[13] == UINT16_C(0x206) &&
         job_plan.messages[17] == UINT16_C(0x200) &&
         job_plan.messages[18] == 0 && command.count == 76 &&
         bounce.used == 64 && job_dpb_plan.generation == dpb.generation &&
         job_dpb_plan.current_slot == 2 && !job_dpb_plan.current_reference &&
         job_dpb_plan.l0_count == 1 && job_dpb_plan.l1_count == 1 &&
         !job_dpb_plan.no_backward_prediction);
  assert(bcm2711_rpivid_command_seal(&command) == 0 && g_flushes == 2 &&
         bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_command_close(&command) == 0 &&
         bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);

  two_ref.pred_weight_l0.delta_luma_weight_l0[0] = 3;
  two_ref.pred_weight_l0.luma_offset_l0[0] = 7;
  two_ref.pred_weight_l0.delta_luma_weight_l0[1] = 5;
  two_ref.pred_weight_l0.luma_offset_l0[1] = -9;
  two_ref.pred_weight_l1.delta_luma_weight_l1[0] = 11;
  two_ref.pred_weight_l1.luma_offset_l1[0] = 12;
  two_ref.pred_weight_l1.delta_luma_weight_l1[1] = 13;
  two_ref.pred_weight_l1.luma_offset_l1[1] = -5;
  assert(bcm2711_rpivid_hevc_b_command_count(&sps, &pps, &two_ref) == 92);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(
           &command, &g_command_ops, NULL, g_commands,
           UINT64_C(0x100000), sizeof(g_commands)) == 0);
  memset(&bounce, 0, sizeof(bounce));
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, UINT64_C(0x220000), sizeof(g_bounce)) == 0);
  assert(bcm2711_rpivid_hevc_b_job_append(
           &command, &bounce, &dpb, &sps, &pps, &two_ref, b_nal->data, 0,
           &job_dpb_plan, &job_plan) == 0);
  assert(job_plan.commands == 92 && job_plan.message_count == 35 &&
         job_plan.messages[1] == UINT16_C(0x61) &&
         job_plan.messages[2] == 2 &&
         job_plan.messages[3] == UINT16_C(0x41f) &&
         job_plan.messages[4] == 7 &&
         job_plan.messages[9] == UINT16_C(0x60) &&
         job_plan.messages[10] == 0 &&
         job_plan.messages[11] == UINT16_C(0x42f) &&
         job_plan.messages[12] == UINT16_C(0x00f7) &&
         job_plan.messages[17] == UINT16_C(0x60) &&
         job_plan.messages[18] == 0 &&
         job_plan.messages[19] == UINT16_C(0x45f) &&
         job_plan.messages[20] == 12 &&
         job_plan.messages[25] == UINT16_C(0x61) &&
         job_plan.messages[26] == 2 &&
         job_plan.messages[27] == UINT16_C(0x46f) &&
         job_plan.messages[28] == UINT16_C(0x00fb) &&
         job_dpb_plan.l0[0] == 1 && job_dpb_plan.l0[1] == 0 &&
         job_dpb_plan.l1[0] == 0 && job_dpb_plan.l1[1] == 1 &&
         job_dpb_plan.collocated_slot == 0);
  assert(bcm2711_rpivid_command_seal(&command) == 0 && g_flushes == 4 &&
         bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_command_close(&command) == 0 &&
         bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);

  tile_sps = sps;
  tile_pps = pps;
  tile_b = b;
  {
    uint32_t ctb_size = 1u << sps.log2_ctb_size;

    tile_sps.width = 2u * ctb_size;
    tile_sps.height = 2u * ctb_size;
  }
  tile_pps.tiles_enabled = true;
  tile_pps.entropy_coding_sync_enabled = false;
  tile_pps.num_tile_columns_minus1 = 1;
  tile_pps.num_tile_rows_minus1 = 1;
  tile_pps.tile_column_width[0] = 1;
  tile_pps.tile_column_width[1] = 1;
  tile_pps.tile_row_height[0] = 1;
  tile_pps.tile_row_height[1] = 1;
  tile_b.num_entry_point_offsets = 3;
  assert(bcm2711_rpivid_hevc_b_command_count(
           &tile_sps, &tile_pps, &tile_b) == 100);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(
           &command, &g_command_ops, NULL, g_commands,
           UINT64_C(0x100000), sizeof(g_commands)) == 0 &&
         bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, UINT64_C(0x230000), sizeof(g_bounce)) == 0 &&
         bcm2711_rpivid_hevc_b_job_append(
           &command, &bounce, &dpb, &tile_sps, &tile_pps, &tile_b,
           b_nal->data, 0, &job_dpb_plan, &job_plan) == 0);
  assert(job_plan.commands == 100 && job_plan.ctb_width == 2 &&
         job_plan.ctb_height == 2 && command.count == 100 &&
         command_word(g_commands, 44, 0) == UINT32_C(0x0060) &&
         command_word(g_commands, 44, 1) == 19u &&
         command_word(g_commands, 99, 0) == UINT32_C(0x0038) &&
         command_word(g_commands, 99, 1) == job_plan.final_status);
  assert(bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_command_close(&command) == 0 &&
         bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);
  tile_b.num_entry_point_offsets = 2;
  assert(bcm2711_rpivid_hevc_b_command_count(
           &tile_sps, &tile_pps, &tile_b) == 0);

  assert(bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         dpb.generation == 4 && dpb.slot[2].present &&
         !dpb.slot[2].reference && dpb.slot[0].reference &&
         dpb.slot[1].reference);
  assert(bcm2711_rpivid_hevc_dpb_take_output(&dpb, &output_slot) == 0 &&
         output_slot == 2 && !dpb.slot[2].present &&
         bcm2711_rpivid_hevc_dpb_take_output(&dpb, &output_slot) == -EAGAIN &&
         bcm2711_rpivid_hevc_dpb_flush_output(&dpb, &output_slot) == 0 &&
         output_slot == 1 && dpb.slot[1].reference &&
         !dpb.slot[1].output_pending &&
         bcm2711_rpivid_hevc_dpb_flush_output(&dpb, &output_slot) ==
           -ENODATA);
  bcm2711_rpivid_hevc_dpb_close(&dpb);

  sps.log2_max_pic_order_cnt_lsb = 4;
  memset(&config, 0, sizeof(config));
  config.surface_count = 5;
  for (uint32_t index = 0; index < config.surface_count; index++)
    {
      config.surface[index].address =
        UINT64_C(0x01000000) + (uint64_t)index * UINT64_C(0x00010000);
      config.surface[index].size = 12288;
      config.surface[index].aux_address =
        UINT64_C(0x01800000) + (uint64_t)index * UINT64_C(0x00001000);
      config.surface[index].aux_size = 256;
    }
  memset(&dpb, 0, sizeof(dpb));
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == 0);
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &idr, &plan) == 0 &&
         plan.current_slot == 0 && plan.current_poc == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0);

  lt15 = p;
  lt15.pic_order_cnt_lsb = 8;
  memset(&lt15.short_term_ref_pic_set, 0,
         sizeof(lt15.short_term_ref_pic_set));
  lt15.short_term_ref_pic_set.num_negative_pics = 1;
  lt15.short_term_ref_pic_set.delta_poc_s0[0] = -8;
  lt15.short_term_ref_pic_set.used_by_curr_pic_s0[0] = true;
  lt15.num_ref_idx_l0_active_minus1 = 0;
  lt15.collocated_ref_idx = 0;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &lt15, &plan) == 0 &&
         plan.current_poc == 8 && plan.rps_count == 1 &&
         plan.rps[0].slot == 0 && plan.l0_count == 1 && plan.l0[0] == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         dpb.slot[1].pic_order_cnt == 8);

  lt16 = p;
  lt16.pic_order_cnt_lsb = 0;
  memset(&lt16.short_term_ref_pic_set, 0,
         sizeof(lt16.short_term_ref_pic_set));
  lt16.num_long_term_total = 1;
  lt16.long_term_ref[0].poc_lsb = 0;
  lt16.long_term_ref[0].used_by_current = true;
  lt16.long_term_ref[0].delta_poc_msb_present = true;
  lt16.long_term_ref[0].delta_poc_msb_cycle = 1;
  lt16.num_ref_idx_l0_active_minus1 = 0;
  lt16.collocated_ref_idx = 0;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &lt16, &plan) == 0);
  assert(plan.current_poc == 16 && plan.rps_count == 0 &&
         plan.lt_count == 1 && plan.lt[0].slot == 0 &&
         plan.lt[0].pic_order_cnt == 0 && plan.lt[0].used_by_current &&
         plan.l0_count == 1 && plan.l0[0] == 0 &&
         plan.rps_mask == UINT16_C(0x0001) &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         dpb.slot[0].long_term && !dpb.slot[1].reference &&
         !dpb.slot[1].long_term && !dpb.slot[2].long_term);

  lt17 = p;
  lt17.pic_order_cnt_lsb = 1;
  memset(&lt17.short_term_ref_pic_set, 0,
         sizeof(lt17.short_term_ref_pic_set));
  lt17.short_term_ref_pic_set.num_negative_pics = 1;
  lt17.short_term_ref_pic_set.delta_poc_s0[0] = -1;
  lt17.short_term_ref_pic_set.used_by_curr_pic_s0[0] = true;
  lt17.num_long_term_total = 1;
  lt17.long_term_ref[0].poc_lsb = 0;
  lt17.long_term_ref[0].used_by_current = true;
  lt17.num_ref_idx_l0_active_minus1 = 1;
  lt17.collocated_ref_idx = 0;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &lt17, &plan) == 0);
  assert(plan.current_poc == 17 && plan.rps_count == 1 &&
         plan.rps[0].slot == 2 && plan.lt_count == 1 &&
         plan.lt[0].slot == 0 && plan.lt[0].pic_order_cnt == 0 &&
         !plan.lt[0].pic_order_cnt_lsb && plan.l0_count == 2 &&
         plan.l0[0] == 2 && plan.l0[1] == 0 &&
         plan.rps_mask == UINT16_C(0x0005) && plan.collocated_slot == 2 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         dpb.slot[0].long_term && !dpb.slot[2].long_term);

  lt18 = p;
  lt18.pic_order_cnt_lsb = 2;
  memset(&lt18.short_term_ref_pic_set, 0,
         sizeof(lt18.short_term_ref_pic_set));
  lt18.short_term_ref_pic_set.num_negative_pics = 1;
  lt18.short_term_ref_pic_set.delta_poc_s0[0] = -1;
  lt18.short_term_ref_pic_set.used_by_curr_pic_s0[0] = true;
  lt18.num_long_term_total = 1;
  lt18.long_term_ref[0].poc_lsb = 0;
  lt18.long_term_ref[0].used_by_current = true;
  lt18.num_ref_idx_l0_active_minus1 = 1;
  lt18.collocated_ref_idx = 0;
  assert(bcm2711_rpivid_hevc_p_command_count(&sps, &pps, &lt18) == 76);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(
           &command, &g_command_ops, NULL, g_commands,
           UINT64_C(0x100000), sizeof(g_commands)) == 0);
  memset(&bounce, 0, sizeof(bounce));
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, UINT64_C(0x240000), sizeof(g_bounce)) == 0);
  assert(bcm2711_rpivid_hevc_p_job_append(
           &command, &bounce, &dpb, &sps, &pps, &lt18, p_nal->data, 0,
           &job_dpb_plan, &job_plan) == 0);
  assert(job_plan.commands == 76 && job_dpb_plan.current_poc == 18 &&
         job_dpb_plan.lt_count == 1 && job_dpb_plan.lt[0].slot == 0 &&
         job_dpb_plan.l0_count == 2 && job_dpb_plan.l0[0] == 3 &&
         job_dpb_plan.l0[1] == 0 && job_plan.messages[1] == UINT16_C(0x63) &&
         job_plan.messages[2] == 17 && job_plan.messages[9] == UINT16_C(0x70) &&
         job_plan.messages[10] == 0);
  assert(bcm2711_rpivid_command_seal(&command) == 0 && g_flushes == 7 &&
         bcm2711_rpivid_command_reset(&command) == 0 &&
         bcm2711_rpivid_command_close(&command) == 0 &&
         bcm2711_rpivid_bitstream_bounce_reset(&bounce) == 0 &&
         bcm2711_rpivid_bitstream_bounce_close(&bounce) == 0);
  sps.scaling_list_enabled = true;
  memset(&sps.scaling_list, 20, sizeof(sps.scaling_list));
  pps.scaling_list = sps.scaling_list;
  assert(bcm2711_rpivid_hevc_p_command_count(&sps, &pps, &lt18) == 1092);
  memset(&command, 0, sizeof(command));
  assert(bcm2711_rpivid_command_initialize(
           &command, &g_command_ops, NULL, g_commands,
           UINT64_C(0x100000), sizeof(g_commands)) == 0);
  memset(&bounce, 0, sizeof(bounce));
  assert(bcm2711_rpivid_bitstream_bounce_initialize(
           &bounce, g_bounce, UINT64_C(0x260000), sizeof(g_bounce)) == 0);
  assert(bcm2711_rpivid_hevc_p_job_append(
           &command, &bounce, &dpb, &sps, &pps, &lt18, p_nal->data, 0,
           &job_dpb_plan, &job_plan) == 0 && job_plan.commands == 1092 &&
         command.count == 1092);
  bcm2711_rpivid_hevc_dpb_close(&dpb);

  sps.log2_max_pic_order_cnt_lsb = 16u;
  memset(&config, 0, sizeof(config));
  config.surface_count = 1;
  config.surface[0].address = UINT64_C(0x01000000);
  config.surface[0].size = 12288;
  config.surface[0].aux_address = UINT64_C(0x01800000);
  config.surface[0].aux_size = 256;
  memset(&dpb, 0, sizeof(dpb));
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &config) == 0 &&
         bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &idr, &plan) == 0 &&
         plan.current_poc == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_release_output(&dpb, 0) == 0);
  next = idr;
  next.nal_unit_type = BCM2711_RPIVID_HEVC_NAL_TRAIL_N;
  next.slice_type = 2u;
  next.slice_temporal_mvp_enabled = false;
  next.pic_order_cnt_lsb = 30000u;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next, &plan) == 0 &&
         plan.current_poc == 30000 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_release_output(&dpb, 0) == 0);
  next.pic_order_cnt_lsb = 60000u;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next, &plan) == 0 &&
         plan.current_poc == 60000 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_release_output(&dpb, 0) == 0);
  next.pic_order_cnt_lsb = 10u;
  assert(bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &next, &plan) == 0 &&
         plan.current_poc == 65546 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_release_output(&dpb, 0) == 0);
  bcm2711_rpivid_hevc_dpb_close(&dpb);
  return 0;
}
