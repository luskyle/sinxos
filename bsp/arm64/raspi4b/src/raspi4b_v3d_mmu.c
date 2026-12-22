/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_mmu.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "drivers/clock/firmware_clock.h"
#include "drivers/power/raspi_firmware_power.h"

#include "raspi4b_clock.h"
#include "raspi4b_pm.h"
#include "raspi4b_v3d_device.h"
#include "raspi4b_v3d_irq.h"
#include "raspi4b_v3d_mmu.h"

#define V3D_HUB_BASE          (CONFIG_DEVICEIO_BASEADDR + UINT32_C(0x00c00000))
#define V3D_MMUC_CONTROL      0x1000u
#define V3D_MMU_CTL           0x1200u
#define V3D_MMU_PT_PA_BASE    0x1204u
#define V3D_MMU_ILLEGAL_ADDR  0x1230u
#define V3D_MMU_DEBUG_INFO    0x1238u

#ifdef CONFIG_RASPI4B_V3D_MMU_SELFTEST
static uint32_t g_v3d_mmu_table[BCM2711_V3D_MMU_TABLE_ENTRIES]
  __attribute__((aligned(BCM2711_V3D_MMU_PAGE_SIZE)));
static uint32_t g_v3d_mmu_scratch[BCM2711_V3D_MMU_PAGE_SIZE / sizeof(uint32_t)]
  __attribute__((aligned(BCM2711_V3D_MMU_PAGE_SIZE)));
#endif

static bool v3d_mmu_address(uintptr_t address)
{
  uint32_t offset;

  if (address < V3D_HUB_BASE || address - V3D_HUB_BASE > V3D_MMU_DEBUG_INFO ||
      (address & 3u) != 0)
    {
      return false;
    }
  offset = (uint32_t)(address - V3D_HUB_BASE);
  return offset == V3D_MMUC_CONTROL || offset == V3D_MMU_CTL ||
         offset == V3D_MMU_PT_PA_BASE ||
         offset == V3D_MMU_ILLEGAL_ADDR || offset == V3D_MMU_DEBUG_INFO;
}

static int v3d_mmu_native_read32(void *context, uintptr_t address,
                                 uint32_t *value)
{
  (void)context;
  if (value == NULL || !v3d_mmu_address(address))
    {
      return -EINVAL;
    }
  *value = getreg32(address);
  return 0;
}

static int v3d_mmu_native_write32(void *context, uintptr_t address,
                                  uint32_t value)
{
  (void)context;
  if (!v3d_mmu_address(address) ||
      address == V3D_HUB_BASE + V3D_MMU_DEBUG_INFO)
    {
      return -EINVAL;
    }
  putreg32(value, address);
  ARM64_DSB();
  return 0;
}

static int v3d_mmu_native_table_read(void *context, uint32_t index,
                                     uint32_t *value)
{
  struct raspi4b_v3d_mmu_s *session = context;

  if (session == NULL || session->table == NULL || value == NULL ||
      index >= BCM2711_V3D_MMU_TABLE_ENTRIES)
    {
      return -EINVAL;
    }
  *value = session->table[index];
  return 0;
}

static int v3d_mmu_native_table_write(void *context, uint32_t index,
                                      uint32_t value)
{
  struct raspi4b_v3d_mmu_s *session = context;

  if (session == NULL || session->table == NULL ||
      index >= BCM2711_V3D_MMU_TABLE_ENTRIES)
    {
      return -EINVAL;
    }
  session->table[index] = value;
  return 0;
}

static int v3d_mmu_native_table_sync(void *context)
{
  struct raspi4b_v3d_mmu_s *session = context;
  uintptr_t start;

  if (session == NULL || session->table == NULL)
    {
      return -EINVAL;
    }
  start = (uintptr_t)session->table;
  if (start > UINTPTR_MAX - BCM2711_V3D_MMU_TABLE_SIZE)
    {
      return -EINVAL;
    }
  up_clean_dcache(start, start + BCM2711_V3D_MMU_TABLE_SIZE);
  return 0;
}

