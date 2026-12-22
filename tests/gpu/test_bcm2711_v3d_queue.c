/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/gpu/bcm2711_v3d_queue.h"

#define HUB_BASE           ((uintptr_t)0x00100000u)
#define CORE_BASE          ((uintptr_t)0x00200000u)
#define TABLE_PHYS         UINT64_C(0x10000000)
#define SCRATCH_PHYS       UINT64_C(0x20000000)

#define V3D_MMUC_CONTROL   0x1000u
#define V3D_MMU_CTL        0x1200u
#define V3D_MMU_PT_PA_BASE 0x1204u
#define V3D_MMU_ILLEGAL    0x1230u
#define V3D_MMU_DEBUG_INFO 0x1238u
#define MMUC_FLUSHING      (1u << 2)
#define MMUC_FLUSH         (1u << 1)
#define MMU_CTL_CLEARING   (1u << 7)
#define MMU_CTL_CLEAR      (1u << 2)

#define V3D_INT_STS        0x50u
#define V3D_INT_SET        0x54u
#define V3D_INT_CLR        0x58u
#define V3D_INT_MSK_SET    0x60u
#define V3D_INT_MSK_CLR    0x64u

#define V3D_CLE_CT0QTS     0x15cu
#define V3D_CLE_CT0QBA     0x160u
#define V3D_CLE_CT1QBA     0x164u
#define V3D_CLE_CT0QEA     0x168u
#define V3D_CLE_CT1QEA     0x16cu
#define V3D_CLE_CT0QMA     0x170u
#define V3D_CLE_CT0QMS     0x174u
#define V3D_CLE_CT0QTS_ENABLE (1u << 1)

#define V3D_TFU_ICFG       0x408u
#define V3D_TFU_IIA        0x40cu
#define V3D_TFU_ICA        0x410u
#define V3D_TFU_IIS        0x414u
#define V3D_TFU_IUA        0x418u
#define V3D_TFU_IOA        0x41cu
#define V3D_TFU_IOS        0x420u
#define V3D_TFU_COEF0      0x424u
#define V3D_TFU_COEF1      0x428u
#define V3D_TFU_COEF2      0x42cu
#define V3D_TFU_COEF3      0x430u
#define V3D_CSD_CFG0       0x904u
#define V3D_CSD_CFG6       0x91cu

#define V3D_INT_FRDONE     (1u << 0)
#define V3D_INT_FLDONE     (1u << 1)
#define V3D_INT_OUTOMEM    (1u << 2)
#define V3D_INT_GMPV       (1u << 5)
#define V3D_INT_CSDDONE    (1u << 7)
#define V3D_HUB_INT_TFUC   (1u << 1)
#define V3D_HUB_INT_MMU_CAP (1u << 3)
#define V3D_HUB_INT_MMU_PTI (1u << 4)
#define V3D_HUB_INT_MMU_WRV (1u << 5)

#define MAX_WRITES         128u

struct fake_queue_s
{
  uint32_t ctl;
  uint32_t table;
  uint32_t illegal;
  uint32_t mmuc;
  uint32_t core_status;
  uint32_t hub_status;
  uint32_t core_mask;
  uint32_t hub_mask;
  xcpt_t handler;
  void *argument;
  unsigned int flush_delay;
  unsigned int tlb_delay;
  unsigned int flush_left;
  unsigned int tlb_left;
  unsigned int qwrite_calls;
  unsigned int delay_calls;
  unsigned int invalidate_calls;
  unsigned int clean_calls;
  uintptr_t qwrite_address[MAX_WRITES];
  uint32_t qwrite_value[MAX_WRITES];
  int fail_qwrite_index;
  int invalidate_error;
  int clean_error;
  bool attached;
  bool enabled;
  bool in_irq;
  struct bcm2711_v3d_irq_s irq;
  struct bcm2711_v3d_mmu_s mmu;
  struct bcm2711_v3d_queue_s queue;
};

static struct fake_queue_s *g_fake;
static uint32_t g_table[BCM2711_V3D_MMU_TABLE_ENTRIES];

bool up_interrupt_context(void)
{
  return g_fake != NULL && g_fake->in_irq;
}

static uint32_t mmu_read_ctl(struct fake_queue_s *fake)
{
  if ((fake->ctl & MMU_CTL_CLEARING) != 0)
    {
      if (fake->tlb_left == 0)
        {
          fake->ctl &= ~(MMU_CTL_CLEARING | MMU_CTL_CLEAR);
        }
      else
        {
          fake->tlb_left--;
        }
    }
  return fake->ctl;
}

static uint32_t mmu_read_mmuc(struct fake_queue_s *fake)
{
  if ((fake->mmuc & MMUC_FLUSHING) != 0)
    {
      if (fake->flush_left == 0)
        {
          fake->mmuc &= ~(MMUC_FLUSHING | MMUC_FLUSH);
        }
      else
        {
          fake->flush_left--;
        }
    }
  return fake->mmuc;
}

static int fake_mmu_read32(void *context, uintptr_t address, uint32_t *value)
{
  struct fake_queue_s *fake = context;
  uint32_t offset;

  assert(fake == g_fake && value != NULL && address >= HUB_BASE);
  offset = (uint32_t)(address - HUB_BASE);
  switch (offset)
    {
      case V3D_MMU_DEBUG_INFO: *value = 0x00000621u; return 0;
      case V3D_MMU_CTL: *value = mmu_read_ctl(fake); return 0;
      case V3D_MMU_PT_PA_BASE: *value = fake->table; return 0;
      case V3D_MMU_ILLEGAL: *value = fake->illegal; return 0;
      case V3D_MMUC_CONTROL: *value = mmu_read_mmuc(fake); return 0;
      default: return -EINVAL;
    }
}

