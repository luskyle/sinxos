/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_reset.c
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

#include "raspi4b_clock.h"
#include "raspi4b_pm.h"
#include "raspi4b_v3d_reset.h"

#define V3D_PM_BASE       (CONFIG_DEVICEIO_BASEADDR + UINT32_C(0x00100000))
#define V3D_ASB_BASE      (CONFIG_DEVICEIO_BASEADDR + UINT32_C(0x0000a000))
#define V3D_RPIVID_BASE   (CONFIG_DEVICEIO_BASEADDR + UINT32_C(0x00c11000))
#define V3D_BRIDGE_ADDR   (V3D_ASB_BASE + UINT32_C(0x20))
#define V3D_PM_GRAFX_ADDR (V3D_PM_BASE + UINT32_C(0x10c))
#define V3D_SLAVE_ADDR    (V3D_RPIVID_BASE + UINT32_C(0x08))
#define V3D_MASTER_ADDR   (V3D_RPIVID_BASE + UINT32_C(0x0c))

static bool v3d_reset_mapped(uintptr_t address)
{
  if (address < CONFIG_DEVICEIO_BASEADDR || (address & 3u) != 0)
    {
      return false;
    }
  return address - CONFIG_DEVICEIO_BASEADDR <=
         CONFIG_DEVICEIO_SIZE - sizeof(uint32_t);
}

static int v3d_reset_native_read32(void *context, uintptr_t address,
                                   uint32_t *value)
{
  (void)context;
  if (value == NULL || !v3d_reset_mapped(address) ||
      (address != V3D_BRIDGE_ADDR && address != V3D_PM_GRAFX_ADDR &&
       address != V3D_SLAVE_ADDR && address != V3D_MASTER_ADDR))
    {
      return -EINVAL;
    }

  *value = getreg32(address);
  return *value == UINT32_MAX ? -EIO : 0;
}

static int v3d_reset_native_write32(void *context, uintptr_t address,
                                    uint32_t value)
{
  (void)context;
  if (!v3d_reset_mapped(address) ||
      (address != V3D_PM_GRAFX_ADDR && address != V3D_SLAVE_ADDR &&
       address != V3D_MASTER_ADDR))
    {
      return -EINVAL;
    }

  putreg32(value, address);
  ARM64_DSB();
  return 0;
}

static void v3d_reset_native_delay(void *context, unsigned int microseconds)
{
  (void)context;
  if (microseconds != 0)
    {
      up_udelay(microseconds);
    }
}

static int v3d_reset_native_power(void *context, bool *on, bool *exists)
{
  struct raspi4b_v3d_reset_s *session = context;

  return raspi_firmware_power_get_state(session->power,
                                        RASPI4B_V3D_POWER_DOMAIN,
                                        on, exists);
}

static int v3d_reset_native_clock(void *context, bool *enabled)
{
  struct raspi4b_v3d_reset_s *session = context;

  return firmware_clock_get_state(&session->clock,
                                  RASPI4B_V3D_CLOCK_ID, enabled);
}

static const struct bcm2711_v3d_reset_ops_s g_v3d_reset_ops =
{
  .read32 = v3d_reset_native_read32,
  .write32 = v3d_reset_native_write32,
  .delay_us = v3d_reset_native_delay,
  .power_state = v3d_reset_native_power,
  .clock_state = v3d_reset_native_clock
};

static bool v3d_identity_equal(const struct bcm2711_v3d_identity_s *first,
                               const struct bcm2711_v3d_identity_s *second)
{
  return first->hub_base == second->hub_base &&
         first->core_base == second->core_base &&
         first->hub_ident0 == second->hub_ident0 &&
         first->hub_ident1 == second->hub_ident1 &&
         first->hub_ident2 == second->hub_ident2 &&
         first->hub_ident3 == second->hub_ident3 &&
         first->core_ident0 == second->core_ident0 &&
         first->core_ident1 == second->core_ident1 &&
         first->core_ident2 == second->core_ident2 &&
         first->technology_version == second->technology_version &&
         first->revision == second->revision &&
         first->cores == second->cores &&
         first->hosts == second->hosts &&
         first->has_mmu == second->has_mmu &&
         first->has_tfu == second->has_tfu &&
         first->has_tsy == second->has_tsy &&
         first->has_mso == second->has_mso &&
         first->has_l3_cache == second->has_l3_cache;
}

