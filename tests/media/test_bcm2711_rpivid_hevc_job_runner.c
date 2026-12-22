/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_hevc_job_runner.h"

#define HEVC_BASE ((uintptr_t)0x00400000u)

static const uint8_t g_sps[27] =
{
  0x42, 0x01, 0x01, 0x01, 0x60, 0x00, 0x00, 0x03, 0x00, 0xb0,
  0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00, 0x5d, 0xa0, 0x20,
  0x81, 0x05, 0xe4, 0xe4, 0xb4, 0x9a, 0xc8
};
static const uint8_t g_pps[10] =
{
  0x44, 0x01, 0xc5, 0x92, 0x72, 0x8a, 0x6d, 0x38, 0xa6, 0x51
};
static const uint8_t g_slice[11] =
{
  0x26, 0x01, 0xb3, 0xc4, 0x32, 0x19, 0x30, 0xde, 0xad, 0xbe, 0xef
};

struct fake_s
{
  void *allocations[8];
  unsigned int allocations_count;
  unsigned int frees;
  unsigned int discard_calls;
  unsigned int invalidate_calls;
  unsigned int writes;
  unsigned int reads;
  int fail_write;
  uint32_t cfstatus;
  uint32_t cfnum;
  uint32_t status;
};

bool up_interrupt_context(void)
{
  return false;
}

static void *fake_allocate(void *context, size_t alignment, size_t size)
{
  struct fake_s *fake = context;
  void *memory = aligned_alloc(alignment, size);

  assert(memory != NULL && alignment == 64 &&
         fake->allocations_count < 8);
  memset(memory, 0xaa, size);
  fake->allocations[fake->allocations_count++] = memory;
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
  for (unsigned int i = 0; i < fake->allocations_count; i++)
    {
      if (fake->allocations[i] == memory)
        {
          return UINT64_C(0x01000000) + i * UINT64_C(0x00100000);
        }
    }
  assert(false);
  return 0;
}

static int fake_discard(void *context, const void *memory, size_t size)
{
  struct fake_s *fake = context;
  assert(memory != NULL && size > 0);
  fake->discard_calls++;
  return 0;
}

static int fake_invalidate(void *context, const void *memory, size_t size)
{
  struct fake_s *fake = context;
  assert(memory != NULL && size > 0);
  fake->invalidate_calls++;
  return 0;
}