static int fake_mmu_write32(void *context, uintptr_t address, uint32_t value)
{
  struct fake_queue_s *fake = context;
  uint32_t offset;

  assert(fake == g_fake && address >= HUB_BASE);
  offset = (uint32_t)(address - HUB_BASE);
  switch (offset)
    {
      case V3D_MMU_CTL:
        fake->ctl = value & ~MMU_CTL_CLEAR;
        if ((value & MMU_CTL_CLEAR) != 0 && fake->tlb_delay != 0)
          {
            fake->ctl |= MMU_CTL_CLEARING;
            fake->tlb_left = fake->tlb_delay;
          }
        return 0;
      case V3D_MMU_PT_PA_BASE: fake->table = value; return 0;
      case V3D_MMU_ILLEGAL: fake->illegal = value; return 0;
      case V3D_MMUC_CONTROL:
        fake->mmuc = value & ~MMUC_FLUSHING;
        if ((value & MMUC_FLUSH) != 0)
          {
            fake->mmuc |= MMUC_FLUSHING | MMUC_FLUSH;
            fake->flush_left = fake->flush_delay;
          }
        return 0;
      default: return -EINVAL;
    }
}

static int fake_table_read(void *context, uint32_t index, uint32_t *value)
{
  struct fake_queue_s *fake = context;

  assert(fake == g_fake && value != NULL &&
         index < BCM2711_V3D_MMU_TABLE_ENTRIES);
  *value = g_table[index];
  return 0;
}

static int fake_table_write(void *context, uint32_t index, uint32_t value)
{
  struct fake_queue_s *fake = context;

  assert(fake == g_fake && index < BCM2711_V3D_MMU_TABLE_ENTRIES);
  g_table[index] = value;
  return 0;
}

static int fake_table_sync(void *context)
{
  assert(context == g_fake);
  return 0;
}

static void fake_mmu_delay(void *context, unsigned int microseconds)
{
  struct fake_queue_s *fake = context;

  assert(fake == g_fake && microseconds > 0);
  fake->delay_calls++;
}

static const struct bcm2711_v3d_mmu_ops_s g_mmu_ops =
{
  .read32 = fake_mmu_read32,
  .write32 = fake_mmu_write32,
  .table_read = fake_table_read,
  .table_write = fake_table_write,
  .table_sync = fake_table_sync,
  .delay_us = fake_mmu_delay
};

static int fake_irq_read32(void *context, uintptr_t address, uint32_t *value)
{
  struct fake_queue_s *fake = context;

  assert(fake == g_fake && value != NULL);
  if (address == HUB_BASE + V3D_INT_STS)
    {
      *value = fake->hub_status;
    }
  else if (address == CORE_BASE + V3D_INT_STS)
    {
      *value = fake->core_status;
    }
  else
    {
      return -EINVAL;
    }
  return 0;
}

static int fake_irq_write32(void *context, uintptr_t address, uint32_t value)
{
  struct fake_queue_s *fake = context;

  assert(fake == g_fake);
  if (address == HUB_BASE + V3D_INT_SET)
    {
      fake->hub_status |= value;
    }
  else if (address == CORE_BASE + V3D_INT_SET)
    {
      fake->core_status |= value;
    }
  else if (address == HUB_BASE + V3D_INT_CLR)
    {
      fake->hub_status &= ~value;
    }
  else if (address == CORE_BASE + V3D_INT_CLR)
    {
      fake->core_status &= ~value;
    }
  else if (address == HUB_BASE + V3D_INT_MSK_SET)
    {
      fake->hub_mask |= value;
    }
  else if (address == CORE_BASE + V3D_INT_MSK_SET)
    {
      fake->core_mask |= value;
    }
  else if (address == HUB_BASE + V3D_INT_MSK_CLR)
    {
      fake->hub_mask &= ~value;
    }
  else if (address == CORE_BASE + V3D_INT_MSK_CLR)
    {
      fake->core_mask &= ~value;
    }
  else
    {
      return -EINVAL;
    }
  return 0;
}

static int fake_attach(void *context, unsigned int irq, xcpt_t handler,
                       void *argument)
{
  struct fake_queue_s *fake = context;

  assert(fake == g_fake && irq == BCM2711_V3D_IRQ_NUMBER &&
         handler != NULL && argument != NULL && !fake->attached);
  fake->attached = true;
  fake->handler = handler;
  fake->argument = argument;
  return 0;
}

static int fake_detach(void *context, unsigned int irq, xcpt_t handler,
                       void *argument)
{
  struct fake_queue_s *fake = context;

  assert(fake == g_fake && irq == BCM2711_V3D_IRQ_NUMBER &&
         fake->attached && !fake->enabled && fake->handler == handler &&
         fake->argument == argument);
  fake->attached = false;
  fake->handler = NULL;
  fake->argument = NULL;
  return 0;
}

static int fake_enable(void *context, unsigned int irq)
{
  struct fake_queue_s *fake = context;

  assert(fake == g_fake && irq == BCM2711_V3D_IRQ_NUMBER && fake->attached);
  fake->enabled = true;
  return 0;
}

static int fake_disable(void *context, unsigned int irq)
{
  struct fake_queue_s *fake = context;

  assert(fake == g_fake && irq == BCM2711_V3D_IRQ_NUMBER);
  fake->enabled = false;
  return 0;
}

static const struct bcm2711_v3d_irq_ops_s g_irq_ops =
{
  .read32 = fake_irq_read32,
  .write32 = fake_irq_write32,
  .attach = fake_attach,
  .detach = fake_detach,
  .enable = fake_enable,
  .disable = fake_disable
};

