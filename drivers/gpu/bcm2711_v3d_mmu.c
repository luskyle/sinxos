/****************************************************************************
 * drivers/gpu/bcm2711_v3d_mmu.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Register and PTE layout cross-checked against Linux rpi-6.6.y
 * drivers/gpu/drm/v3d/v3d_mmu.c and v3d_regs.h (GPL-2.0+). This is an
 * independent Apache-2.0 page-table/flush implementation.
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_v3d_mmu.h"

#define V3D_MMUC_CONTROL              UINT32_C(0x00001000)
#define V3D_MMUC_CONTROL_FLUSHING     (UINT32_C(1) << 2)
#define V3D_MMUC_CONTROL_FLUSH        (UINT32_C(1) << 1)
#define V3D_MMUC_CONTROL_ENABLE       (UINT32_C(1) << 0)

#define V3D_MMU_CTL                   UINT32_C(0x00001200)
#define V3D_MMU_CTL_CAP_EXCEEDED_ABORT (UINT32_C(1) << 26)
#define V3D_MMU_CTL_CAP_EXCEEDED_INT  (UINT32_C(1) << 25)
#define V3D_MMU_CTL_PT_INVALID_ABORT  (UINT32_C(1) << 19)
#define V3D_MMU_CTL_PT_INVALID_INT    (UINT32_C(1) << 18)
#define V3D_MMU_CTL_PT_INVALID_ENABLE (UINT32_C(1) << 16)
#define V3D_MMU_CTL_WRITE_VIOLATION_ABORT (UINT32_C(1) << 11)
#define V3D_MMU_CTL_WRITE_VIOLATION_INT   (UINT32_C(1) << 10)
#define V3D_MMU_CTL_TLB_CLEARING      (UINT32_C(1) << 7)
#define V3D_MMU_CTL_TLB_CLEAR         (UINT32_C(1) << 2)
#define V3D_MMU_CTL_ENABLE            (UINT32_C(1) << 0)

#define V3D_MMU_CTL_CONFIG_MASK \
  (V3D_MMU_CTL_CAP_EXCEEDED_ABORT | V3D_MMU_CTL_CAP_EXCEEDED_INT | \
   V3D_MMU_CTL_PT_INVALID_ABORT | V3D_MMU_CTL_PT_INVALID_INT | \
   V3D_MMU_CTL_PT_INVALID_ENABLE | V3D_MMU_CTL_WRITE_VIOLATION_ABORT | \
   V3D_MMU_CTL_WRITE_VIOLATION_INT | V3D_MMU_CTL_ENABLE)
#define V3D_MMU_CTL_RUN_CONFIG \
  (V3D_MMU_CTL_CONFIG_MASK & ~V3D_MMU_CTL_ENABLE)

#define V3D_MMU_PT_PA_BASE            UINT32_C(0x00001204)
#define V3D_MMU_ILLEGAL_ADDR          UINT32_C(0x00001230)
#define V3D_MMU_ILLEGAL_ADDR_ENABLE   (UINT32_C(1) << 31)
#define V3D_MMU_DEBUG_INFO            UINT32_C(0x00001238)
#define V3D_MMU_PA_WIDTH_SHIFT        8u
#define V3D_MMU_VA_WIDTH_SHIFT        4u

#define V3D_PTE_SUPERPAGE             (UINT32_C(1) << 31)
#define V3D_PTE_WRITEABLE             (UINT32_C(1) << 29)
#define V3D_PTE_VALID                 (UINT32_C(1) << 28)
#define V3D_PTE_ADDRESS_MASK          UINT32_C(0x0fffffff)
#define V3D_PHYS_PAGE_LIMIT           (UINT64_C(1) << 36)
#define V3D_MMU_POLL_LIMIT            1000u

static bool mmu_valid(const struct bcm2711_v3d_mmu_s *session)
{
  return session != NULL && session->identity == session &&
         session->ready && session->ops != NULL;
}

static int mmu_read(const struct bcm2711_v3d_mmu_s *session,
                    uint32_t offset, uint32_t *value)
{
  return session->ops->read32(session->context,
                              session->hub_base + offset, value);
}

static int mmu_write(const struct bcm2711_v3d_mmu_s *session,
                     uint32_t offset, uint32_t value)
{
  return session->ops->write32(session->context,
                               session->hub_base + offset, value);
}

static int mmu_fault(struct bcm2711_v3d_mmu_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
}

static uint32_t mmu_va_pages(const struct bcm2711_v3d_mmu_s *session)
{
  if (session->va_width <= 12u)
    {
      return 0;
    }
  if (session->va_width >= 32u)
    {
      return BCM2711_V3D_MMU_TABLE_ENTRIES;
    }
  return UINT32_C(1) << (session->va_width - 12u);
}

static uint64_t mmu_phys_limit(const struct bcm2711_v3d_mmu_s *session)
{
  uint64_t limit = UINT64_C(1) << session->pa_width;

  return limit < V3D_PHYS_PAGE_LIMIT ? limit : V3D_PHYS_PAGE_LIMIT;
}

static int mmu_wait_clear(const struct bcm2711_v3d_mmu_s *session,
                          uint32_t offset, uint32_t mask)
{
  uint32_t value;
  unsigned int i;
  int ret;

  for (i = 0; i < V3D_MMU_POLL_LIMIT; i++)
    {
      ret = mmu_read(session, offset, &value);
      if (ret < 0)
        {
          return ret;
        }
      if ((value & mask) == 0)
        {
          return 0;
        }
      session->ops->delay_us(session->context, 1u);
    }
  return -ETIMEDOUT;
}

static int mmu_flush_common(struct bcm2711_v3d_mmu_s *session)
{
  uint32_t control;
  int ret;

  ret = mmu_write(session, V3D_MMUC_CONTROL,
                  V3D_MMUC_CONTROL_FLUSH | V3D_MMUC_CONTROL_ENABLE);
  if (ret == 0)
    {
      ret = mmu_wait_clear(session, V3D_MMUC_CONTROL,
                           V3D_MMUC_CONTROL_FLUSHING);
    }
  if (ret == 0)
    {
      ret = mmu_read(session, V3D_MMU_CTL, &control);
    }
  if (ret == 0)
    {
      ret = mmu_write(session, V3D_MMU_CTL, control |
                      V3D_MMU_CTL_TLB_CLEAR);
    }
  if (ret == 0)
    {
      ret = mmu_wait_clear(session, V3D_MMU_CTL,
                           V3D_MMU_CTL_TLB_CLEARING);
    }
  return ret;
}

static int mmu_current_matches(const struct bcm2711_v3d_mmu_s *session)
{
  uint32_t ctl;
  uint32_t table;
  uint32_t illegal;
  uint32_t mmuc;
  int ret;

  ret = mmu_read(session, V3D_MMU_CTL, &ctl);
  if (ret == 0)
    {
      ret = mmu_read(session, V3D_MMU_PT_PA_BASE, &table);
    }
  if (ret == 0)
    {
      ret = mmu_read(session, V3D_MMU_ILLEGAL_ADDR, &illegal);
    }
  if (ret == 0)
    {
      ret = mmu_read(session, V3D_MMUC_CONTROL, &mmuc);
    }
  if (ret < 0)
    {
      return ret;
    }
  if ((ctl & V3D_MMU_CTL_CONFIG_MASK) != V3D_MMU_CTL_CONFIG_MASK ||
      (ctl & V3D_MMU_CTL_TLB_CLEARING) != 0 ||
      table != (uint32_t)(session->table_phys >> 12) ||
      illegal != ((uint32_t)(session->scratch_phys >> 12) |
                  V3D_MMU_ILLEGAL_ADDR_ENABLE) ||
      (mmuc & (V3D_MMUC_CONTROL_ENABLE |
               V3D_MMUC_CONTROL_FLUSHING)) != V3D_MMUC_CONTROL_ENABLE)
    {
      return -EUCLEAN;
    }
  return 0;
}

static int mmu_restore_registers(struct bcm2711_v3d_mmu_s *session)
{
  uint32_t ctl;
  uint32_t table;
  uint32_t illegal;
  uint32_t mmuc;
  int ret;

  ret = mmu_write(session, V3D_MMU_CTL,
                  session->original_ctl & ~V3D_MMU_CTL_ENABLE);
  if (ret == 0)
    {
      ret = mmu_write(session, V3D_MMU_PT_PA_BASE,
                      session->original_table);
    }
  if (ret == 0)
    {
      ret = mmu_write(session, V3D_MMU_ILLEGAL_ADDR,
                      session->original_illegal);
    }
  if (ret == 0)
    {
      ret = mmu_write(session, V3D_MMUC_CONTROL, session->original_mmuc);
    }
  if (ret == 0)
    {
      ret = mmu_write(session, V3D_MMU_CTL, session->original_ctl);
    }
  if (ret < 0)
    {
      return ret;
    }

  ret = mmu_read(session, V3D_MMU_CTL, &ctl);
  if (ret == 0)
    {
      ret = mmu_read(session, V3D_MMU_PT_PA_BASE, &table);
    }
  if (ret == 0)
    {
      ret = mmu_read(session, V3D_MMU_ILLEGAL_ADDR, &illegal);
    }
  if (ret == 0)
    {
      ret = mmu_read(session, V3D_MMUC_CONTROL, &mmuc);
    }
  if (ret < 0)
    {
      return ret;
    }
  if ((ctl & V3D_MMU_CTL_CONFIG_MASK) !=
        (session->original_ctl & V3D_MMU_CTL_CONFIG_MASK) ||
      table != session->original_table || illegal != session->original_illegal ||
      (mmuc & (V3D_MMUC_CONTROL_ENABLE | V3D_MMUC_CONTROL_FLUSHING)) !=
        (session->original_mmuc &
         (V3D_MMUC_CONTROL_ENABLE | V3D_MMUC_CONTROL_FLUSHING)))
    {
      return -EUCLEAN;
    }
  return 0;
}

int bcm2711_v3d_mmu_initialize(struct bcm2711_v3d_mmu_s *session,
                               const struct bcm2711_v3d_mmu_ops_s *ops,
                               void *context, uintptr_t hub_base,
                               uint64_t table_phys, uint64_t scratch_phys)
{
  struct bcm2711_v3d_mmu_s local;
  uint32_t debug;
  uint8_t pa_width;
  uint8_t va_width;
  uint64_t limit;
  int ret;

  if (session == NULL || ops == NULL || ops->read32 == NULL ||
      ops->write32 == NULL || ops->table_read == NULL ||
      ops->table_write == NULL || ops->table_sync == NULL ||
      ops->delay_us == NULL || hub_base == 0 || (hub_base & 3u) != 0 ||
      hub_base > UINTPTR_MAX - V3D_MMU_DEBUG_INFO ||
      (table_phys & (BCM2711_V3D_MMU_PAGE_SIZE - 1u)) != 0 ||
      (scratch_phys & (BCM2711_V3D_MMU_PAGE_SIZE - 1u)) != 0 ||
      table_phys == 0 || scratch_phys == 0 ||
      table_phys > UINT64_MAX - (BCM2711_V3D_MMU_TABLE_SIZE - 1u) ||
      scratch_phys > UINT64_MAX - (BCM2711_V3D_MMU_PAGE_SIZE - 1u))
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  local.ops = ops;
  local.context = context;
  local.hub_base = hub_base;
  local.table_phys = table_phys;
  local.scratch_phys = scratch_phys;
  ret = mmu_read(&local, V3D_MMU_DEBUG_INFO, &debug);
  if (ret < 0)
    {
      return ret;
    }
  local.version = (uint8_t)(debug & 0xfu);
  va_width = (uint8_t)(30u + ((debug >> V3D_MMU_VA_WIDTH_SHIFT) & 0xfu));
  pa_width = (uint8_t)(30u + ((debug >> V3D_MMU_PA_WIDTH_SHIFT) & 0xfu));
  if (va_width > 32u || pa_width > 36u)
    {
      return -ENOTSUP;
    }
  local.va_width = va_width;
  local.pa_width = pa_width;
  limit = mmu_phys_limit(&local);
  if (table_phys > limit ||
      table_phys + BCM2711_V3D_MMU_TABLE_SIZE > limit ||
      scratch_phys > limit ||
      scratch_phys + BCM2711_V3D_MMU_PAGE_SIZE > limit)
    {
      return -ERANGE;
    }

  ret = mmu_read(&local, V3D_MMU_CTL, &local.original_ctl);
  if (ret == 0)
    {
      ret = mmu_read(&local, V3D_MMU_PT_PA_BASE,
                     &local.original_table);
    }
  if (ret == 0)
    {
      ret = mmu_read(&local, V3D_MMU_ILLEGAL_ADDR,
                     &local.original_illegal);
    }
  if (ret == 0)
    {
      ret = mmu_read(&local, V3D_MMUC_CONTROL, &local.original_mmuc);
    }
  if (ret < 0)
    {
      return ret;
    }

  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2711_v3d_mmu_start(struct bcm2711_v3d_mmu_s *session)
{
  uint32_t table;
  uint32_t illegal;
  uint32_t ctl;
  int ret;

  if (!mmu_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->active)
    {
      return -EBUSY;
    }

  table = (uint32_t)(session->table_phys >> 12);
  illegal = (uint32_t)(session->scratch_phys >> 12) |
            V3D_MMU_ILLEGAL_ADDR_ENABLE;
  ctl = V3D_MMU_CTL_RUN_CONFIG | V3D_MMU_CTL_ENABLE;

  ret = mmu_write(session, V3D_MMU_PT_PA_BASE, table);
  if (ret == 0)
    {
      ret = mmu_write(session, V3D_MMU_CTL, ctl);
    }
  if (ret == 0)
    {
      ret = mmu_write(session, V3D_MMU_ILLEGAL_ADDR, illegal);
    }
  if (ret == 0)
    {
      ret = mmu_write(session, V3D_MMUC_CONTROL,
                      V3D_MMUC_CONTROL_ENABLE);
    }
  if (ret == 0)
    {
      ret = mmu_flush_common(session);
    }
  if (ret == 0)
    {
      ret = mmu_current_matches(session);
    }
  if (ret < 0)
    {
      return mmu_fault(session, ret);
    }

  session->active = true;
  return 0;
}

int bcm2711_v3d_mmu_flush(struct bcm2711_v3d_mmu_s *session)
{
  int ret;

  if (!mmu_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->active)
    {
      return -EINVAL;
    }

  ret = session->ops->table_sync(session->context);
  if (ret == 0)
    {
      ret = mmu_flush_common(session);
    }
  if (ret == 0)
    {
      ret = mmu_current_matches(session);
    }
  return ret < 0 ? mmu_fault(session, ret) : 0;
}

static int mmu_restore_common(struct bcm2711_v3d_mmu_s *session,
                              bool recover)
{
  int ret;

  if (!recover && session->active)
    {
      ret = mmu_current_matches(session);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = mmu_restore_registers(session);
  if (ret < 0)
    {
      return ret;
    }
  session->active = false;
  return 0;
}

int bcm2711_v3d_mmu_restore(struct bcm2711_v3d_mmu_s *session)
{
  int ret;

  if (!mmu_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  ret = mmu_restore_common(session, false);
  if (ret < 0)
    {
      return mmu_fault(session, ret);
    }
  return 0;
}

int bcm2711_v3d_mmu_close(struct bcm2711_v3d_mmu_s *session)
{
  int ret;

  if (!mmu_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  ret = mmu_restore_common(session, false);
  if (ret < 0)
    {
      return mmu_fault(session, ret);
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_v3d_mmu_recover_close(struct bcm2711_v3d_mmu_s *session)
{
  int ret;

  if (!mmu_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  ret = mmu_restore_common(session, true);
  if (ret < 0)
    {
      return mmu_fault(session, ret);
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

static int mmu_validate_range(const struct bcm2711_v3d_mmu_s *session,
                              uint32_t page, uint32_t pages)
{
  uint32_t limit = mmu_va_pages(session);

  if (pages == 0 || page == 0 || page >= limit ||
      pages > limit - page)
    {
      return -ERANGE;
    }
  return 0;
}

static uint32_t mmu_pte(uint64_t physical, bool writable)
{
  return V3D_PTE_VALID | (writable ? V3D_PTE_WRITEABLE : 0) |
         (uint32_t)(physical >> 12);
}

int bcm2711_v3d_mmu_map(struct bcm2711_v3d_mmu_s *session, uint32_t page,
                        uint64_t physical, uint32_t pages, bool writable)
{
  uint64_t limit;
  uint32_t i;
  uint32_t pte;
  int ret;

  if (!mmu_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  ret = mmu_validate_range(session, page, pages);
  if (ret < 0)
    {
      return ret;
    }
  if ((physical & (BCM2711_V3D_MMU_PAGE_SIZE - 1u)) != 0)
    {
      return -EINVAL;
    }
  if (physical > UINT64_MAX - ((uint64_t)pages << 12))
    {
      return -ERANGE;
    }
  limit = mmu_phys_limit(session);
  if (physical > limit || physical + ((uint64_t)pages << 12) > limit)
    {
      return -ERANGE;
    }

  for (i = 0; i < pages; i++)
    {
      uint32_t current;

      ret = session->ops->table_read(session->context, page + i, &current);
      if (ret < 0)
        {
          return mmu_fault(session, ret);
        }
      if (current != 0)
        {
          return -EBUSY;
        }
    }

  pte = mmu_pte(physical, writable);
  for (i = 0; i < pages; i++)
    {
      uint32_t readback;

      ret = session->ops->table_write(session->context, page + i, pte + i);
      if (ret == 0)
        {
          ret = session->ops->table_read(session->context, page + i,
                                         &readback);
        }
      if (ret == 0 && readback != pte + i)
        {
          ret = -EUCLEAN;
        }
      if (ret < 0)
        {
          break;
        }
    }
  if (ret == 0)
    {
      ret = session->ops->table_sync(session->context);
    }
  if (ret == 0 && session->active)
    {
      ret = mmu_flush_common(session);
    }
  if (ret < 0)
    {
      for (uint32_t j = 0; j < pages; j++)
        {
          (void)session->ops->table_write(session->context, page + j, 0);
        }
      (void)session->ops->table_sync(session->context);
      if (session->active)
        {
          (void)mmu_flush_common(session);
        }
      return mmu_fault(session, ret);
    }
  return 0;
}

int bcm2711_v3d_mmu_unmap(struct bcm2711_v3d_mmu_s *session,
                          uint32_t page, uint32_t pages)
{
  uint32_t i;
  int ret;

  if (!mmu_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  ret = mmu_validate_range(session, page, pages);
  if (ret < 0)
    {
      return ret;
    }

  for (i = 0; i < pages; i++)
    {
      uint32_t current;

      ret = session->ops->table_read(session->context, page + i, &current);
      if (ret < 0)
        {
          return mmu_fault(session, ret);
        }
      if ((current & V3D_PTE_VALID) == 0)
        {
          return -ENOENT;
        }
    }
  for (i = 0; i < pages; i++)
    {
      ret = session->ops->table_write(session->context, page + i, 0);
      if (ret < 0)
        {
          break;
        }
    }
  if (ret == 0)
    {
      ret = session->ops->table_sync(session->context);
    }
  if (ret == 0 && session->active)
    {
      ret = mmu_flush_common(session);
    }
  if (ret < 0)
    {
      return mmu_fault(session, ret);
    }
  return 0;
}

int bcm2711_v3d_mmu_lookup(const struct bcm2711_v3d_mmu_s *session,
                           uint32_t virtual_address, uint32_t bytes,
                           bool writable)
{
  uint64_t end;
  uint32_t first;
  uint32_t last;
  uint32_t i;
  uint64_t limit;

  if (!mmu_valid(session) || session->fault)
    {
      return session != NULL && session->fault ? -EUCLEAN : -ENODEV;
    }
  if (bytes == 0 || virtual_address > UINT32_MAX - (bytes - 1u))
    {
      return -ERANGE;
    }
  end = (uint64_t)virtual_address + bytes;
  limit = UINT64_C(1) << session->va_width;
  if (end > limit)
    {
      return -ERANGE;
    }
  first = virtual_address >> 12;
  last = (uint32_t)((end - 1u) >> 12);
  for (i = first; i <= last; i++)
    {
      uint32_t pte;
      int ret = session->ops->table_read(session->context, i, &pte);

      if (ret < 0)
        {
          return ret;
        }
      if ((pte & V3D_PTE_SUPERPAGE) != 0)
        {
          return -ENOTSUP;
        }
      if ((pte & V3D_PTE_VALID) == 0)
        {
          return -EFAULT;
        }
      if (writable && (pte & V3D_PTE_WRITEABLE) == 0)
        {
          return -EACCES;
        }
    }
  return 0;
}
