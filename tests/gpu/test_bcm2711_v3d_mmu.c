/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/gpu/bcm2711_v3d_mmu.h"

#define HUB_BASE        ((uintptr_t)0x00100000u)
#define TABLE_PHYS      UINT64_C(0x10000000)
#define SCRATCH_PHYS    UINT64_C(0x20000000)
#define V3D_MMUC_CONTROL  0x1000u
#define V3D_MMU_CTL       0x1200u
#define V3D_MMU_PT_PA_BASE 0x1204u
#define V3D_MMU_ILLEGAL_ADDR 0x1230u
#define V3D_MMU_DEBUG_INFO 0x1238u
#define CONTROL_FLUSHING (1u << 2)
#define CONTROL_FLUSH    (1u << 1)
#define CONTROL_ENABLE   (1u << 0)
#define CTL_CLEARING     (1u << 7)
#define CTL_CLEAR        (1u << 2)
#define PTE_WRITEABLE    (1u << 29)
#define PTE_VALID        (1u << 28)
#define MAX_WRITES       128u

struct fake_mmu_s
{
  uint32_t debug;
  uint32_t ctl;
  uint32_t table;
  uint32_t illegal;
  uint32_t mmuc;
  unsigned int flush_delay;
  unsigned int tlb_delay;
  unsigned int flush_left;
  unsigned int tlb_left;
  bool in_irq;
  int fail_read_index;
  int fail_write_index;
  int silent_write_index;
  int fail_table_read_index;
  int fail_table_write_index;
  int silent_table_write_index;
  int sync_error;
  unsigned int read_calls;
  unsigned int write_calls;
  unsigned int table_read_calls;
  unsigned int table_write_calls;
  unsigned int sync_calls;
  unsigned int delay_calls;
  unsigned int tlb_clear_calls;
  uint32_t write_tags[MAX_WRITES];
};

static struct fake_mmu_s *g_fake;
static uint32_t g_table[BCM2711_V3D_MMU_TABLE_ENTRIES];

bool up_interrupt_context(void)
{
  return g_fake != NULL && g_fake->in_irq;
}

static uint32_t read_ctl(struct fake_mmu_s *fake)
{
  if ((fake->ctl & CTL_CLEARING) != 0)
    {
      if (fake->tlb_left == 0)
        {
          fake->ctl &= ~(CTL_CLEARING | CTL_CLEAR);
        }
      else
        {
          fake->tlb_left--;
        }
    }
  return fake->ctl;
}

static uint32_t read_mmuc(struct fake_mmu_s *fake)
{
  if ((fake->mmuc & CONTROL_FLUSHING) != 0)
    {
      if (fake->flush_left == 0)
        {
          fake->mmuc &= ~(CONTROL_FLUSHING | CONTROL_FLUSH);
        }
      else
        {
          fake->flush_left--;
        }
    }
  return fake->mmuc;
}

static int fake_read32(void *context, uintptr_t address, uint32_t *value)
{
  struct fake_mmu_s *fake = context;
  uint32_t offset;
  unsigned int index = fake->read_calls++;

  assert(fake == g_fake && value != NULL && address >= HUB_BASE);
  if ((int)index == fake->fail_read_index)
    {
      return -EIO;
    }
  offset = (uint32_t)(address - HUB_BASE);
  switch (offset)
    {
      case V3D_MMU_DEBUG_INFO: *value = fake->debug; return 0;
      case V3D_MMU_CTL: *value = read_ctl(fake); return 0;
      case V3D_MMU_PT_PA_BASE: *value = fake->table; return 0;
      case V3D_MMU_ILLEGAL_ADDR: *value = fake->illegal; return 0;
      case V3D_MMUC_CONTROL: *value = read_mmuc(fake); return 0;
      default: return -EINVAL;
    }
}

static int fake_write32(void *context, uintptr_t address, uint32_t value)
{
  struct fake_mmu_s *fake = context;
  uint32_t offset;
  unsigned int index = fake->write_calls++;

  assert(fake == g_fake && address >= HUB_BASE);
  offset = (uint32_t)(address - HUB_BASE);
  if (index < MAX_WRITES)
    {
      fake->write_tags[index] = offset;
    }
  if ((int)index == fake->fail_write_index)
    {
      return -EIO;
    }
  if ((int)index == fake->silent_write_index)
    {
      return 0;
    }
  switch (offset)
    {
      case V3D_MMU_CTL:
        if ((value & CTL_CLEAR) != 0)
          {
            fake->tlb_clear_calls++;
            fake->ctl = value & ~CTL_CLEAR;
            if (fake->tlb_delay != 0)
              {
                fake->ctl |= CTL_CLEARING;
                fake->tlb_left = fake->tlb_delay;
              }
          }
        else
          {
            fake->ctl = value;
          }
        return 0;

      case V3D_MMU_PT_PA_BASE: fake->table = value; return 0;
      case V3D_MMU_ILLEGAL_ADDR: fake->illegal = value; return 0;
      case V3D_MMUC_CONTROL:
        fake->mmuc = value & ~CONTROL_FLUSHING;
        if ((value & CONTROL_FLUSH) != 0)
          {
            fake->mmuc |= CONTROL_FLUSHING | CONTROL_FLUSH;
            fake->flush_left = fake->flush_delay;
          }
        return 0;

      default:
        return -EINVAL;
    }
}