static int fake_queue_write32(void *context, uintptr_t address, uint32_t value)
{
  struct fake_queue_s *fake = context;
  unsigned int index = fake->qwrite_calls++;

  assert(fake == g_fake && address >= CORE_BASE);
  assert(index < MAX_WRITES);
  fake->qwrite_address[index] = address;
  fake->qwrite_value[index] = value;
  if ((int)index == fake->fail_qwrite_index)
    {
      return -EIO;
    }
  return 0;
}

static void fake_queue_delay(void *context, unsigned int microseconds)
{
  struct fake_queue_s *fake = context;

  assert(fake == g_fake && microseconds == 1u);
  fake->delay_calls++;
}

static int fake_queue_invalidate(void *context)
{
  struct fake_queue_s *fake = context;

  assert(fake == g_fake);
  fake->invalidate_calls++;
  return fake->invalidate_error;
}

static int fake_queue_clean(void *context)
{
  struct fake_queue_s *fake = context;

  assert(fake == g_fake);
  fake->clean_calls++;
  return fake->clean_error;
}

static const struct bcm2711_v3d_queue_ops_s g_queue_ops =
{
  .write32 = fake_queue_write32,
  .delay_us = fake_queue_delay,
  .invalidate_caches = fake_queue_invalidate,
  .clean_caches = fake_queue_clean
};

static int deliver_irq(struct fake_queue_s *fake, uint32_t core,
                       uint32_t hub)
{
  int ret;

  assert(fake->attached && fake->handler != NULL);
  fake->core_status |= core;
  fake->hub_status |= hub;
  fake->in_irq = true;
  ret = fake->handler(BCM2711_V3D_IRQ_NUMBER, NULL, fake->argument);
  fake->in_irq = false;
  return ret;
}

static void reset_healthy(struct fake_queue_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  memset(g_table, 0, sizeof(g_table));
  fake->fail_qwrite_index = -1;
  g_fake = fake;

  assert(bcm2711_v3d_irq_initialize(&fake->irq, &g_irq_ops, fake,
                                    HUB_BASE, CORE_BASE,
                                    BCM2711_V3D_IRQ_NUMBER) == 0);
  assert(bcm2711_v3d_irq_start(&fake->irq) == 0);
  assert(bcm2711_v3d_mmu_initialize(&fake->mmu, &g_mmu_ops, fake,
                                    HUB_BASE, TABLE_PHYS, SCRATCH_PHYS) == 0);
  assert(bcm2711_v3d_mmu_start(&fake->mmu) == 0);

  /* Page 1: normal control list and readahead boundary.
   * Pages 4-7: writable bin allocation.
   * Page 8: read-only control list.
   * Page 10: read-only allocation (write-denied).
   * Pages 12-15 and 16-17: writable tile-state regions. */
  assert(bcm2711_v3d_mmu_map(&fake->mmu, 1, UINT64_C(0x100000), 1,
                             true) == 0);
  assert(bcm2711_v3d_mmu_map(&fake->mmu, 4, UINT64_C(0x200000), 4,
                             true) == 0);
  assert(bcm2711_v3d_mmu_map(&fake->mmu, 8, UINT64_C(0x300000), 1,
                             false) == 0);
  assert(bcm2711_v3d_mmu_map(&fake->mmu, 10, UINT64_C(0x400000), 1,
                             false) == 0);
  assert(bcm2711_v3d_mmu_map(&fake->mmu, 12, UINT64_C(0x500000), 4,
                             true) == 0);
  assert(bcm2711_v3d_mmu_map(&fake->mmu, 16, UINT64_C(0x600000), 2,
                             true) == 0);

  assert(bcm2711_v3d_queue_initialize(&fake->queue, &g_queue_ops, fake,
                                      CORE_BASE, &fake->mmu,
                                      &fake->irq) == 0);
  fake->qwrite_calls = 0;
  fake->delay_calls = 0;
}

static struct bcm2711_v3d_queue_submit_s render_submit(void)
{
  struct bcm2711_v3d_queue_submit_s submit;

  memset(&submit, 0, sizeof(submit));
  submit.kind = BCM2711_V3D_QUEUE_RENDER;
  submit.start = 0x1000u;
  submit.end = 0x1040u;
  return submit;
}

static struct bcm2711_v3d_queue_submit_s bin_submit(void)
{
  struct bcm2711_v3d_queue_submit_s submit;

  memset(&submit, 0, sizeof(submit));
  submit.kind = BCM2711_V3D_QUEUE_BIN;
  submit.start = 0x1000u;
  submit.end = 0x1040u;
  submit.qma = 0x4000u;
  submit.qms = 0x2000u;
  submit.qts = 0xc000u;
  submit.qts_bytes = 0x400u;
  return submit;
}

static struct bcm2711_v3d_queue_submit_s tfu_submit(void)
{
  struct bcm2711_v3d_queue_submit_s submit;

  memset(&submit, 0, sizeof(submit));
  submit.kind = BCM2711_V3D_QUEUE_TFU;
  submit.args.tfu.icfg = 0;
  submit.args.tfu.iia = 0x1000u;
  submit.args.tfu.iia_bytes = 0x40u;
  submit.args.tfu.iis = 4u;
  submit.args.tfu.ioa = 0x4000u | (3u << 3);
  submit.args.tfu.ioa_bytes = 0x40u;
  submit.args.tfu.ios = (4u << 16) | 4u;
  return submit;
}

static struct bcm2711_v3d_queue_submit_s csd_submit(void)
{
  struct bcm2711_v3d_queue_submit_s submit;

