/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/media/bcm2711_rpivid_phase1.h"

#define HEVC_BASE ((uintptr_t)0x00400000u)
#define COMMAND_DEVICE UINT64_C(0x00100000)
#define PU_DEVICE UINT64_C(0x00200000)
#define COEFF_DEVICE UINT64_C(0x00300000)
#define MAX_EVENTS 32u

struct fake_phase1_s
{
  uint32_t offsets[MAX_EVENTS];
  uint32_t values[MAX_EVENTS];
  unsigned int writes;
  unsigned int reads;
  int fail_write;
  int fail_read;
  uint32_t cfstatus;
  uint32_t cfnum;
  uint32_t status;
};

static bool g_interrupt_context;
static unsigned int g_flushes;

bool up_interrupt_context(void)
{
  return g_interrupt_context;
}

static int fake_flush(void *context, const uint8_t *buffer, size_t bytes)
{
  (void)context;
  (void)buffer;
  assert(bytes > 0 && (bytes & 63u) == 0);
  g_flushes++;
  return 0;
}

static const struct bcm2711_rpivid_command_ops_s g_command_ops =
{
  .flush = fake_flush
};

static int fake_write(void *context, uintptr_t address, uint32_t value)
{
  struct fake_phase1_s *fake = context;
  unsigned int index = fake->writes++;

  assert(address >= HEVC_BASE && address - HEVC_BASE <= 0x74u);
  if ((int)index == fake->fail_write)
    {
      return -EIO;
    }
  assert(index < MAX_EVENTS);
  fake->offsets[index] = (uint32_t)(address - HEVC_BASE);
  fake->values[index] = value;
  return 0;
}

static int fake_read(void *context, uintptr_t address, uint32_t *value)
{
  struct fake_phase1_s *fake = context;
  unsigned int index = fake->reads++;
  uint32_t offset;

  assert(fake != NULL && value != NULL && address >= HEVC_BASE);
  if ((int)index == fake->fail_read)
    {
      return -EIO;
    }
  offset = (uint32_t)(address - HEVC_BASE);
  switch (offset)
    {
    case BCM2711_RPIVID_PHASE1_CFSTATUS:
      *value = fake->cfstatus;
      break;
    case BCM2711_RPIVID_PHASE1_CFNUM:
      *value = fake->cfnum;
      break;
    case BCM2711_RPIVID_PHASE1_STATUS:
      *value = fake->status;
      break;
    default:
      assert(false);
    }
  return 0;
}

static const struct bcm2711_rpivid_phase1_ops_s g_phase1_ops =
{
  .write32 = fake_write,
  .read32 = fake_read
};

static _Alignas(BCM2711_RPIVID_COMMAND_ALIGNMENT) uint8_t g_command[256];

static void reset_fake(struct fake_phase1_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->fail_write = -1;
  fake->fail_read = -1;
}

static void reset_irq(struct bcm2711_rpivid_irq_s *irq)
{
  memset(irq, 0, sizeof(*irq));
  irq->identity = irq;
  irq->ready = true;
  irq->attached = true;
  irq->active = true;
  irq->active1_dispatches = 7;
  irq->dispatches = 7;
}

static void dispatch_active1(struct bcm2711_rpivid_irq_s *irq)
{
  irq->active1_dispatches++;
  irq->dispatches++;
  irq->observed_mask |= UINT32_C(1);
}

static int build_command(struct bcm2711_rpivid_command_s *command)
{
  g_flushes = 0;
  memset(command, 0, sizeof(*command));
  assert(bcm2711_rpivid_command_initialize(command, &g_command_ops, NULL,
                                           g_command, COMMAND_DEVICE,
                                           sizeof(g_command)) == 0);
  assert(bcm2711_rpivid_command_append(
           command, BCM2711_RPIVID_CMD_REG_SPS0, UINT32_C(0x11111111)) == 0);
  assert(bcm2711_rpivid_command_append(
           command, BCM2711_RPIVID_CMD_REG_TRANSFER, UINT32_C(0x22222222)) == 0);
  assert(bcm2711_rpivid_command_seal(command) == 0);
  return 0;
}

static void default_scratch(
  struct bcm2711_rpivid_phase1_scratch_s *scratch)
{
  scratch->pu_address = PU_DEVICE;
  scratch->coeff_address = COEFF_DEVICE;
  scratch->pu_size = 256;
  scratch->coeff_size = 512;
  scratch->pic_height_in_ctbs_y = 4;
}

static void initialize_phase1(struct bcm2711_rpivid_phase1_s *phase1,
                              struct fake_phase1_s *fake)
{
  reset_fake(fake);
  memset(phase1, 0, sizeof(*phase1));
  assert(bcm2711_rpivid_phase1_initialize(phase1, &g_phase1_ops, fake,
                                          HEVC_BASE) == 0);
}