static int fake_table_read(void *context, uint32_t index, uint32_t *value)
{
  struct fake_mmu_s *fake = context;
  unsigned int call = fake->table_read_calls++;

  assert(fake == g_fake && index < BCM2711_V3D_MMU_TABLE_ENTRIES &&
         value != NULL);
  if ((int)call == fake->fail_table_read_index)
    {
      return -EIO;
    }
  *value = g_table[index];
  return 0;
}

static int fake_table_write(void *context, uint32_t index, uint32_t value)
{
  struct fake_mmu_s *fake = context;
  unsigned int call = fake->table_write_calls++;

  assert(fake == g_fake && index < BCM2711_V3D_MMU_TABLE_ENTRIES);
  if ((int)call == fake->fail_table_write_index)
    {
      return -EIO;
    }
  if ((int)call != fake->silent_table_write_index)
    {
      g_table[index] = value;
    }
  return 0;
}

static int fake_table_sync(void *context)
{
  struct fake_mmu_s *fake = context;

  assert(fake == g_fake);
  fake->sync_calls++;
  return fake->sync_error;
}

static void fake_delay_us(void *context, unsigned int microseconds)
{
  struct fake_mmu_s *fake = context;

  assert(fake == g_fake && microseconds == 1u);
  fake->delay_calls++;
}

static const struct bcm2711_v3d_mmu_ops_s g_ops =
{
  .read32 = fake_read32,
  .write32 = fake_write32,
  .table_read = fake_table_read,
  .table_write = fake_table_write,
  .table_sync = fake_table_sync,
  .delay_us = fake_delay_us
};

static void reset_fake(struct fake_mmu_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  memset(g_table, 0, sizeof(g_table));
  fake->debug = 0x00000621u;
  fake->flush_delay = 2u;
  fake->tlb_delay = 2u;
  fake->fail_read_index = -1;
  fake->fail_write_index = -1;
  fake->silent_write_index = -1;
  fake->fail_table_read_index = -1;
  fake->fail_table_write_index = -1;
  fake->silent_table_write_index = -1;
  g_fake = fake;
}

static int init_mmu(struct bcm2711_v3d_mmu_s *session,
                    struct fake_mmu_s *fake)
{
  reset_fake(fake);
  memset(session, 0, sizeof(*session));
  return bcm2711_v3d_mmu_initialize(session, &g_ops, fake, HUB_BASE,
                                    TABLE_PHYS, SCRATCH_PHYS);
}