  memset(&submit, 0, sizeof(submit));
  submit.kind = BCM2711_V3D_QUEUE_CSD;
  submit.args.csd.cfg[0] = 1u << 16;
  submit.args.csd.cfg[1] = 1u << 16;
  submit.args.csd.cfg[2] = 1u << 16;
  submit.args.csd.cfg[3] = (1u << 8) | 4u;
  submit.args.csd.cfg[4] = 0;
  submit.args.csd.cfg[5] = 0x20000000u | 0x8000u;
  submit.args.csd.cfg[6] = 0x1000u;
  submit.args.csd.shader_bytes = 8u;
  submit.args.csd.uniforms_bytes = 0x40u;
  return submit;
}

static void test_initialize_and_context(void)
{
  struct bcm2711_v3d_queue_ops_s ops;
  struct bcm2711_v3d_queue_s session;
  struct fake_queue_s fake;
  unsigned int index;

  memset(&fake, 0, sizeof(fake));
  memset(&session, 0, sizeof(session));
  g_fake = &fake;
  assert(bcm2711_v3d_queue_initialize(NULL, &g_queue_ops, &fake, CORE_BASE,
                                      &fake.mmu, &fake.irq) == -EINVAL);
  assert(bcm2711_v3d_queue_initialize(&session, NULL, &fake, CORE_BASE,
                                      &fake.mmu, &fake.irq) == -EINVAL);
  for (index = 0; index < 4; index++)
    {
      ops = g_queue_ops;
      if (index == 0)
        {
          ops.write32 = NULL;
        }
      else if (index == 1)
        {
          ops.delay_us = NULL;
        }
      else if (index == 2)
        {
          ops.invalidate_caches = NULL;
        }
      else
        {
          ops.clean_caches = NULL;
        }
      assert(bcm2711_v3d_queue_initialize(&session, &ops, &fake, CORE_BASE,
                                          &fake.mmu, &fake.irq) == -EINVAL);
    }
  assert(bcm2711_v3d_queue_initialize(&session, &g_queue_ops, &fake, 0,
                                      &fake.mmu, &fake.irq) == -EINVAL);
  assert(bcm2711_v3d_queue_initialize(&session, &g_queue_ops, &fake,
                                      CORE_BASE + 2, &fake.mmu,
                                      &fake.irq) == -EINVAL);
  assert(bcm2711_v3d_queue_initialize(&session, &g_queue_ops, &fake,
                                      UINTPTR_MAX - 1u, &fake.mmu,
                                      &fake.irq) == -EINVAL);
  assert(bcm2711_v3d_queue_initialize(&session, &g_queue_ops, &fake,
                                      CORE_BASE, NULL, &fake.irq) == -EINVAL);
  assert(bcm2711_v3d_queue_initialize(&session, &g_queue_ops, &fake,
                                      CORE_BASE, &fake.mmu, NULL) == -EINVAL);
  assert(fake.qwrite_calls == 0);

  reset_healthy(&fake);
  assert(bcm2711_v3d_queue_initialize(&fake.queue, &g_queue_ops, &fake,
                                      CORE_BASE, &fake.mmu,
                                      &fake.irq) == -EBUSY);
  fake.in_irq = true;
  assert(bcm2711_v3d_queue_submit(&fake.queue, NULL) == -EPERM);
  assert(bcm2711_v3d_queue_wait(&fake.queue, 2) == -EPERM);
  assert(bcm2711_v3d_queue_acknowledge_reset(&fake.queue) == -EPERM);
  assert(bcm2711_v3d_queue_close(&fake.queue) == -EPERM);
  assert(bcm2711_v3d_queue_recover_close(&fake.queue) == -EPERM);
  fake.in_irq = false;
  assert(bcm2711_v3d_queue_close(&fake.queue) == 0);
  assert(bcm2711_v3d_queue_submit(&fake.queue, NULL) == -ENODEV);
  assert(bcm2711_v3d_queue_wait(&fake.queue, 1) == -ENODEV);
  assert(bcm2711_v3d_queue_close(NULL) == -ENODEV);
}

static void expect_rejected(struct fake_queue_s *fake,
                            const struct bcm2711_v3d_queue_submit_s *submit,
                            int expected)
{
  unsigned int writes = fake->qwrite_calls;

  assert(bcm2711_v3d_queue_submit(&fake->queue, submit) == expected);
  assert(fake->qwrite_calls == writes && !fake->queue.fault &&
         !fake->queue.busy);
}

