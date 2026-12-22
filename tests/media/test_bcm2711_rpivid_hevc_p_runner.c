/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_job_runner.h"

#define HEVC_BASE ((uintptr_t)0x00400000u)
#define MAX_FILE 4096u
#define MAX_NALS 8u

struct nal_s
{
  uint8_t data[128];
  size_t size;
};

struct fake_s
{
  void *allocations[10];
  unsigned int allocation_count;
  unsigned int frees;
  unsigned int discards;
  unsigned int invalidations;
  unsigned int writes;
  unsigned int reads;
  uint32_t write_offsets[320];
  uint32_t write_values[320];
  uintptr_t invalidated[8];
  uint32_t cfstatus;
  uint32_t cfnum;
  uint32_t status;
};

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

static void *fake_allocate(void *context, size_t alignment, size_t size)
{
  struct fake_s *fake = context;
  unsigned int index = fake->allocation_count++;
  void *memory = aligned_alloc(alignment, size);

  assert(index < 10 && alignment == 64 && size > 0);
  assert(memory != NULL);
  memset(memory, 0xaa, size);
  fake->allocations[index] = memory;
  return memory;
}

static void fake_free(void *context, void *memory)
{
  struct fake_s *fake = context;

  free(memory);
  fake->frees++;
}

static uint64_t fake_address(void *context, const void *memory)
{
  struct fake_s *fake = context;

  for (unsigned int index = 0; index < fake->allocation_count; index++)
    {
      if (fake->allocations[index] == memory)
        {
          return UINT64_C(0x01000000) +
                 (uint64_t)index * UINT64_C(0x00100000);
        }
    }
  assert(false);
  return 0;
}

static int fake_discard(void *context, const void *memory, size_t size)
{
  struct fake_s *fake = context;

  assert(memory != NULL && size > 0);
  fake->discards++;
  return 0;
}

static int fake_invalidate(void *context, const void *memory, size_t size)
{
  struct fake_s *fake = context;

  assert(memory != NULL && size > 0);
  assert(fake->invalidations < 8);
  fake->invalidated[fake->invalidations] = (uintptr_t)memory;
  fake->invalidations++;
  return 0;
}

static int fake_write(void *context, uintptr_t address, uint32_t value)
{
  struct fake_s *fake = context;
  unsigned int index = fake->writes++;

  assert(address >= HEVC_BASE && index < 320);
  fake->write_offsets[index] = (uint32_t)(address - HEVC_BASE);
  fake->write_values[index] = value;
  return 0;
}

static int fake_read(void *context, uintptr_t address, uint32_t *value)
{
  struct fake_s *fake = context;
  uint32_t offset = (uint32_t)(address - HEVC_BASE);

  fake->reads++;
  assert(offset == 0x74 || offset == 0x70 || offset == 0x38);
  *value = offset == 0x74 ? fake->cfstatus :
           offset == 0x70 ? fake->cfnum : fake->status;
  return 0;
}

static const struct bcm2711_rpivid_buffers_ops_s g_buffer_ops =
{
  .allocate = fake_allocate,
  .free = fake_free,
  .device_address = fake_address,
  .cache_discard = fake_discard,
  .cache_invalidate = fake_invalidate
};

static const struct bcm2711_rpivid_phase1_ops_s g_phase1_ops =
{
  .write32 = fake_write,
  .read32 = fake_read
};

static const struct bcm2711_rpivid_phase2_ops_s g_phase2_ops =
{
  .write32 = fake_write
};

static void reset_irq(struct bcm2711_rpivid_irq_s *irq)
{
  memset(irq, 0, sizeof(*irq));
  irq->identity = irq;
  irq->ready = true;
  irq->attached = true;
  irq->active = true;
  irq->active1_dispatches = 3;
  irq->active2_dispatches = 4;
  irq->dispatches = 4;
}

