/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_job_runner.h"
#include "drivers/media/bcm2711_rpivid_hevc_prob.h"

#define HEVC_BASE ((uintptr_t)0x00400000u)
#define MAX_FILE 4096u
#define MAX_NALS 16u

struct nal_s
{
  uint8_t data[256];
  size_t size;
};

struct fake_s
{
  void *allocations[10];
  unsigned int allocation_count;
  unsigned int frees;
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

static void *fake_allocate(void *context, size_t alignment, size_t size)
{
  struct fake_s *fake = context;
  unsigned int index = fake->allocation_count++;
  void *memory = aligned_alloc(alignment, size);

  assert(index < 10u && alignment == 64u && size != 0u && memory != NULL);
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
  (void)context;
  assert(memory != NULL && size != 0u);
  return 0;
}

static int fake_invalidate(void *context, const void *memory, size_t size)
{
  (void)context;
  assert(memory != NULL && size != 0u);
  return 0;
}

static int fake_write(void *context, uintptr_t address, uint32_t value)
{
  (void)context;
  assert(address >= HEVC_BASE);
  (void)value;
  return 0;
}

static int fake_read(void *context, uintptr_t address, uint32_t *value)
{
  (void)context;
  assert(address >= HEVC_BASE && value != NULL);
  *value = 0;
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

int main(int argc, char **argv)
{
  struct bcm2711_rpivid_buffers_config_s buffer_config =
  {
    2048, 4096, 4096, 4096, 98304, 4096, 3
  };
  struct bcm2711_rpivid_buffers_s buffers;
  struct bcm2711_rpivid_phase1_s phase1;
  struct bcm2711_rpivid_phase2_s phase2;
  struct bcm2711_rpivid_hevc_dpb_config_s dpb_config;
  struct bcm2711_rpivid_hevc_dpb_s dpb;
  struct bcm2711_rpivid_hevc_job_runner_s runner;
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_pps_s dep_pps;
  struct bcm2711_rpivid_hevc_slice_s idr;
  struct bcm2711_rpivid_hevc_slice_s p0;
  struct bcm2711_rpivid_hevc_slice_s p1;
  struct bcm2711_rpivid_hevc_slice_s bad;
  struct bcm2711_rpivid_hevc_slice_s dep_first;
  struct bcm2711_rpivid_hevc_slice_s dep_second;
  struct bcm2711_rpivid_hevc_slice_s dep_third;
  struct bcm2711_rpivid_hevc_slice_s dep_fourth;
  struct bcm2711_rpivid_hevc_slice_packet_s packets[2];
  struct bcm2711_rpivid_hevc_slice_packet_s dep_packets[4];
  struct bcm2711_rpivid_hevc_dpb_plan_s dpb_plan;
  struct nal_s nals[MAX_NALS];
  struct nal_s *idr_nal = NULL;
  struct nal_s *p_nal[2] = { NULL, NULL };
  struct fake_s fake;
  uint8_t file[MAX_FILE];
  unsigned int p_count = 0;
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
  {
    struct nal_s *sps_nal = NULL;
    struct nal_s *pps_nal = NULL;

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

  memset(&fake, 0, sizeof(fake));
  memset(&buffers, 0, sizeof(buffers));
  assert(bcm2711_rpivid_buffers_initialize(&buffers, &g_buffer_ops, &fake,
                                            &buffer_config) == 0);
  memset(&phase1, 0, sizeof(phase1));
  memset(&phase2, 0, sizeof(phase2));
  assert(bcm2711_rpivid_phase1_initialize(&phase1, &g_phase1_ops, &fake,
                                           HEVC_BASE) == 0 &&
         bcm2711_rpivid_phase2_initialize(&phase2, &g_phase2_ops, &fake,
                                           HEVC_BASE) == 0);
  memset(&dpb_config, 0, sizeof(dpb_config));
  dpb_config.surface_count = 3u;
  for (uint32_t slot = 0; slot < 3u; slot++)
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
  assert(bcm2711_rpivid_hevc_dpb_initialize(&dpb, &dpb_config) == 0 &&
         bcm2711_rpivid_hevc_dpb_prepare(&dpb, &sps, &pps, &idr,
                                         &dpb_plan) == 0 &&
         bcm2711_rpivid_hevc_dpb_commit(&dpb, &dpb_plan) == 0);

  packets[0] = (struct bcm2711_rpivid_hevc_slice_packet_s)
    { &p0, p_nal[0]->data, 0u };
  packets[1] = (struct bcm2711_rpivid_hevc_slice_packet_s)
    { &p1, p_nal[1]->data, 0u };
  memset(&runner, 0, sizeof(runner));
  assert(bcm2711_rpivid_hevc_job_initialize_dpb(
           &runner, &buffers, &phase1, &phase2, &dpb) == 0 &&
         bcm2711_rpivid_hevc_job_prepare_prediction_frame(
           &runner, &sps, &pps, packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P, 384u) == 0);
  assert(runner.state == BCM2711_RPIVID_JOB_PREPARED && runner.dpb_pending &&
         dpb.generation == 1u && runner.dpb_plan.current_slot == 1u &&
         runner.dpb_plan.current_poc == 1u &&
         runner.command.count == 168u &&
         runner.phase1_plan.cmd_count == 168u &&
         runner.phase2_plan.count == 80u &&
         bcm2711_rpivid_hevc_job_close(&runner) == 0);

  assert(bcm2711_rpivid_hevc_job_initialize_dpb(
           &runner, &buffers, &phase1, &phase2, &dpb) == 0);
  bad = p1;
  bad.temporal_id_plus1 = 2u;
  packets[1].slice = &bad;
  assert(bcm2711_rpivid_hevc_job_prepare_prediction_frame(
           &runner, &sps, &pps, packets, 2u,
           BCM2711_RPIVID_HEVC_SLICE_P, 384u) == -EINVAL &&
         runner.state == BCM2711_RPIVID_JOB_READY &&
         !runner.dpb_pending && runner.command.count == 0u &&
         dpb.generation == 1u &&
         bcm2711_rpivid_hevc_job_close(&runner) == 0);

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
  dep_packets[0] = (struct bcm2711_rpivid_hevc_slice_packet_s)
    { &dep_first, p_nal[0]->data, 0u };
  dep_packets[1] = (struct bcm2711_rpivid_hevc_slice_packet_s)
    { &dep_second, p_nal[1]->data, 0u };
  dep_packets[2] = (struct bcm2711_rpivid_hevc_slice_packet_s)
    { &dep_third, p_nal[1]->data, 0u };
  dep_packets[3] = (struct bcm2711_rpivid_hevc_slice_packet_s)
    { &dep_fourth, p_nal[1]->data, 0u };
  assert(bcm2711_rpivid_hevc_job_initialize_dpb(
           &runner, &buffers, &phase1, &phase2, &dpb) == 0 &&
         bcm2711_rpivid_hevc_job_prepare_prediction_frame(
           &runner, &sps, &dep_pps, dep_packets, 4u,
           BCM2711_RPIVID_HEVC_SLICE_P, 384u) == 0);
  assert(runner.state == BCM2711_RPIVID_JOB_PREPARED && runner.dpb_pending &&
         runner.command.count == 168u &&
         runner.phase1_plan.cmd_count == 168u &&
         runner.phase2_plan.count == 80u &&
         bcm2711_rpivid_hevc_job_close(&runner) == 0);

  bcm2711_rpivid_buffers_release(&buffers);
  assert(fake.frees == 10u);
  bcm2711_rpivid_hevc_dpb_close(&dpb);
  return 0;
}