int main(void)
{
  struct bcm2711_rpivid_command_s command;
  struct bcm2711_rpivid_phase1_scratch_s scratch;
  struct bcm2711_rpivid_phase1_plan_s plan;
  struct bcm2711_rpivid_phase1_s phase1;
  struct bcm2711_rpivid_irq_s irq;
  struct fake_phase1_s fake;
  static const uint32_t expected_offsets[6] =
  {
    BCM2711_RPIVID_PHASE1_PUWBASE,
    BCM2711_RPIVID_PHASE1_PUWSTRIDE,
    BCM2711_RPIVID_PHASE1_COEFFWBASE,
    BCM2711_RPIVID_PHASE1_COEFFWSTRIDE,
    BCM2711_RPIVID_PHASE1_CFNUM,
    BCM2711_RPIVID_PHASE1_CFBASE
  };
  unsigned int i;

  g_interrupt_context = false;
  memset(g_command, 0, sizeof(g_command));
  reset_fake(&fake);
  reset_irq(&irq);
  memset(&phase1, 0, sizeof(phase1));
  assert(bcm2711_rpivid_phase1_prepare(NULL, &scratch, &plan) == -EINVAL);
  assert(bcm2711_rpivid_phase1_initialize(NULL, &g_phase1_ops, &fake,
                                          HEVC_BASE) == -EINVAL);
  assert(bcm2711_rpivid_phase1_initialize(&phase1, NULL, &fake,
                                          HEVC_BASE) == -EINVAL);
  assert(bcm2711_rpivid_phase1_initialize(&phase1, &g_phase1_ops, &fake,
                                          0) == -EINVAL);
  assert(bcm2711_rpivid_phase1_initialize(&phase1, &g_phase1_ops, &fake,
                                          2) == -EINVAL);
  assert(phase1.identity == NULL);

  initialize_phase1(&phase1, &fake);
  assert(phase1.ready && !phase1.busy && !phase1.completed &&
         !phase1.fault && fake.writes == 0 && fake.reads == 0);
  assert(bcm2711_rpivid_phase1_initialize(&phase1, &g_phase1_ops, &fake,
                                          HEVC_BASE) == -EBUSY);
  assert(bcm2711_rpivid_phase1_close(&phase1) == 0);

  build_command(&command);
  default_scratch(&scratch);
  memset(&plan, 0xa5, sizeof(plan));
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, NULL) == -EINVAL);
  scratch.pic_height_in_ctbs_y = 0;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &plan) == -EINVAL);
  scratch.pic_height_in_ctbs_y = BCM2711_RPIVID_PHASE1_MAX_HEIGHT + 1;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &plan) == -EINVAL);
  default_scratch(&scratch);
  scratch.pu_address = 0;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &plan) == -EINVAL);
  default_scratch(&scratch);
  scratch.pu_address = PU_DEVICE + 1;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &plan) == -EINVAL);
  default_scratch(&scratch);
  scratch.pu_size = 255;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &plan) == -EINVAL);
  default_scratch(&scratch);
  scratch.pu_address = COMMAND_DEVICE;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &plan) == -EINVAL);
  default_scratch(&scratch);
  scratch.coeff_address = PU_DEVICE + 64;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &plan) == -EINVAL);
  default_scratch(&scratch);
  scratch.coeff_address = COMMAND_DEVICE;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &plan) == -EINVAL);
  default_scratch(&scratch);
  scratch.coeff_address = BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - 64;
  scratch.coeff_size = 128;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &plan) == -EINVAL);
  default_scratch(&scratch);
  command.padded_bytes++;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &plan) == -EUCLEAN);
  command.padded_bytes--;
  command.sealed = false;
  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &plan) == -EAGAIN);
  command.sealed = true;

  assert(bcm2711_rpivid_phase1_prepare(&command, &scratch, &plan) == 0);
  assert(plan.pu_base == (uint32_t)(PU_DEVICE >> 6) &&
         plan.pu_stride == 1 && plan.coeff_base == (uint32_t)(COEFF_DEVICE >> 6) &&
         plan.coeff_stride == 2 &&
         plan.cmd_base == (uint32_t)(COMMAND_DEVICE >> 6) &&
         plan.cmd_count == 2 && fake.writes == 0 && fake.reads == 0);

  initialize_phase1(&phase1, &fake);
  reset_irq(&irq);
  irq.active = false;
  assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq, &scratch) ==
         -EAGAIN && fake.writes == 0 && !phase1.fault);
  irq.active = true;
  g_interrupt_context = true;
  assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq, &scratch) ==
         -EPERM && fake.writes == 0);
  g_interrupt_context = false;
  assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq, &scratch) == 0);
  assert(fake.writes == 6 && phase1.busy && !phase1.fault &&
         phase1.irq == &irq && phase1.active1_base == 7 &&
         phase1.expected_count == 2);
  for (i = 0; i < 6; i++)
    {
      assert(fake.offsets[i] == expected_offsets[i]);
    }
  assert(fake.values[0] == plan.pu_base && fake.values[1] == plan.pu_stride &&
         fake.values[2] == plan.coeff_base &&
         fake.values[3] == plan.coeff_stride && fake.values[4] == 2 &&
         fake.values[5] == plan.cmd_base);
  assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq, &scratch) ==
         -EBUSY);
  assert(bcm2711_rpivid_phase1_finish(&phase1) == -EBUSY);
  assert(bcm2711_rpivid_phase1_poll(&phase1) == -EAGAIN && fake.reads == 0);
  g_interrupt_context = true;
  assert(bcm2711_rpivid_phase1_poll(&phase1) == -EPERM);
  g_interrupt_context = false;
  dispatch_active1(&irq);
  fake.cfstatus = 2;
  fake.cfnum = 2;
  fake.status = 0;
  assert(bcm2711_rpivid_phase1_poll(&phase1) == 1 &&
         !phase1.busy && phase1.completed && !phase1.fault &&
         fake.reads == 3 && phase1.final_cfstatus == 2 &&
         phase1.final_cfnum == 2 && phase1.final_status == 0);
  assert(bcm2711_rpivid_phase1_poll(&phase1) == 1);
  assert(bcm2711_rpivid_phase1_timeout(&phase1) == 1);
  assert(bcm2711_rpivid_phase1_close(&phase1) == -EBUSY);
  assert(bcm2711_rpivid_phase1_finish(&phase1) == 0 &&
         !phase1.completed && phase1.irq == NULL);
  assert(bcm2711_rpivid_phase1_close(&phase1) == 0);

  for (i = 0; i < 6; i++)
    {
      initialize_phase1(&phase1, &fake);
      reset_irq(&irq);
      fake.fail_write = (int)i;
      assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq,
                                         &scratch) == -EIO);
      assert(phase1.fault && phase1.last_error == -EIO);
      if (i < 5)
        {
          assert(!phase1.busy);
          assert(bcm2711_rpivid_phase1_recover_close(&phase1) == 0 &&
                 phase1.identity == NULL);
        }
      else
        {
          assert(phase1.busy);
          assert(bcm2711_rpivid_phase1_recover_close(&phase1) == -EBUSY &&
                 phase1.identity == &phase1);
        }
    }

  initialize_phase1(&phase1, &fake);
  reset_irq(&irq);
  assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq, &scratch) == 0);
  assert(bcm2711_rpivid_phase1_timeout(&phase1) == -ETIMEDOUT && phase1.fault &&
         phase1.busy &&
         bcm2711_rpivid_phase1_recover_close(&phase1) == -EBUSY);

  for (i = 0; i < 3; i++)
    {
      initialize_phase1(&phase1, &fake);
      reset_irq(&irq);
      assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq,
                                         &scratch) == 0);
      dispatch_active1(&irq);
      fake.cfstatus = 2;
      fake.cfnum = 2;
      fake.fail_read = (int)i;
      assert(bcm2711_rpivid_phase1_poll(&phase1) == -EIO && phase1.fault &&
             phase1.busy);
    }

  initialize_phase1(&phase1, &fake);
  reset_irq(&irq);
  assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq, &scratch) == 0);
  dispatch_active1(&irq);
  fake.cfstatus = 1;
  fake.cfnum = 2;
  fake.status = BCM2711_RPIVID_PHASE1_PU_EXHAUSTED;
  assert(bcm2711_rpivid_phase1_poll(&phase1) == -ENOSPC && phase1.fault &&
         phase1.busy);

  initialize_phase1(&phase1, &fake);
  reset_irq(&irq);
  assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq, &scratch) == 0);
  dispatch_active1(&irq);
  fake.cfstatus = 1;
  fake.cfnum = 2;
  fake.status = BCM2711_RPIVID_PHASE1_COEFF_EXHAUSTED;
  assert(bcm2711_rpivid_phase1_poll(&phase1) == -ENOSPC && phase1.fault);

  initialize_phase1(&phase1, &fake);
  reset_irq(&irq);
  assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq, &scratch) == 0);
  dispatch_active1(&irq);
  fake.cfstatus = 1;
  fake.cfnum = 3;
  assert(bcm2711_rpivid_phase1_poll(&phase1) == -EUCLEAN && phase1.fault);

  initialize_phase1(&phase1, &fake);
  reset_irq(&irq);
  assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq, &scratch) == 0);
  dispatch_active1(&irq);
  fake.cfstatus = 1;
  fake.cfnum = 2;
  fake.status = 0;
  assert(bcm2711_rpivid_phase1_poll(&phase1) == -EIO && phase1.fault);

  initialize_phase1(&phase1, &fake);
  reset_irq(&irq);
  assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq, &scratch) == 0);
  irq.fault = true;
  irq.last_error = -EIO;
  assert(bcm2711_rpivid_phase1_poll(&phase1) == -EIO && phase1.fault &&
         phase1.busy && fake.reads == 0);

  initialize_phase1(&phase1, &fake);
  reset_irq(&irq);
  assert(bcm2711_rpivid_phase1_start(&phase1, &command, &irq, &scratch) == 0);
  irq.active = false;
  assert(bcm2711_rpivid_phase1_poll(&phase1) == -EUCLEAN && phase1.fault);

  assert(bcm2711_rpivid_phase1_timeout(NULL) == -ENODEV);
  assert(bcm2711_rpivid_phase1_finish(NULL) == -ENODEV);
  assert(bcm2711_rpivid_phase1_close(NULL) == -ENODEV);
  assert(bcm2711_rpivid_phase1_recover_close(NULL) == -ENODEV);
  return 0;
}