static void run_job(struct bcm2711_rpivid_hevc_job_runner_s *runner,
                    struct bcm2711_rpivid_irq_s *irq,
                    struct fake_s *fake, uint32_t command_count,
                    unsigned int phase2_write_base)
{
  assert(bcm2711_rpivid_hevc_job_submit(runner, irq) == 0);
  irq->active1_dispatches++;
  fake->cfstatus = command_count;
  fake->cfnum = command_count;
  assert(bcm2711_rpivid_hevc_job_poll(runner) == -EAGAIN &&
         runner->state == BCM2711_RPIVID_JOB_PHASE2 &&
         fake->writes == phase2_write_base + 86u);
  irq->active2_dispatches++;
  assert(bcm2711_rpivid_hevc_job_poll(runner) == 1 &&
         runner->state == BCM2711_RPIVID_JOB_DONE);
}

int main(int argc, char **argv)
{
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s idr;
  struct bcm2711_rpivid_hevc_slice_s p;
  struct bcm2711_rpivid_hevc_slice_s b;
  struct nal_s nals[MAX_NALS];
  struct nal_s *sps_nal = NULL;
  struct nal_s *pps_nal = NULL;
  struct nal_s *idr_nal = NULL;
  struct nal_s *p_nal = NULL;
  struct nal_s *b_nal = NULL;
  struct bcm2711_rpivid_buffers_config_s buffer_config =
  {
    1024, 4096, 4096, 4096, 12288, 256, 3
  };
  struct bcm2711_rpivid_buffers_s buffers;
  struct bcm2711_rpivid_phase1_s phase1;
  struct bcm2711_rpivid_phase2_s phase2;
  struct bcm2711_rpivid_hevc_dpb_config_s dpb_config;
  struct bcm2711_rpivid_hevc_dpb_s dpb;
  struct bcm2711_rpivid_hevc_job_runner_s runner;
  struct bcm2711_rpivid_irq_s irq;
  struct fake_s fake;
  uint8_t file[MAX_FILE];
  FILE *input;
  size_t file_size;
  size_t count;
  unsigned int phase2_base;
  uint8_t output_slot;
  uint32_t display_slot;
  uint8_t copied_output[12288];
  size_t copied;

  assert(argc == 3);
  input = fopen(argv[1], "rb");
  assert(input != NULL);
  file_size = fread(file, 1, sizeof(file), input);
  assert(ferror(input) == 0 && feof(input) && file_size < sizeof(file));
  fclose(input);
  count = split_annexb(file, file_size, nals, MAX_NALS);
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

  memset(&fake, 0, sizeof(fake));
  memset(&buffers, 0, sizeof(buffers));
  assert(bcm2711_rpivid_buffers_initialize(&buffers, &g_buffer_ops, &fake,
                                            &buffer_config) == 0);
  assert(fake.allocation_count == 10 && buffers.output_count == 3);
  memset(&phase1, 0, sizeof(phase1));
  memset(&phase2, 0, sizeof(phase2));
  assert(bcm2711_rpivid_phase1_initialize(&phase1, &g_phase1_ops, &fake,
                                           HEVC_BASE) == 0);
  assert(bcm2711_rpivid_phase2_initialize(&phase2, &g_phase2_ops, &fake,
                                           HEVC_BASE) == 0);
  memset(&dpb_config, 0, sizeof(dpb_config));
  dpb_config.surface_count = 3;
  for (uint32_t slot = 0; slot < 3; slot++)
    {
      const struct bcm2711_rpivid_buffer_s *output =
        bcm2711_rpivid_buffers_output(&buffers, slot);
      const struct bcm2711_rpivid_buffer_s *aux =
        bcm2711_rpivid_buffers_aux(&buffers, slot);

      dpb_config.surface[slot].address = output->device_address;
      dpb_config.surface[slot].size = output->size;
      dpb_config.surface[slot].aux_address = aux->device_address;
      dpb_config.surface[slot].aux_size = aux->size;
    }
  memset(&dpb, 0, sizeof(dpb));
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &dpb_config) == 0);
  reset_irq(&irq);
  memset(&runner, 0, sizeof(runner));
  assert(bcm2711_rpivid_hevc_job_initialize_dpb(
           &runner, &buffers, &phase1, &phase2, &dpb) == 0);
  idr.nal_unit_type = BCM2711_RPIVID_HEVC_NAL_CRA;
  assert(bcm2711_rpivid_hevc_job_prepare_frame(
           &runner, &sps, &pps, &idr, idr_nal->data, 0, 96) == 0);
  assert(runner.dpb_pending && dpb.generation == 0 &&
         runner.dpb_plan.current_slot == 0 &&
         runner.dpb_plan.current_poc == 0 && runner.command.count == 60);
  phase2_base = fake.writes;
  run_job(&runner, &irq, &fake, 60, phase2_base);
  assert(bcm2711_rpivid_hevc_job_copy_output(
           &runner, 0, copied_output, sizeof(copied_output), &copied) == 0 &&
         copied == sizeof(copied_output));
  assert(bcm2711_rpivid_hevc_job_copy_output(
           &runner, 1, copied_output, sizeof(copied_output), &copied) == -ENODATA);
  assert(bcm2711_rpivid_hevc_job_copy_output(
           &runner, 0, copied_output, 16, &copied) == -ENOSPC);
  assert(dpb.generation == 1 && dpb.slot[0].present &&
         dpb.slot[0].reference && !runner.dpb_pending &&
         fake.invalidations == 2 &&
         fake.invalidated[0] == (uintptr_t)buffers.aux.cpu &&
         fake.invalidated[1] == (uintptr_t)buffers.output.cpu &&
         bcm2711_rpivid_hevc_dpb_take_output(&dpb, &output_slot) == -EAGAIN &&
         bcm2711_rpivid_hevc_job_close(&runner) == 0);

  assert(bcm2711_rpivid_hevc_job_initialize_dpb(
           &runner, &buffers, &phase1, &phase2, &dpb) == 0);
  assert(bcm2711_rpivid_hevc_job_prepare_frame(
           &runner, &sps, &pps, &p, p_nal->data, 0, 96) == 0);
  assert(runner.dpb_pending && dpb.generation == 1 &&
         runner.dpb_plan.current_slot == 1 &&
         runner.dpb_plan.current_poc == 2 &&
         runner.command.count == 68 && runner.phase2_plan.count == 80);
  phase2_base = fake.writes;
  run_job(&runner, &irq, &fake, 68, phase2_base);
  assert(bcm2711_rpivid_hevc_job_copy_output(
           &runner, 0, copied_output, sizeof(copied_output), &copied) == 0 &&
         copied == sizeof(copied_output));
  assert(bcm2711_rpivid_hevc_job_copy_output(
           &runner, 1, copied_output, sizeof(copied_output), &copied) == 0 &&
         copied == sizeof(copied_output));
  assert(bcm2711_rpivid_hevc_job_copy_output(
           &runner, 2, copied_output, sizeof(copied_output), &copied) == -ENODATA);
  assert(dpb.generation == 2 && dpb.slot[1].present &&
         dpb.slot[1].reference && dpb.slot[1].pic_order_cnt == 2 &&
         !runner.dpb_pending && fake.invalidations == 4 &&
         fake.invalidated[2] ==
           (uintptr_t)buffers.reference_aux[0].cpu &&
         fake.invalidated[3] ==
           (uintptr_t)buffers.reference_output[0].cpu &&
         fake.write_values[phase2_base + 6u + 74u] == 2u);
  assert(fake.write_offsets[phase2_base + 6u + 8u] == UINT32_C(0x9000) &&
         fake.write_values[phase2_base + 6u + 8u] ==
           (uint32_t)(buffers.output.device_address >> 6) &&
         fake.write_offsets[phase2_base + 6u + 10u] == UINT32_C(0x9008) &&
         fake.write_values[phase2_base + 6u + 10u] ==
           (uint32_t)((buffers.output.device_address + 8192u) >> 6) &&
         fake.write_offsets[phase2_base + 6u + 78u] == UINT32_C(0x8038) &&
         fake.write_values[phase2_base + 6u + 78u] ==
           (uint32_t)(buffers.aux.device_address >> 6));
  assert(bcm2711_rpivid_hevc_job_copy_next_output(
           &runner, false, &display_slot, copied_output, 16, &copied) == -ENOSPC);
  assert(bcm2711_rpivid_hevc_job_copy_next_output(
           &runner, false, &display_slot, copied_output,
           sizeof(copied_output), &copied) == 0 &&
         display_slot == 0 && copied == sizeof(copied_output) &&
         bcm2711_rpivid_hevc_job_close(&runner) == 0 &&
         dpb.slot[0].reference &&
         bcm2711_rpivid_hevc_dpb_take_output(&dpb, &output_slot) == -EAGAIN);

  input = fopen(argv[2], "rb");
  assert(input != NULL);
  file_size = fread(file, 1, sizeof(file), input);
  assert(ferror(input) == 0 && feof(input) && file_size < sizeof(file));
  fclose(input);
  count = split_annexb(file, file_size, nals, MAX_NALS);
  sps_nal = NULL;
  pps_nal = NULL;
  idr_nal = NULL;
  p_nal = NULL;
  b_nal = NULL;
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
  assert(bcm2711_rpivid_hevc_slice_parse(b_nal->data, b_nal->size, &sps,
                                         &pps, &b) == 0);
  assert(bcm2711_rpivid_hevc_job_initialize_dpb(
           &runner, &buffers, &phase1, &phase2, &dpb) == 0);
  assert(bcm2711_rpivid_hevc_job_prepare_frame(
           &runner, &sps, &pps, &b, b_nal->data, 0, 96) == 0);
  assert(runner.dpb_pending && dpb.generation == 3 &&
         runner.dpb_plan.current_slot == 2 &&
         runner.dpb_plan.current_poc == 1 &&
         runner.dpb_plan.l0_count == 1 && runner.dpb_plan.l1_count == 1 &&
         !runner.dpb_plan.no_backward_prediction &&
         runner.command.count == 76 && runner.phase2_plan.count == 80);
  phase2_base = fake.writes;
  run_job(&runner, &irq, &fake, 76, phase2_base);
  assert(dpb.generation == 4 && dpb.slot[2].present &&
         !dpb.slot[2].reference && dpb.slot[0].reference &&
         dpb.slot[1].reference && !runner.dpb_pending &&
         fake.invalidations == 6 &&
         fake.invalidated[4] ==
           (uintptr_t)buffers.reference_aux[1].cpu &&
         fake.invalidated[5] ==
           (uintptr_t)buffers.reference_output[1].cpu);
  assert(fake.write_offsets[phase2_base + 6u + 8u] == UINT32_C(0x9000) &&
         fake.write_values[phase2_base + 6u + 8u] ==
           (uint32_t)(buffers.output.device_address >> 6) &&
         fake.write_offsets[phase2_base + 6u + 12u] == UINT32_C(0x9010) &&
         fake.write_values[phase2_base + 6u + 12u] ==
           (uint32_t)(buffers.reference_output[0].device_address >> 6) &&
         fake.write_values[phase2_base + 6u + 74u] == 1u &&
         fake.write_values[phase2_base + 6u + 77u] ==
           (uint32_t)(buffers.reference_aux[1].device_address >> 6) &&
         fake.write_values[phase2_base + 6u + 78u] ==
           (uint32_t)(buffers.reference_aux[0].device_address >> 6));
  assert(bcm2711_rpivid_hevc_job_copy_next_output(
           &runner, false, &display_slot, copied_output,
           sizeof(copied_output), &copied) == 0 &&
         display_slot == 2 && copied == sizeof(copied_output) &&
         !dpb.slot[2].present &&
         bcm2711_rpivid_hevc_job_close(&runner) == 0 &&
         bcm2711_rpivid_hevc_dpb_take_output(&dpb, &output_slot) == -EAGAIN &&
         bcm2711_rpivid_hevc_dpb_flush_output(&dpb, &output_slot) == 0 &&
         output_slot == 1 && dpb.slot[1].reference &&
         !dpb.slot[1].output_pending);
  bcm2711_rpivid_buffers_release(&buffers);
  assert(fake.frees == 10);
  bcm2711_rpivid_hevc_dpb_close(&dpb);
  return 0;
}
