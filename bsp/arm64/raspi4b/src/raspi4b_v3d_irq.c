/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/irq.h"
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

#define V3D_HUB_BASE       (CONFIG_DEVICEIO_BASEADDR + UINT32_C(0x00c00000))
#define V3D_CORE0_BASE     (CONFIG_DEVICEIO_BASEADDR + UINT32_C(0x00c04000))
#define V3D_IRQ_MIN_OFFSET UINT32_C(0x50)
#define V3D_IRQ_MAX_OFFSET UINT32_C(0x64)

static bool v3d_irq_address(uintptr_t address)
{
  uintptr_t offset;

  if (address < CONFIG_DEVICEIO_BASEADDR || (address & 3u) != 0 ||
      address - CONFIG_DEVICEIO_BASEADDR >=
        CONFIG_DEVICEIO_SIZE - sizeof(uint32_t))
    {
      return false;
    }
  if (address >= V3D_HUB_BASE && address <= V3D_HUB_BASE + V3D_IRQ_MAX_OFFSET)
    {
      offset = address - V3D_HUB_BASE;
    }
  else if (address >= V3D_CORE0_BASE &&
           address <= V3D_CORE0_BASE + V3D_IRQ_MAX_OFFSET)
    {
      offset = address - V3D_CORE0_BASE;
    }
  else
    {
      return false;
    }
  return offset >= V3D_IRQ_MIN_OFFSET && offset <= V3D_IRQ_MAX_OFFSET;
}

static int v3d_irq_native_read32(void *context, uintptr_t address,
                                 uint32_t *value)
{
  (void)context;
  if (value == NULL || !v3d_irq_address(address))
    {
      return -EINVAL;
    }
  *value = getreg32(address);
  return 0;
}

static int v3d_irq_native_write32(void *context, uintptr_t address,
                                  uint32_t value)
{
  (void)context;
  if (!v3d_irq_address(address))
    {
      return -EINVAL;
    }
  putreg32(value, address);
  ARM64_DSB();
  return 0;
}

static int v3d_irq_native_attach(void *context, unsigned int irq,
                                 xcpt_t handler, void *argument)
{
  (void)context;
  if (irq != BCM2711_V3D_IRQ_NUMBER || irq >= (unsigned int)NR_IRQS)
    {
      return -EINVAL;
    }
  return irq_attach_exclusive((int)irq, handler, argument);
}

static int v3d_irq_native_detach(void *context, unsigned int irq,
                                 xcpt_t handler, void *argument)
{
  (void)context;
  if (irq != BCM2711_V3D_IRQ_NUMBER)
    {
      return -EINVAL;
    }
  return irq_detach_exclusive((int)irq, handler, argument);
}

static int v3d_irq_native_enable(void *context, unsigned int irq)
{
  (void)context;
  if (irq != BCM2711_V3D_IRQ_NUMBER || irq >= (unsigned int)NR_IRQS)
    {
      return -EINVAL;
    }
  up_enable_irq((int)irq);
  return 0;
}

static int v3d_irq_native_disable(void *context, unsigned int irq)
{
  (void)context;
  if (irq != BCM2711_V3D_IRQ_NUMBER || irq >= (unsigned int)NR_IRQS)
    {
      return -EINVAL;
    }
  up_disable_irq((int)irq);
  return 0;
}

static const struct bcm2711_v3d_irq_ops_s g_v3d_irq_ops =
{
  .read32 = v3d_irq_native_read32,
  .write32 = v3d_irq_native_write32,
  .attach = v3d_irq_native_attach,
  .detach = v3d_irq_native_detach,
  .enable = v3d_irq_native_enable,
  .disable = v3d_irq_native_disable
};

static int v3d_irq_precondition(void)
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