static void test_submit_validation(void)
{
  struct bcm2711_v3d_queue_submit_s submit;
  struct fake_queue_s fake;

  reset_healthy(&fake);
  expect_rejected(&fake, NULL, -EINVAL);
  submit = render_submit();
  submit.kind = (enum bcm2711_v3d_queue_kind_e)2;
  expect_rejected(&fake, &submit, -EINVAL);

  submit = render_submit();
  submit.start = 0;
  submit.end = 0x40u;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = render_submit();
  submit.end = submit.start;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = render_submit();
  submit.end = submit.start - 4u;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = render_submit();
  submit.start++;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = render_submit();
  submit.end++;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = render_submit();
  submit.end = submit.start + BCM2711_V3D_QUEUE_MAX_LIST_BYTES + 4u;
  expect_rejected(&fake, &submit, -ERANGE);

  submit = render_submit();
  fake.mmu.active = false;
  expect_rejected(&fake, &submit, -EINVAL);
  fake.mmu.active = true;
  fake.irq.active = false;
  expect_rejected(&fake, &submit, -EINVAL);
  fake.irq.active = true;
  fake.mmu.fault = true;
  expect_rejected(&fake, &submit, -EINVAL);
  fake.mmu.fault = false;
  fake.irq.fault = true;
  expect_rejected(&fake, &submit, -EINVAL);
  fake.irq.fault = false;

  submit = render_submit();
  submit.start = 0x2000u;
  submit.end = 0x2040u;
  expect_rejected(&fake, &submit, -EFAULT);
  submit = render_submit();
  submit.start = 0x1f00u;
  submit.end = 0x2000u;
  expect_rejected(&fake, &submit, -EFAULT);

  submit = bin_submit();
  submit.qma = 0;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = bin_submit();
  submit.qms = 0;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = bin_submit();
  submit.qma++;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = bin_submit();
  submit.qms++;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = bin_submit();
  submit.qma = UINT32_MAX - 3u;
  submit.qms = 8u;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = bin_submit();
  submit.qma = 0x20000u;
  submit.qms = 0x400u;
  expect_rejected(&fake, &submit, -EFAULT);
  submit = bin_submit();
  submit.qma = 0xa000u;
  submit.qms = 0x400u;
  expect_rejected(&fake, &submit, -EACCES);
  submit = bin_submit();
  submit.qts = 0;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = bin_submit();
  submit.qts = 0;
  submit.qts_bytes = 4;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = bin_submit();
  submit.qts_bytes = 0;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = bin_submit();
  submit.qts++;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = bin_submit();
  submit.qts_bytes = 6;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = bin_submit();
  submit.qts = 0x12000u;
  submit.qts_bytes = 0x100u;
  expect_rejected(&fake, &submit, -EFAULT);
  submit = bin_submit();
  submit.qts = 0xa000u;
  submit.qts_bytes = 0x100u;
  expect_rejected(&fake, &submit, -EACCES);
  submit = bin_submit();
  submit.qts = UINT32_MAX - 3u;
  submit.qts_bytes = 0x100u;
  expect_rejected(&fake, &submit, -ERANGE);

  submit = render_submit();
  submit.qma = 0x4000u;
  submit.qms = 0x2000u;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = render_submit();
  submit.qts = 0x8000u;
  submit.qts_bytes = 0x100u;
  expect_rejected(&fake, &submit, -EINVAL);
  assert(fake.queue.submitted == 0);

  /* The control list itself only needs read permission. */
  submit = render_submit();
  submit.start = 0x8000u;
  submit.end = 0x8040u;
  assert(bcm2711_v3d_queue_submit(&fake.queue, &submit) == 0);
  assert(deliver_irq(&fake, V3D_INT_FRDONE, 0) == 0);
  assert(bcm2711_v3d_queue_wait(&fake.queue, 4) == 0);
  assert(fake.queue.submitted == 1 && fake.queue.completed == 1 &&
         !fake.queue.busy && !fake.queue.fault);

  /* A write failure caused by an unconsumed interrupt is rejected before
   * any queue register is touched. */
  assert(deliver_irq(&fake, V3D_INT_FRDONE, 0) == 0);
  submit = render_submit();
  expect_rejected(&fake, &submit, -EBUSY);
  assert(fake.queue.submitted == 1);
}

static void test_register_sequences(void)
{
  struct bcm2711_v3d_queue_submit_s submit;
  struct fake_queue_s fake;

  reset_healthy(&fake);
  submit = bin_submit();
  assert(bcm2711_v3d_queue_submit(&fake.queue, &submit) == 0);
  assert(fake.queue.busy && fake.queue.submitted == 1 &&
         fake.queue.active_kind == BCM2711_V3D_QUEUE_BIN &&
         fake.queue.start == submit.start && fake.queue.end == submit.end &&
         fake.queue.completion_mask == V3D_INT_FLDONE);
  assert(fake.qwrite_calls == 5 &&
         fake.qwrite_address[0] == CORE_BASE + V3D_CLE_CT0QMA &&
         fake.qwrite_value[0] == submit.qma &&
         fake.qwrite_address[1] == CORE_BASE + V3D_CLE_CT0QMS &&
         fake.qwrite_value[1] == submit.qms &&
         fake.qwrite_address[2] == CORE_BASE + V3D_CLE_CT0QTS &&
         fake.qwrite_value[2] ==
           (submit.qts | V3D_CLE_CT0QTS_ENABLE) &&
         fake.qwrite_address[3] == CORE_BASE + V3D_CLE_CT0QBA &&
         fake.qwrite_value[3] == submit.start &&
         fake.qwrite_address[4] == CORE_BASE + V3D_CLE_CT0QEA &&
         fake.qwrite_value[4] == submit.end);
  assert(fake.invalidate_calls == 1);
  assert(bcm2711_v3d_queue_submit(&fake.queue, &submit) == -EBUSY);
  assert(deliver_irq(&fake, V3D_INT_FLDONE, 0) == 0);
  assert(bcm2711_v3d_queue_wait(&fake.queue, 4) == 0);
  assert(!fake.queue.busy && fake.queue.completed == 1 &&
         fake.queue.completion_mask == 0 &&
         fake.queue.completion_observed == V3D_INT_FLDONE &&
         fake.delay_calls == 0);

  fake.qwrite_calls = 0;
  submit = render_submit();
  assert(bcm2711_v3d_queue_submit(&fake.queue, &submit) == 0);
  assert(fake.qwrite_calls == 2 &&
         fake.qwrite_address[0] == CORE_BASE + V3D_CLE_CT1QBA &&
         fake.qwrite_value[0] == submit.start &&
         fake.qwrite_address[1] == CORE_BASE + V3D_CLE_CT1QEA &&
         fake.qwrite_value[1] == submit.end &&
         fake.queue.completion_mask == V3D_INT_FRDONE);
  assert(fake.invalidate_calls == 2);
  assert(deliver_irq(&fake, V3D_INT_FRDONE, 0) == 0);
  assert(bcm2711_v3d_queue_wait(&fake.queue, 4) == 0);

  fake.qwrite_calls = 0;
  submit = bin_submit();
  submit.qts = 0;
  submit.qts_bytes = 0;
  assert(bcm2711_v3d_queue_submit(&fake.queue, &submit) == 0);
  assert(fake.qwrite_calls == 4 &&
         fake.qwrite_address[0] == CORE_BASE + V3D_CLE_CT0QMA &&
         fake.qwrite_address[1] == CORE_BASE + V3D_CLE_CT0QMS &&
         fake.qwrite_address[2] == CORE_BASE + V3D_CLE_CT0QBA &&
         fake.qwrite_address[3] == CORE_BASE + V3D_CLE_CT0QEA);
  assert(fake.invalidate_calls == 3);
  assert(deliver_irq(&fake, V3D_INT_FLDONE, 0) == 0);
  assert(bcm2711_v3d_queue_wait(&fake.queue, 4) == 0);
  assert(fake.queue.submitted == 3 && fake.queue.completed == 3 &&
         !fake.queue.fault);
}