static int fake_write(void *context, uintptr_t address, uint32_t value)
{
  static const uint32_t phase1_offsets[] =
  {
    0x50, 0x54, 0x58, 0x5c, 0x70, 0x6c
  };
  struct fake_s *fake = context;
  unsigned int index = fake->writes++;
  uint32_t offset = (uint32_t)(address - HEVC_BASE);

  (void)value;
  assert(address >= HEVC_BASE);
  {
    bool phase1 = false;

    for (unsigned int i = 0; i < sizeof(phase1_offsets) /
                                 sizeof(phase1_offsets[0]); i++)
      {
        phase1 |= offset == phase1_offsets[i];
      }
    assert(phase1 || (offset >= 0x8000 && offset <= 0x93fc));
  }
  return (int)index == fake->fail_write ? -EIO : 0;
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

static void init_controllers(struct bcm2711_rpivid_phase1_s *p1,
                             struct bcm2711_rpivid_phase2_s *p2,
                             struct fake_s *fake)
{
  memset(p1, 0, sizeof(*p1));
  memset(p2, 0, sizeof(*p2));
  assert(bcm2711_rpivid_phase1_initialize(p1, &g_phase1_ops, fake,
                                          HEVC_BASE) == 0);
  assert(bcm2711_rpivid_phase2_initialize(p2, &g_phase2_ops, fake,
                                          HEVC_BASE) == 0);
}

int main(void)
{
  struct bcm2711_rpivid_hevc_sps_s sps;
  struct bcm2711_rpivid_hevc_pps_s pps;
  struct bcm2711_rpivid_hevc_slice_s slice;
  struct bcm2711_rpivid_buffers_config_s config =
  {
    1024, 4096, 4096, 4096, 24576, 512, 1
  };
  struct bcm2711_rpivid_buffers_s buffers;
  struct bcm2711_rpivid_phase1_s phase1;
  struct bcm2711_rpivid_phase2_s phase2;
  struct bcm2711_rpivid_hevc_job_runner_s runner;
  struct bcm2711_rpivid_irq_s irq;
  struct bcm2711_rpivid_hevc_slice_s second_slice;
  struct bcm2711_rpivid_hevc_slice_packet_s packets[2];
  struct fake_s fake;

  memset(&fake, 0, sizeof(fake));
  fake.fail_write = -1;
  assert(bcm2711_rpivid_hevc_sps_parse(g_sps, sizeof(g_sps), &sps) == 0);
  assert(bcm2711_rpivid_hevc_pps_parse(g_pps, sizeof(g_pps), &sps, &pps) == 0);
  assert(bcm2711_rpivid_hevc_slice_parse(g_slice, sizeof(g_slice), &sps,
                                          &pps, &slice) == 0);
  memset(&buffers, 0, sizeof(buffers));
  assert(bcm2711_rpivid_buffers_initialize(&buffers, &g_buffer_ops, &fake,
                                            &config) == 0);
  init_controllers(&phase1, &phase2, &fake);
  reset_irq(&irq);
  memset(&runner, 0, sizeof(runner));
  assert(bcm2711_rpivid_hevc_job_initialize(&runner, &buffers, &phase1,
                                               &phase2) == 0);
  assert(bcm2711_rpivid_hevc_job_prepare(
           &runner, &sps, &pps, &slice, g_slice, 0, 96) == 0);
  assert(runner.state == BCM2711_RPIVID_JOB_PREPARED &&
         runner.command.count == 60 && runner.command.sealed &&
         runner.bounce.used == 64 && runner.phase1_plan.cmd_count == 60 &&
         runner.phase2_plan.count == 80 &&
         runner.phase1_plan.pu_base == UINT32_C(0x44000) &&
         runner.phase1_plan.pu_stride == 64);
  assert(fake.writes == 0 && fake.reads == 0);
  assert(bcm2711_rpivid_hevc_job_submit(&runner, &irq) == 0 &&
         runner.state == BCM2711_RPIVID_JOB_PHASE1 && fake.writes == 6);
  assert(bcm2711_rpivid_hevc_job_poll(&runner) == -EAGAIN);
  irq.active1_dispatches++;
  fake.cfstatus = 60;
  fake.cfnum = 60;
  assert(bcm2711_rpivid_hevc_job_poll(&runner) == -EAGAIN &&
         runner.state == BCM2711_RPIVID_JOB_PHASE2 && fake.writes == 86 &&
         fake.reads == 3);
  irq.active2_dispatches++;
  assert(bcm2711_rpivid_hevc_job_poll(&runner) == 1 &&
         runner.state == BCM2711_RPIVID_JOB_DONE &&
         fake.invalidate_calls == 2);
  assert(bcm2711_rpivid_hevc_job_close(&runner) == 0 &&
         runner.identity == NULL);

  /* Retry on the same idle controllers and owned workspace. */
  assert(bcm2711_rpivid_hevc_job_initialize(&runner, &buffers, &phase1,
                                               &phase2) == 0);
  pps.entropy_coding_sync_enabled = true;
  assert(bcm2711_rpivid_hevc_job_prepare(
           &runner, &sps, &pps, &slice, g_slice, 0, 96) == 0 &&
         runner.state == BCM2711_RPIVID_JOB_PREPARED &&
         runner.command.count == 60 && runner.phase1_plan.cmd_count == 60 &&
         runner.phase2_plan.count == 80 && fake.writes == 86);
  assert(bcm2711_rpivid_hevc_job_close(&runner) == 0 &&
         runner.identity == NULL);
  pps.entropy_coding_sync_enabled = false;
  slice.num_entry_point_offsets = 1;

  assert(bcm2711_rpivid_hevc_job_initialize(&runner, &buffers, &phase1,
                                               &phase2) == 0);
  assert(bcm2711_rpivid_hevc_job_prepare(
           &runner, &sps, &pps, &slice, g_slice, 0, 96) == -EINVAL &&
         runner.state == BCM2711_RPIVID_JOB_READY &&
         runner.command.identity == NULL && runner.bounce.identity == NULL &&
         fake.writes == 86);
  slice.num_entry_point_offsets = 0;
  assert(bcm2711_rpivid_hevc_job_prepare(
           &runner, &sps, &pps, &slice, g_slice, 0, 96) == 0);
  fake.fail_write = (int)fake.writes;
  assert(bcm2711_rpivid_hevc_job_submit(&runner, &irq) == -EIO &&
         runner.state == BCM2711_RPIVID_JOB_FAULT);
  fake.fail_write = -1;
  assert(bcm2711_rpivid_hevc_job_recover_close(&runner) == 0 &&
         runner.identity == NULL);

  init_controllers(&phase1, &phase2, &fake);
  sps.height = 128;
  pps.entropy_coding_sync_enabled = true;
  second_slice = slice;
  second_slice.first_slice_segment_in_pic = false;
  second_slice.slice_segment_address = 1;
  packets[0].slice = &slice;
  packets[0].nal = g_slice;
  packets[0].dma_address = 0;
  packets[1].slice = &second_slice;
  packets[1].nal = g_slice;
  packets[1].dma_address = 0;
  assert(bcm2711_rpivid_hevc_job_initialize(&runner, &buffers, &phase1,
                                               &phase2) == 0);
  assert(bcm2711_rpivid_hevc_job_prepare_picture(
           &runner, &sps, &pps, packets, 2, 192) == 0 &&
         runner.state == BCM2711_RPIVID_JOB_PREPARED &&
         runner.command.count == 120 && runner.phase1_plan.cmd_count == 120 &&
         runner.phase2_plan.count == 80 && runner.phase2_plan.num_rows == 2 &&
         runner.bounce.used == 128);
  assert(bcm2711_rpivid_hevc_job_submit(&runner, &irq) == 0 &&
         runner.state == BCM2711_RPIVID_JOB_PHASE1);
  irq.active1_dispatches++;
  fake.cfstatus = 120;
  fake.cfnum = 120;
  assert(bcm2711_rpivid_hevc_job_poll(&runner) == -EAGAIN &&
         runner.state == BCM2711_RPIVID_JOB_PHASE2);
  irq.active2_dispatches++;
  assert(bcm2711_rpivid_hevc_job_poll(&runner) == 1 &&
         runner.state == BCM2711_RPIVID_JOB_DONE &&
         bcm2711_rpivid_hevc_job_close(&runner) == 0);
  sps.height = 64;
  pps.entropy_coding_sync_enabled = false;

  init_controllers(&phase1, &phase2, &fake);
  assert(bcm2711_rpivid_hevc_job_initialize(&runner, &buffers, &phase1,
                                               &phase2) == 0);
  assert(bcm2711_rpivid_hevc_job_prepare(
           &runner, &sps, &pps, &slice, g_slice, 0, 96) == 0);
  assert(bcm2711_rpivid_hevc_job_submit(&runner, &irq) == 0);
  irq.active1_dispatches++;
  fake.cfstatus = 59;
  fake.cfnum = 60;
  fake.status = BCM2711_RPIVID_PHASE1_PU_EXHAUSTED;
  assert(bcm2711_rpivid_hevc_job_poll(&runner) == -ENOSPC &&
         runner.state == BCM2711_RPIVID_JOB_FAULT &&
         bcm2711_rpivid_hevc_job_recover_close(&runner) == -EBUSY);

  bcm2711_rpivid_buffers_release(&buffers);
  assert(fake.frees == 6);
  return 0;
}