int raspi4b_v3d_irq_initialize(struct raspi4b_v3d_irq_s *session)
{
  struct raspi4b_v3d_resources_s resources;
  int ret;

  if (session == NULL)
    {
      return -EINVAL;
    }
  if (session->irq.identity != NULL)
    {
      return -EBUSY;
    }
  ret = raspi4b_v3d_resources_discover(fdt_get(), fdt_get_size(),
                                       &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (resources.irq != RASPI4B_V3D_IRQ ||
      resources.irq != BCM2711_V3D_IRQ_NUMBER)
    {
      return -EINVAL;
    }
  ret = v3d_irq_precondition();
  if (ret < 0)
    {
      return ret;
    }

  memset(session, 0, sizeof(*session));
  return bcm2711_v3d_irq_initialize(&session->irq, &g_v3d_irq_ops,
                                    session, V3D_HUB_BASE, V3D_CORE0_BASE,
                                    BCM2711_V3D_IRQ_NUMBER);
}

int raspi4b_v3d_irq_start(struct raspi4b_v3d_irq_s *session)
{
  int ret;

  if (session == NULL || session->irq.identity != &session->irq)
    {
      return -ENODEV;
    }
  ret = v3d_irq_precondition();
  if (ret < 0)
    {
      return ret;
    }
  return bcm2711_v3d_irq_start(&session->irq);
}

int raspi4b_v3d_irq_restore(struct raspi4b_v3d_irq_s *session)
{
  return bcm2711_v3d_irq_restore(session == NULL ? NULL :
                                 &session->irq);
}

int raspi4b_v3d_irq_close(struct raspi4b_v3d_irq_s *session)
{
  int ret = bcm2711_v3d_irq_close(session == NULL ? NULL :
                                  &session->irq);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_irq_recover_close(struct raspi4b_v3d_irq_s *session)
{
  int ret = bcm2711_v3d_irq_recover_close(session == NULL ? NULL :
                                          &session->irq);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_irq_raise(struct raspi4b_v3d_irq_s *session,
                          uint32_t core_bits, uint32_t hub_bits)
{
  return bcm2711_v3d_irq_raise(session == NULL ? NULL :
                               &session->irq, core_bits, hub_bits);
}

int raspi4b_v3d_irq_selftest(struct raspi4b_v3d_irq_test_result_s *result)
{
  struct raspi4b_v3d_irq_test_result_s local;
  struct raspi4b_v3d_device_s device;
  struct raspi4b_v3d_irq_s owner;
  uint64_t before;
  int cleanup = 0;
  int device_ret = 0;
  int ret;
  unsigned int i;

  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  memset(&local, 0, sizeof(local));
  memset(&device, 0, sizeof(device));
  memset(&owner, 0, sizeof(owner));

  ret = raspi4b_v3d_device_initialize(&device);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_v3d_device_start(&device);
  if (ret == 0)
    {
      ret = raspi4b_v3d_irq_initialize(&owner);
    }
  if (ret == 0)
    {
      ret = raspi4b_v3d_irq_start(&owner);
    }
  if (ret == 0)
    {
      before = owner.irq.dispatches;
      ret = raspi4b_v3d_irq_raise(&owner, UINT32_C(1), UINT32_C(2));
      for (i = 0; ret == 0 && i < 100000u &&
                   owner.irq.dispatches == before && !owner.irq.fault;
           i++)
        {
          up_udelay(1);
        }
      if (owner.irq.fault)
        {
          ret = owner.irq.last_error;
        }
      else if (owner.irq.dispatches == before)
        {
          ret = -ETIMEDOUT;
        }
      else if ((owner.irq.core_seen & UINT32_C(1)) == 0 ||
               (owner.irq.hub_seen & UINT32_C(2)) == 0)
        {
          ret = -EUCLEAN;
        }
      local.dispatches = owner.irq.dispatches - before;
      local.core_seen = owner.irq.core_seen;
      local.hub_seen = owner.irq.hub_seen;
    }

  if (owner.irq.identity != NULL)
    {
      cleanup = owner.irq.fault ? raspi4b_v3d_irq_recover_close(&owner) :
                                  raspi4b_v3d_irq_close(&owner);
      if (cleanup < 0)
        {
          local.recovery_error = cleanup;
          local.restored = false;
          if (ret == 0)
            {
              ret = cleanup;
            }
          *result = local;
          return ret;
        }
    }
  if (device.device.identity != NULL)
    {
      device_ret = device.device.fault ?
                     raspi4b_v3d_device_recover_close(&device) :
                     raspi4b_v3d_device_close(&device);
      local.recovery_error = device_ret;
      local.restored = device_ret == 0;
      if (ret == 0 && device_ret < 0)
        {
          ret = device_ret;
        }
    }
  else
    {
      local.restored = cleanup == 0;
    }
  *result = local;
  return ret;
}