static void test_tfu_csd_validation(void)
{
  struct bcm2711_v3d_queue_submit_s submit;
  struct fake_queue_s fake;

  reset_healthy(&fake);
  submit = tfu_submit();
  submit.start = 0x1000u;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = tfu_submit();
  submit.args.tfu.iia = 0;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = tfu_submit();
  submit.args.tfu.iia_bytes = 0;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = tfu_submit();
  submit.args.tfu.iia++;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = tfu_submit();
  submit.args.tfu.ica = 0x8000u;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = tfu_submit();
  submit.args.tfu.ioa = 0x4000u;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = tfu_submit();
  submit.args.tfu.ios &= 0xffff0000u;
  expect_rejected(&fake, &submit, -ERANGE);
  submit = tfu_submit();
  submit.args.tfu.ios = ((BCM2711_V3D_TFU_MAX_DIM + 1u) << 16) | 4u;
  expect_rejected(&fake, &submit, -ERANGE);
  submit = tfu_submit();
  submit.args.tfu.icfg = 1u << 18;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = tfu_submit();
  submit.args.tfu.coef[1] = 1;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = tfu_submit();
  submit.args.tfu.ioa = 0xa000u | (3u << 3);
  expect_rejected(&fake, &submit, -EACCES);
  submit = tfu_submit();
  submit.args.tfu.ioa = 0x20000u | (3u << 3);
  expect_rejected(&fake, &submit, -EFAULT);
  submit = tfu_submit();
  submit.args.tfu.ica = 0x20000u;
  submit.args.tfu.ica_bytes = 0x40u;
  expect_rejected(&fake, &submit, -EFAULT);

  submit = csd_submit();
  submit.start = 4;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = csd_submit();
  submit.args.csd.cfg[0] &= 0xffffu;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = csd_submit();
  submit.args.csd.cfg[1] &= 0xffffu;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = csd_submit();
  submit.args.csd.cfg[2] &= 0xffffu;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = csd_submit();
  submit.args.csd.cfg[5] = 0x20000000u;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = csd_submit();
  submit.args.csd.cfg[5] = 0x20008004u;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = csd_submit();
  submit.args.csd.shader_bytes = 4;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = csd_submit();
  submit.args.csd.cfg[6] = 0;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = csd_submit();
  submit.args.csd.cfg[6] = 0x1001u;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = csd_submit();
  submit.args.csd.uniforms_bytes = 0;
  expect_rejected(&fake, &submit, -EINVAL);
  submit = csd_submit();
  submit.args.csd.cfg[5] = 0x20020000u;
  expect_rejected(&fake, &submit, -EFAULT);
  submit = csd_submit();
  submit.args.csd.cfg[6] = 0x20000u;
  expect_rejected(&fake, &submit, -EFAULT);
  assert(fake.qwrite_calls == 0 && fake.invalidate_calls == 0 &&
         fake.clean_calls == 0);
}