static void test_initialize(void)
{
  struct bcm2711_v3d_mmu_s session;
  struct fake_mmu_s fake;

  reset_fake(&fake);
  memset(&session, 0, sizeof(session));
  assert(bcm2711_v3d_mmu_initialize(NULL, &g_ops, &fake, HUB_BASE,
                                    TABLE_PHYS, SCRATCH_PHYS) == -EINVAL);
  assert(bcm2711_v3d_mmu_initialize(&session, NULL, &fake, HUB_BASE,
                                    TABLE_PHYS, SCRATCH_PHYS) == -EINVAL);
  assert(bcm2711_v3d_mmu_initialize(&session, &g_ops, &fake, HUB_BASE + 2,
                                    TABLE_PHYS, SCRATCH_PHYS) == -EINVAL);
  assert(bcm2711_v3d_mmu_initialize(&session, &g_ops, &fake, HUB_BASE,
                                    TABLE_PHYS + 4, SCRATCH_PHYS) == -EINVAL);
  assert(bcm2711_v3d_mmu_initialize(&session, &g_ops, &fake, HUB_BASE,
                                    TABLE_PHYS, SCRATCH_PHYS + 4) == -EINVAL);
  assert(bcm2711_v3d_mmu_initialize(&session, &g_ops, &fake, HUB_BASE,
                                    0, SCRATCH_PHYS) == -EINVAL);
  assert(g_fake->read_calls == 0 && g_fake->write_calls == 0);

  for (unsigned int index = 0; index < 5; index++)
    {
      reset_fake(&fake);
      fake.fail_read_index = (int)index;
      memset(&session, 0, sizeof(session));
      assert(bcm2711_v3d_mmu_initialize(&session, &g_ops, &fake, HUB_BASE,
                                        TABLE_PHYS, SCRATCH_PHYS) == -EIO);
      assert(session.identity == NULL);
    }

  reset_fake(&fake);
  fake.debug = 0x00000631u;
  memset(&session, 0, sizeof(session));
  assert(bcm2711_v3d_mmu_initialize(&session, &g_ops, &fake, HUB_BASE,
                                    TABLE_PHYS, SCRATCH_PHYS) == -ENOTSUP);
  reset_fake(&fake);
  fake.debug = 0x00000721u;
  assert(bcm2711_v3d_mmu_initialize(&session, &g_ops, &fake, HUB_BASE,
                                    TABLE_PHYS, SCRATCH_PHYS) == -ENOTSUP);
  reset_fake(&fake);
  fake.debug = 0x00000021u;
  assert(bcm2711_v3d_mmu_initialize(&session, &g_ops, &fake, HUB_BASE,
                                    UINT64_C(0x40000000),
                                    UINT64_C(0x50000000)) == -ERANGE);

  reset_fake(&fake);
  fake.ctl = 0x01000000u;
  fake.table = 0x12345u;
  fake.illegal = 0x23456u;
  fake.mmuc = 0x1u;
  memset(&session, 0, sizeof(session));
  assert(bcm2711_v3d_mmu_initialize(&session, &g_ops, &fake, HUB_BASE,
                                    TABLE_PHYS, SCRATCH_PHYS) == 0);
  assert(session.ready && !session.active && !session.fault &&
         session.version == 1u && session.va_width == 32u &&
         session.pa_width == 36u && session.original_ctl == fake.ctl &&
         session.original_table == fake.table &&
         session.original_illegal == fake.illegal &&
         session.original_mmuc == fake.mmuc &&
         fake.write_calls == 0 && fake.table_write_calls == 0 &&
         fake.sync_calls == 0);
  assert(bcm2711_v3d_mmu_initialize(&session, &g_ops, &fake, HUB_BASE,
                                    TABLE_PHYS, SCRATCH_PHYS) == -EBUSY);
}

static void test_inactive_mapping(void)
{
  struct bcm2711_v3d_mmu_s session;
  struct fake_mmu_s fake;

  assert(init_mmu(&session, &fake) == 0);
  assert(bcm2711_v3d_mmu_map(&session, 1, UINT64_C(0x300000), 3, true) == 0);
  assert(g_table[1] == (PTE_VALID | PTE_WRITEABLE | 0x300u) &&
         g_table[2] == (PTE_VALID | PTE_WRITEABLE | 0x301u) &&
         g_table[3] == (PTE_VALID | PTE_WRITEABLE | 0x302u) &&
         g_table[4] == 0 && fake.sync_calls == 1 &&
         fake.write_calls == 0);

  assert(bcm2711_v3d_mmu_map(&session, 2, UINT64_C(0x500000), 1, true) ==
         -EBUSY && !session.fault && fake.sync_calls == 1);
  assert(bcm2711_v3d_mmu_map(&session, 10, UINT64_C(0x400000), 2, false) == 0);
  assert(g_table[10] == (PTE_VALID | 0x400u) &&
         g_table[11] == (PTE_VALID | 0x401u) && fake.sync_calls == 2 &&
         session.fault == false);
  assert(bcm2711_v3d_mmu_lookup(&session, 1u << 12, 3u << 12, true) == 0);
  assert(bcm2711_v3d_mmu_lookup(&session, 10u << 12, 2u << 12, false) == 0);
  assert(bcm2711_v3d_mmu_lookup(&session, 10u << 12, 2u << 12, true) ==
         -EACCES);
  assert(bcm2711_v3d_mmu_lookup(&session, 20u << 12, 1u << 12, false) ==
         -EFAULT);
  assert(bcm2711_v3d_mmu_lookup(&session, UINT32_MAX - 3u, 8u, false) ==
         -ERANGE);
  g_table[11] |= 1u << 31;
  assert(bcm2711_v3d_mmu_lookup(&session, 10u << 12, 2u << 12, false) ==
         -ENOTSUP);
  g_table[11] &= ~(1u << 31);

  assert(bcm2711_v3d_mmu_unmap(&session, 1, 3) == 0);
  assert(g_table[1] == 0 && g_table[2] == 0 && g_table[3] == 0 &&
         g_table[10] != 0 && fake.sync_calls == 3);
  assert(bcm2711_v3d_mmu_unmap(&session, 1, 1) == -ENOENT &&
         !session.fault && fake.sync_calls == 3);

  assert(bcm2711_v3d_mmu_map(&session, 0, UINT64_C(0x100000), 1, true) ==
         -ERANGE);
  assert(bcm2711_v3d_mmu_map(&session, 20, UINT64_C(0x100001), 1, true) ==
         -EINVAL);
  assert(bcm2711_v3d_mmu_map(&session, 20, UINT64_C(1) << 36, 1, true) ==
         -ERANGE);
  assert(bcm2711_v3d_mmu_map(&session, 20, UINT64_C(0x100000), 0, true) ==
         -ERANGE);
  assert(bcm2711_v3d_mmu_map(&session, BCM2711_V3D_MMU_TABLE_ENTRIES - 1u,
                             UINT64_C(0x100000), 2, true) == -ERANGE);
  assert(!session.fault && fake.sync_calls == 3);
}