int raspi4b_v3d_reset_initialize(struct raspi4b_v3d_reset_s *session)
{
  struct raspi4b_v3d_resources_s resources;
  struct raspi_firmware_power_s *power;
  struct firmware_clock_s clock;
  int ret;

  if (session == NULL)
    {
      return -EINVAL;
    }
  if (session->controller.identity != NULL)
    {
      return -EBUSY;
    }

  ret = raspi4b_v3d_resources_discover(fdt_get(), fdt_get_size(),
                                       &resources);
  if (ret < 0)
    {
      return ret;
    }
  power = raspi4b_pm_firmware_power();
  if (power == NULL)
    {
      return -ENODEV;
    }
  ret = raspi4b_clock_firmware_provider(&clock);
  if (ret < 0)
    {
      return ret;
    }

  memset(session, 0, sizeof(*session));
  session->power = power;
  session->clock = clock;
  ret = bcm2711_v3d_reset_initialize(&session->controller,
                                     &g_v3d_reset_ops, session,
                                     V3D_PM_BASE, V3D_ASB_BASE,
                                     V3D_RPIVID_BASE);
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_reset_execute(struct raspi4b_v3d_reset_s *session)
{
  return bcm2711_v3d_reset_execute(session == NULL ? NULL :
                                   &session->controller);
}

int raspi4b_v3d_reset_restore(struct raspi4b_v3d_reset_s *session)
{
  return bcm2711_v3d_reset_restore(session == NULL ? NULL :
                                   &session->controller);
}

int raspi4b_v3d_reset_close(struct raspi4b_v3d_reset_s *session)
{
  int ret = bcm2711_v3d_reset_close(session == NULL ? NULL :
                                    &session->controller);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_reset_recover_close(struct raspi4b_v3d_reset_s *session)
{
  int ret = bcm2711_v3d_reset_recover_close(session == NULL ? NULL :
                                            &session->controller);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_reset_selftest(
  struct raspi4b_v3d_reset_test_result_s *result)
{
  struct raspi4b_v3d_reset_test_result_s local;
  struct raspi4b_v3d_probe_result_s before;
  struct raspi4b_v3d_probe_result_s after;
  struct raspi4b_v3d_reset_s session;
  int cleanup = 0;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  memset(&local, 0, sizeof(local));
  memset(&session, 0, sizeof(session));

  ret = raspi4b_v3d_probe_native(&before);
  if (ret < 0)
    {
      return ret;
    }
  local.before = before.identity;

  ret = raspi4b_v3d_reset_initialize(&session);
  if (ret == 0)
    {
      local.bridge_id = session.controller.bridge_id;
      ret = raspi4b_v3d_reset_execute(&session);
    }
  if (ret == 0)
    {
      local.resets = 1u;
      ret = raspi4b_v3d_probe_native(&after);
      if (ret == 0)
        {
          local.after = after.identity;
          if (!v3d_identity_equal(&before.identity, &after.identity))
            {
              ret = -EUCLEAN;
            }
        }
    }

  if (session.controller.identity != NULL)
    {
      cleanup = ret == 0 ? raspi4b_v3d_reset_close(&session) :
                           raspi4b_v3d_reset_recover_close(&session);
      local.recovery_error = cleanup;
      local.restored = cleanup == 0;
      if (ret == 0 && cleanup < 0)
        {
          ret = cleanup;
        }
    }

  *result = local;
  return ret;
}