static void test_tfu_csd_submission(void)
{
  struct bcm2711_v3d_queue_submit_s submit;
  struct fake_queue_s fake;
  static const uintptr_t tfu_offsets[] =
  {
    V3D_TFU_IIA, V3D_TFU_IIS, V3D_TFU_ICA, V3D_TFU_IUA, V3D_TFU_IOA,
    V3D_TFU_IOS, V3D_TFU_COEF0, V3D_TFU_COEF1, V3D_TFU_COEF2,
    V3D_TFU_COEF3, V3D_TFU_ICFG
  };

  reset_healthy(&fake);
  submit = tfu_submit();
  submit.args.tfu.ica = 0x8000u;
  submit.args.tfu.ica_bytes = 0x40u;
  submit.args.tfu.iua = 0x8000u;
  submit.args.tfu.iua_bytes = 0x40u;
  submit.args.tfu.coef[0] = BCM2711_V3D_TFU_COEF0_USECOEF | 0x11u;
  submit.args.tfu.coef[1] = 0x22u;
  submit.args.tfu.coef[2] = 0x33u;
  submit.args.tfu.coef[3] = 0x44u;
  assert(bcm2711_v3d_queue_submit(&fake.queue, &submit) == 0);
  assert(fake.invalidate_calls == 1 && fake.clean_calls == 0 &&
         fake.queue.busy && fake.queue.active_kind == BCM2711_V3D_QUEUE_TFU &&
         fake.queue.start == 0 && fake.queue.end == 0 &&
         fake.queue.completion_mask == 0 &&
         fake.queue.completion_hub_mask == V3D_HUB_INT_TFUC &&
         fake.qwrite_calls == 11);
  for (unsigned int i = 0; i < 11; i++)
    {
      assert(fake.qwrite_address[i] == CORE_BASE + tfu_offsets[i]);
    }
  assert(fake.qwrite_value[0] == submit.args.tfu.iia &&
         fake.qwrite_value[1] == submit.args.tfu.iis &&
         fake.qwrite_value[2] == submit.args.tfu.ica &&
         fake.qwrite_value[3] == submit.args.tfu.iua &&
         fake.qwrite_value[4] == submit.args.tfu.ioa &&
         fake.qwrite_value[5] == submit.args.tfu.ios &&
         fake.qwrite_value[6] == submit.args.tfu.coef[0] &&
         fake.qwrite_value[7] == submit.args.tfu.coef[1] &&
         fake.qwrite_value[8] == submit.args.tfu.coef[2] &&
         fake.qwrite_value[9] == submit.args.tfu.coef[3] &&
         fake.qwrite_value[10] == (submit.args.tfu.icfg | 1u));
  assert(deliver_irq(&fake, 0, V3D_HUB_INT_TFUC) == 0);
  assert(bcm2711_v3d_queue_wait(&fake.queue, 4) == 0);
  assert(!fake.queue.busy && fake.queue.completed == 1 &&
         fake.queue.completion_hub_mask == 0 &&
         fake.queue.completion_hub_observed == V3D_HUB_INT_TFUC &&
         fake.clean_calls == 0);

  reset_healthy(&fake);
  submit = csd_submit();
  assert(bcm2711_v3d_queue_submit(&fake.queue, &submit) == 0);
  assert(fake.invalidate_calls == 1 && fake.queue.busy &&
         fake.queue.active_kind == BCM2711_V3D_QUEUE_CSD &&
         fake.queue.completion_mask == V3D_INT_CSDDONE &&
         fake.queue.completion_hub_mask == 0 && fake.qwrite_calls == 7);
  for (unsigned int i = 0; i < 6; i++)
    {
      assert(fake.qwrite_address[i] ==
               CORE_BASE + V3D_CSD_CFG0 + 4u * (i + 1u));
      assert(fake.qwrite_value[i] == submit.args.csd.cfg[i + 1u]);
    }
  assert(fake.qwrite_address[6] == CORE_BASE + V3D_CSD_CFG0 &&
         fake.qwrite_value[6] == submit.args.csd.cfg[0]);
  assert(deliver_irq(&fake, V3D_INT_CSDDONE, 0) == 0);
  assert(bcm2711_v3d_queue_wait(&fake.queue, 4) == 0);
  assert(!fake.queue.busy && fake.queue.completed == 1 &&
         fake.queue.completion_observed == V3D_INT_CSDDONE &&
         fake.clean_calls == 1);

  reset_healthy(&fake);
  submit = csd_submit();
  fake.clean_error = -EIO;
  assert(bcm2711_v3d_queue_submit(&fake.queue, &submit) == 0);
  assert(deliver_irq(&fake, V3D_INT_CSDDONE, 0) == 0);
  assert(bcm2711_v3d_queue_wait(&fake.queue, 4) == -EIO);
  assert(fake.queue.fault && fake.queue.busy && fake.clean_calls == 1 &&
         fake.queue.completed == 0);
  assert(bcm2711_v3d_queue_acknowledge_reset(&fake.queue) == 0);
  assert(bcm2711_v3d_queue_recover_close(&fake.queue) == 0);

  reset_healthy(&fake);
  submit = tfu_submit();
  assert(bcm2711_v3d_queue_submit(&fake.queue, &submit) == 0);
  assert(deliver_irq(&fake, 0, V3D_HUB_INT_MMU_CAP) == 0);
  assert(bcm2711_v3d_queue_wait(&fake.queue, 4) == -EIO);
  assert(fake.queue.fault && fake.queue.busy && fake.clean_calls == 0);
}

static void expect_wait_fault(struct fake_queue_s *fake,
                              const struct bcm2711_v3d_queue_submit_s *submit,
                              uint32_t core, uint32_t hub, int expected)
{
  reset_healthy(fake);
  assert(bcm2711_v3d_queue_submit(&fake->queue, submit) == 0);
  if ((core | hub) != 0)
    {
      assert(deliver_irq(fake, core, hub) == 0);
    }
  assert(bcm2711_v3d_queue_wait(&fake->queue, 4) == expected);
  assert(fake->queue.fault && fake->queue.busy &&
         fake->queue.last_error == expected &&
         fake->queue.completion_mask != 0 &&
         fake->queue.submitted == 1 && fake->queue.completed == 0);
  assert(bcm2711_v3d_queue_wait(&fake->queue, 4) == -EUCLEAN);
  assert(bcm2711_v3d_queue_recover_close(&fake->queue) == -EBUSY);
  assert(bcm2711_v3d_queue_close(&fake->queue) == -EUCLEAN);
}

static void test_wait_errors(void)
{
  struct bcm2711_v3d_queue_submit_s render = render_submit();
  struct bcm2711_v3d_queue_submit_s bin = bin_submit();
  struct fake_queue_s fake;

  expect_wait_fault(&fake, &render, V3D_INT_GMPV, 0, -EIO);
  expect_wait_fault(&fake, &render, V3D_INT_OUTOMEM, 0, -ENOSPC);
  expect_wait_fault(&fake, &render, V3D_INT_GMPV | V3D_INT_FRDONE,
                    0, -EIO);
  expect_wait_fault(&fake, &render, V3D_INT_FLDONE, 0, -EIO);
  expect_wait_fault(&fake, &bin, V3D_INT_FRDONE, 0, -EIO);
  expect_wait_fault(&fake, &render, 0, V3D_HUB_INT_MMU_CAP, -EIO);
  expect_wait_fault(&fake, &render, 0, V3D_HUB_INT_MMU_PTI, -EIO);
  expect_wait_fault(&fake, &render, 0, V3D_HUB_INT_MMU_WRV, -EIO);
  expect_wait_fault(&fake, &render, 0, 1u << 1, -EIO);

  reset_healthy(&fake);
  assert(bcm2711_v3d_queue_submit(&fake.queue, &render) == 0);
  fake.irq.fault = true;
  fake.irq.last_error = 0;
  assert(bcm2711_v3d_queue_wait(&fake.queue, 2) == -EIO);
  assert(fake.queue.fault && fake.queue.busy &&
         fake.queue.last_error == -EIO);

  reset_healthy(&fake);
  assert(bcm2711_v3d_queue_submit(&fake.queue, &render) == 0);
  fake.irq.active = false;
  assert(bcm2711_v3d_queue_wait(&fake.queue, 2) == -EUCLEAN);
  assert(fake.queue.fault && fake.queue.busy &&
         fake.queue.last_error == -EUCLEAN);

  reset_healthy(&fake);
  assert(bcm2711_v3d_queue_submit(&fake.queue, &render) == 0);
  assert(deliver_irq(&fake, 0x08u, 0x01u) == -ENOENT);
  assert(fake.irq.fault);
  assert(bcm2711_v3d_queue_wait(&fake.queue, 2) == -ENOENT);
  assert(fake.queue.fault && fake.queue.busy &&
         fake.queue.last_error == -ENOENT);
}