static void v3d_mmu_native_delay(void *context, unsigned int microseconds)
{
  (void)context;
  if (microseconds != 0)
    {
      up_udelay(microseconds);
    }
}

static const struct bcm2711_v3d_mmu_ops_s g_v3d_mmu_ops =
{
  .read32 = v3d_mmu_native_read32,
  .write32 = v3d_mmu_native_write32,
  .table_read = v3d_mmu_native_table_read,
  .table_write = v3d_mmu_native_table_write,
  .table_sync = v3d_mmu_native_table_sync,
  .delay_us = v3d_mmu_native_delay
};

static int v3d_mmu_precondition(void)
{
  struct raspi_firmware_power_s *power;
  struct firmware_clock_s clock;
  bool on = false;
  bool exists = false;
  bool enabled = false;
  int ret;

  power = raspi4b_pm_firmware_power();
  if (power == NULL)
    {
      return -ENODEV;
    }
  ret = raspi_firmware_power_get_state(power, RASPI4B_V3D_POWER_DOMAIN,
                                       &on, &exists);
  if (ret > 0)
    {
      return -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  if (!exists)
    {
      return -ENODEV;
    }
  if (!on)
    {
      return -EAGAIN;
    }
  ret = raspi4b_clock_firmware_provider(&clock);
  if (ret < 0)
    {
      return ret;
    }
  ret = firmware_clock_get_state(&clock, RASPI4B_V3D_CLOCK_ID, &enabled);
  if (ret > 0)
    {
      return -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  return enabled ? 0 : -EAGAIN;
}

int raspi4b_v3d_mmu_initialize(struct raspi4b_v3d_mmu_s *session,
                               volatile uint32_t *table,
                               uint64_t table_phys,
                               volatile uint32_t *scratch,
                               uint64_t scratch_phys)
{
  struct raspi4b_v3d_resources_s resources;
  int ret;

  if (session == NULL || table == NULL || scratch == NULL ||
      ((uintptr_t)scratch & (BCM2711_V3D_MMU_PAGE_SIZE - 1u)) != 0)
    {
      return -EINVAL;
    }
  if (session->mmu.identity != NULL)
    {
      return -EBUSY;
    }
  ret = raspi4b_v3d_resources_discover(fdt_get(), fdt_get_size(),
                                       &resources);
  if (ret < 0)
    {
      return ret;
    }
  ret = v3d_mmu_precondition();
  if (ret < 0)
    {
      return ret;
    }

  memset(session, 0, sizeof(*session));
  session->table = table;
  ret = bcm2711_v3d_mmu_initialize(&session->mmu, &g_v3d_mmu_ops,
                                   session, V3D_HUB_BASE, table_phys,
                                   scratch_phys);
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_mmu_start(struct raspi4b_v3d_mmu_s *session)
{
  int ret;

  if (session == NULL || session->mmu.identity != &session->mmu)
    {
      return -ENODEV;
    }
  ret = v3d_mmu_precondition();
  if (ret < 0)
    {
      return ret;
    }
  return bcm2711_v3d_mmu_start(&session->mmu);
}

int raspi4b_v3d_mmu_restore(struct raspi4b_v3d_mmu_s *session)
{
  return bcm2711_v3d_mmu_restore(session == NULL ? NULL : &session->mmu);
}

int raspi4b_v3d_mmu_close(struct raspi4b_v3d_mmu_s *session)
{
  int ret = bcm2711_v3d_mmu_close(session == NULL ? NULL : &session->mmu);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_mmu_recover_close(struct raspi4b_v3d_mmu_s *session)
{
  int ret = bcm2711_v3d_mmu_recover_close(session == NULL ? NULL :
                                          &session->mmu);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_mmu_flush(struct raspi4b_v3d_mmu_s *session)
{
  return bcm2711_v3d_mmu_flush(session == NULL ? NULL : &session->mmu);
}

int raspi4b_v3d_mmu_map(struct raspi4b_v3d_mmu_s *session, uint32_t page,
                        uint64_t physical, uint32_t pages, bool writable)
{
  return bcm2711_v3d_mmu_map(session == NULL ? NULL : &session->mmu,
                             page, physical, pages, writable);
}

int raspi4b_v3d_mmu_unmap(struct raspi4b_v3d_mmu_s *session,
                          uint32_t page, uint32_t pages)
{
  return bcm2711_v3d_mmu_unmap(session == NULL ? NULL : &session->mmu,
                               page, pages);
}

int raspi4b_v3d_mmu_selftest(struct raspi4b_v3d_mmu_test_result_s *result)
{
#ifdef CONFIG_RASPI4B_V3D_MMU_SELFTEST
  struct raspi4b_v3d_mmu_test_result_s local;
  struct raspi4b_v3d_device_s device;
  struct raspi4b_v3d_irq_s irq;
  struct raspi4b_v3d_mmu_s mmu;
  uint64_t table_phys;
  uint64_t scratch_phys;
  int cleanup = 0;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  memset(&local, 0, sizeof(local));
  memset(&device, 0, sizeof(device));
  memset(&irq, 0, sizeof(irq));
  memset(&mmu, 0, sizeof(mmu));
  table_phys = (uint64_t)(uintptr_t)g_v3d_mmu_table;
  scratch_phys = (uint64_t)(uintptr_t)g_v3d_mmu_scratch;

  ret = raspi4b_v3d_device_initialize(&device);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_v3d_device_start(&device);
  if (ret == 0)
    {
      ret = raspi4b_v3d_irq_initialize(&irq);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_irq_start(&irq);
    }
  if (ret == 0)
    {
      memset(g_v3d_mmu_table, 0, sizeof(g_v3d_mmu_table));
      memset(g_v3d_mmu_scratch, 0, sizeof(g_v3d_mmu_scratch));
      ret = raspi4b_v3d_mmu_initialize(&mmu, g_v3d_mmu_table, table_phys,
                                       g_v3d_mmu_scratch, scratch_phys);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_mmu_map(&mmu, 1u, scratch_phys, 1u, true);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_mmu_start(&mmu);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_mmu_flush(&mmu);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_mmu_map(&mmu, 2u, scratch_phys, 1u, false);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_mmu_unmap(&mmu, 2u, 1u);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_mmu_unmap(&mmu, 1u, 1u);
    }
  if (ret == 0 && (irq.irq.core_seen != 0 || irq.irq.hub_seen != 0))
    {
      ret = -EIO;
    }

  local.va_width = mmu.mmu.va_width;
  local.pa_width = mmu.mmu.pa_width;
  local.version = mmu.mmu.version;
  local.mapped_pages = ret == 0 ? 2u : 0u;
  local.irq_dispatches = irq.irq.dispatches;
  local.irq_core_seen = irq.irq.core_seen;
  local.irq_hub_seen = irq.irq.hub_seen;

  if (mmu.mmu.identity != NULL)
    {
      cleanup = mmu.mmu.fault ? raspi4b_v3d_mmu_recover_close(&mmu) :
                                raspi4b_v3d_mmu_close(&mmu);
      if (cleanup < 0)
        {
          local.recovery_error = cleanup;
          *result = local;
          return ret == 0 ? cleanup : ret;
        }
    }
  if (irq.irq.identity != NULL)
    {
      cleanup = irq.irq.fault ? raspi4b_v3d_irq_recover_close(&irq) :
                                raspi4b_v3d_irq_close(&irq);
      if (cleanup < 0)
        {
          local.recovery_error = cleanup;
          *result = local;
          return ret == 0 ? cleanup : ret;
        }
    }
  if (device.device.identity != NULL)
    {
      cleanup = device.device.fault ?
                  raspi4b_v3d_device_recover_close(&device) :
                  raspi4b_v3d_device_close(&device);
      local.recovery_error = cleanup;
      local.restored = cleanup == 0;
      if (ret == 0 && cleanup < 0)
        {
          ret = cleanup;
        }
    }
  *result = local;
  return ret;
#else
  (void)result;
  return -ENOSYS;
#endif
}
