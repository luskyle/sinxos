/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_cache.c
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
#include "raspi4b_v3d_cache.h"
#include "raspi4b_v3d_resources.h"

#define V3D_CORE0_BASE      (CONFIG_DEVICEIO_BASEADDR + UINT32_C(0x00c04000))
#define V3D_CTL_SLCACTL     0x024u
#define V3D_CTL_L2TCACTL    0x030u

static bool v3d_cache_address(uintptr_t address)
{
  uint32_t offset;

  if (address < V3D_CORE0_BASE ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      (address & 3u) != 0)
    {
      return false;
    }
  offset = (uint32_t)(address - V3D_CORE0_BASE);
  return offset == V3D_CTL_SLCACTL || offset == V3D_CTL_L2TCACTL;
}

static int v3d_cache_native_read32(void *context, uintptr_t address,
                                   uint32_t *value)
{
  (void)context;
  if (value == NULL || !v3d_cache_address(address))
    {
      return -EINVAL;
    }
  *value = getreg32(address);
  return 0;
}

static int v3d_cache_native_write32(void *context, uintptr_t address,
                                    uint32_t value)
{
  (void)context;
  if (!v3d_cache_address(address))
    {
      return -EINVAL;
    }
  putreg32(value, address);
  ARM64_DSB();
  return 0;
}

static void v3d_cache_native_delay(void *context, unsigned int microseconds)
{
  (void)context;
  if (microseconds != 0)
    {
      up_udelay(microseconds);
    }
}

static const struct bcm2711_v3d_cache_ops_s g_v3d_cache_ops =
{
  .read32 = v3d_cache_native_read32,
  .write32 = v3d_cache_native_write32,
  .delay_us = v3d_cache_native_delay
};

static int v3d_cache_precondition(void)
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

int raspi4b_v3d_cache_initialize(struct raspi4b_v3d_cache_s *session)
{
  struct raspi4b_v3d_resources_s resources;
  int ret;

  if (session == NULL)
    {
      return -EINVAL;
    }
  if (session->cache.identity != NULL)
    {
      return -EBUSY;
    }
  ret = raspi4b_v3d_resources_discover(fdt_get(), fdt_get_size(),
                                       &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (resources.core_base != V3D_CORE0_BASE)
    {
      return -EINVAL;
    }
  ret = v3d_cache_precondition();
  if (ret < 0)
    {
      return ret;
    }

  memset(session, 0, sizeof(*session));
  ret = bcm2711_v3d_cache_initialize(&session->cache, &g_v3d_cache_ops,
                                     session, resources.core_base);
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_cache_start(struct raspi4b_v3d_cache_s *session)
{
  int ret;

  if (session == NULL || session->cache.identity != &session->cache)
    {
      return -ENODEV;
    }
  ret = v3d_cache_precondition();
  if (ret < 0)
    {
      return ret;
    }
  return bcm2711_v3d_cache_start(&session->cache);
}

int raspi4b_v3d_cache_invalidate(struct raspi4b_v3d_cache_s *session)
{
  return bcm2711_v3d_cache_invalidate(session == NULL ? NULL :
                                      &session->cache);
}

int raspi4b_v3d_cache_clean(struct raspi4b_v3d_cache_s *session)
{
  return bcm2711_v3d_cache_clean(session == NULL ? NULL : &session->cache);
}

int raspi4b_v3d_cache_close(struct raspi4b_v3d_cache_s *session)
{
  int ret = bcm2711_v3d_cache_close(session == NULL ? NULL :
                                    &session->cache);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_cache_recover_close(struct raspi4b_v3d_cache_s *session)
{
  int ret = bcm2711_v3d_cache_recover_close(session == NULL ? NULL :
                                            &session->cache);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}