static void test_table_failures(void)
{
  struct bcm2711_v3d_mmu_s session;
  struct fake_mmu_s fake;

  assert(init_mmu(&session, &fake) == 0);
  fake.fail_table_read_index = 0;
  assert(bcm2711_v3d_mmu_map(&session, 1, UINT64_C(0x100000), 1, true) ==
         -EIO && session.fault);
  assert(bcm2711_v3d_mmu_recover_close(&session) == 0);

  assert(init_mmu(&session, &fake) == 0);
  fake.fail_table_write_index = 1;
  assert(bcm2711_v3d_mmu_map(&session, 1, UINT64_C(0x100000), 2, true) ==
         -EIO && session.fault);
  assert(g_table[1] == 0 && g_table[2] == 0);
  assert(bcm2711_v3d_mmu_recover_close(&session) == 0);

  assert(init_mmu(&session, &fake) == 0);
  fake.silent_table_write_index = 1;
  assert(bcm2711_v3d_mmu_map(&session, 1, UINT64_C(0x100000), 2, true) ==
         -EUCLEAN && session.fault);
  assert(g_table[1] == 0 && g_table[2] == 0);
  assert(bcm2711_v3d_mmu_recover_close(&session) == 0);

  assert(init_mmu(&session, &fake) == 0);
  fake.sync_error = -EIO;
  assert(bcm2711_v3d_mmu_map(&session, 1, UINT64_C(0x100000), 2, true) ==
         -EIO && session.fault);
  assert(g_table[1] == 0 && g_table[2] == 0);
  fake.sync_error = 0;
  assert(bcm2711_v3d_mmu_recover_close(&session) == 0);
}