static void test_timeout_reset_and_close(void)
{
  struct bcm2711_v3d_queue_submit_s submit = render_submit();
  struct fake_queue_s fake;

  reset_healthy(&fake);
  assert(bcm2711_v3d_queue_submit(&fake.queue, &submit) == 0);
  fake.delay_calls = 0;
  assert(bcm2711_v3d_queue_wait(&fake.queue, 0) == -EINVAL);
  assert(!fake.queue.fault && fake.queue.busy && fake.delay_calls == 0);
  assert(bcm2711_v3d_queue_close(&fake.queue) == -EBUSY);
  assert(bcm2711_v3d_queue_recover_close(&fake.queue) == -EBUSY);
  assert(bcm2711_v3d_queue_wait(&fake.queue, 3) == -ETIMEDOUT);
  assert(fake.queue.fault && fake.queue.busy &&
         fake.queue.last_error == -ETIMEDOUT &&
         fake.queue.timeouts == 1 && fake.queue.completed == 0 &&
         fake.delay_calls == 2);
  assert(bcm2711_v3d_queue_submit(&fake.queue, &submit) == -EUCLEAN);
  assert(bcm2711_v3d_queue_acknowledge_reset(&fake.queue) == 0);
  assert(!fake.queue.fault && !fake.queue.busy &&
         fake.queue.completion_mask == 0 && fake.queue.last_error == 0 &&
         fake.queue.completion_observed == 0 &&
         fake.queue.submitted == 1 && fake.queue.timeouts == 1);
  assert(bcm2711_v3d_queue_close(&fake.queue) == 0 &&
         fake.queue.identity == NULL);

  reset_healthy(&fake);
  fake.queue.fault = true;
  fake.queue.last_error = -EIO;
  assert(bcm2711_v3d_queue_recover_close(&fake.queue) == 0 &&
         fake.queue.identity == NULL);

  reset_healthy(&fake);
  assert(bcm2711_v3d_queue_close(&fake.queue) == 0 &&
         fake.queue.identity == NULL);
}

static void expect_write_failure(const struct bcm2711_v3d_queue_submit_s *base,
                                 unsigned int writes)
{
  struct fake_queue_s fake;
  unsigned int index;

  for (index = 0; index < writes; index++)
    {
      reset_healthy(&fake);
      fake.fail_qwrite_index = (int)index;
      assert(bcm2711_v3d_queue_submit(&fake.queue, base) == -EIO);
      assert(fake.queue.fault && fake.queue.busy &&
             fake.queue.last_error == -EIO &&
             fake.queue.active_kind == base->kind &&
             fake.queue.start == base->start &&
             fake.queue.end == base->end &&
             fake.queue.submitted == 0 &&
             fake.qwrite_calls == index + 1u);
      assert(bcm2711_v3d_queue_recover_close(&fake.queue) == -EBUSY);
      fake.fail_qwrite_index = -1;
      assert(bcm2711_v3d_queue_acknowledge_reset(&fake.queue) == 0);
      assert(bcm2711_v3d_queue_recover_close(&fake.queue) == 0 &&
             fake.queue.identity == NULL);
    }
}

static void test_register_write_failures(void)
{
  struct bcm2711_v3d_queue_submit_s submit = render_submit();
  struct bcm2711_v3d_queue_submit_s bin = bin_submit();

  expect_write_failure(&submit, 2);
  expect_write_failure(&bin, 5);
  bin.qts = 0;
  bin.qts_bytes = 0;
  expect_write_failure(&bin, 4);
}

static void test_cache_invalidation_failure(void)
{
  struct bcm2711_v3d_queue_submit_s submit = render_submit();
  struct fake_queue_s fake;

  reset_healthy(&fake);
  fake.invalidate_error = -EIO;
  assert(bcm2711_v3d_queue_submit(&fake.queue, &submit) == -EIO);
  assert(fake.queue.fault && !fake.queue.busy &&
         fake.queue.last_error == -EIO && fake.invalidate_calls == 1 &&
         fake.qwrite_calls == 0 && fake.queue.submitted == 0);
  assert(bcm2711_v3d_queue_close(&fake.queue) == -EUCLEAN);
  assert(bcm2711_v3d_queue_recover_close(&fake.queue) == 0);
}

int main(void)
{
  test_initialize_and_context();
  test_submit_validation();
  test_register_sequences();
  test_tfu_csd_validation();
  test_tfu_csd_submission();
  test_wait_errors();
  test_timeout_reset_and_close();
  test_register_write_failures();
  test_cache_invalidation_failure();
  return 0;
}