static void test_start_flush_restore(void)
{
  struct bcm2711_v3d_mmu_s session;
  struct fake_mmu_s fake;
  uint32_t writes_before;
  uint32_t tlb_before;

  assert(init_mmu(&session, &fake) == 0);
  fake.ctl = 0x01000000u;
  fake.table = 0x12345u;
  fake.illegal = 0x23456u;
  fake.mmuc = 0x1u;
  memset(&session, 0, sizeof(session));
  assert(bcm2711_v3d_mmu_initialize(&session, &g_ops, &fake, HUB_BASE,
                                    TABLE_PHYS, SCRATCH_PHYS) == 0);
  assert(bcm2711_v3d_mmu_start(&session) == 0 && session.active);
  assert(fake.write_calls >= 6 &&
         fake.write_tags[0] == V3D_MMU_PT_PA_BASE &&
         fake.write_tags[1] == V3D_MMU_CTL &&
         fake.write_tags[2] == V3D_MMU_ILLEGAL_ADDR &&
         fake.write_tags[3] == V3D_MMUC_CONTROL &&
         fake.write_tags[4] == V3D_MMUC_CONTROL &&
         fake.write_tags[5] == V3D_MMU_CTL);
  assert(fake.table == (uint32_t)(TABLE_PHYS >> 12) &&
         fake.illegal == ((uint32_t)(SCRATCH_PHYS >> 12) | (1u << 31)) &&
         (fake.ctl & 1u) != 0 && (fake.ctl & CTL_CLEARING) == 0 &&
         (fake.mmuc & 1u) != 0 && (fake.mmuc & CONTROL_FLUSHING) == 0 &&
         fake.tlb_clear_calls == 1 && fake.delay_calls > 0);
  assert(bcm2711_v3d_mmu_start(&session) == -EBUSY);

  /* Active mapping synchronizes the table and flushes again. */
  tlb_before = fake.tlb_clear_calls;
  assert(bcm2711_v3d_mmu_map(&session, 5, UINT64_C(0x500000), 1, true) == 0 &&
         fake.sync_calls == 1 && fake.tlb_clear_calls > tlb_before);
  tlb_before = fake.tlb_clear_calls;
  assert(bcm2711_v3d_mmu_unmap(&session, 5, 1) == 0 &&
         fake.sync_calls == 2 && fake.tlb_clear_calls > tlb_before);
  assert(bcm2711_v3d_mmu_flush(&session) == 0 && fake.sync_calls == 3);

  assert(bcm2711_v3d_mmu_restore(&session) == 0 && !session.active &&
         session.ready && fake.ctl == 0x01000000u &&
         fake.table == 0x12345u && fake.illegal == 0x23456u &&
         fake.mmuc == 0x1u);
  assert(bcm2711_v3d_mmu_start(&session) == 0);
  assert(bcm2711_v3d_mmu_close(&session) == 0 &&
         session.identity == NULL && fake.ctl == 0x01000000u &&
         fake.table == 0x12345u);

  /* External register drift rejects healthy restore, then recovery overrides. */
  assert(init_mmu(&session, &fake) == 0);
  assert(bcm2711_v3d_mmu_start(&session) == 0);
  fake.table ^= 0x1000u;
  writes_before = fake.write_calls;
  assert(bcm2711_v3d_mmu_restore(&session) == -EUCLEAN && session.fault);
  assert(fake.write_calls == writes_before);
  assert(bcm2711_v3d_mmu_recover_close(&session) == 0 &&
         fake.ctl == 0 && fake.table == 0 && fake.illegal == 0 &&
         fake.mmuc == 0);

  /* Restore write failure retains ownership and is retryable. */
  assert(init_mmu(&session, &fake) == 0);
  assert(bcm2711_v3d_mmu_start(&session) == 0);
  fake.fail_write_index = (int)fake.write_calls;
  assert(bcm2711_v3d_mmu_close(&session) == -EIO && session.fault &&
         session.identity == &session);
  fake.fail_write_index = -1;
  assert(bcm2711_v3d_mmu_recover_close(&session) == 0);

  /* Start write and poll failures latch FAULT and recover original registers. */
  for (unsigned int index = 0; index < 6; index++)
    {
      assert(init_mmu(&session, &fake) == 0);
      fake.fail_write_index = (int)index;
      assert(bcm2711_v3d_mmu_start(&session) == -EIO && session.fault);
      fake.fail_write_index = -1;
      assert(bcm2711_v3d_mmu_recover_close(&session) == 0);
    }

  assert(init_mmu(&session, &fake) == 0);
  fake.silent_write_index = 0;
  assert(bcm2711_v3d_mmu_start(&session) == -EUCLEAN && session.fault);
  fake.silent_write_index = -1;
  assert(bcm2711_v3d_mmu_recover_close(&session) == 0);

  assert(init_mmu(&session, &fake) == 0);
  fake.flush_delay = 2000u;
  assert(bcm2711_v3d_mmu_start(&session) == -ETIMEDOUT && session.fault);
  fake.flush_delay = 0;
  assert(bcm2711_v3d_mmu_recover_close(&session) == 0);

  assert(init_mmu(&session, &fake) == 0);
  fake.tlb_delay = 2000u;
  assert(bcm2711_v3d_mmu_start(&session) == -ETIMEDOUT && session.fault);
  fake.tlb_delay = 0;
  assert(bcm2711_v3d_mmu_recover_close(&session) == 0);
}

static void test_context_errors(void)
{
  struct bcm2711_v3d_mmu_s session;
  struct fake_mmu_s fake;

  assert(init_mmu(&session, &fake) == 0);
  fake.in_irq = true;
  assert(bcm2711_v3d_mmu_start(&session) == -EPERM);
  assert(bcm2711_v3d_mmu_restore(&session) == -EPERM);
  assert(bcm2711_v3d_mmu_close(&session) == -EPERM);
  assert(bcm2711_v3d_mmu_recover_close(&session) == -EPERM);
  assert(bcm2711_v3d_mmu_flush(&session) == -EPERM);
  assert(bcm2711_v3d_mmu_map(&session, 1, UINT64_C(0x100000), 1, true) ==
         -EPERM);
  assert(bcm2711_v3d_mmu_unmap(&session, 1, 1) == -EPERM);
  fake.in_irq = false;
  assert(bcm2711_v3d_mmu_close(&session) == 0);
}

int main(void)
{
  test_initialize();
  test_inactive_mapping();
  test_table_failures();
  test_start_flush_restore();
  test_context_errors();
  return 0;
}
