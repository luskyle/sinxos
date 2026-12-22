/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_irq.c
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

#include "raspi4b_clock.h"
#include "raspi4b_pm.h"
#include "raspi4b_rpivid_device.h"
#include "raspi4b_rpivid_irq.h"

static bool rpivid_irq_address(uintptr_t address)
{
  return address == RASPI4B_RPIVID_INTC_ADDRESS &&
         address >= CONFIG_DEVICEIO_BASEADDR &&
         address - CONFIG_DEVICEIO_BASEADDR < CONFIG_DEVICEIO_SIZE;
}

static int rpivid_irq_native_read32(void *context, uintptr_t address,
                                    uint32_t *value)
{
  (void)context;
  if (value == NULL || !rpivid_irq_address(address))
    {
      return -EINVAL;
    }
  *value = getreg32(address);
  return 0;
}

static int rpivid_irq_native_write32(void *context, uintptr_t address,
                                     uint32_t value)
{
  (void)context;
  if (!rpivid_irq_address(address))
    {
      return -EINVAL;
    }
  putreg32(value, address);
  ARM64_DSB();
  return 0;
}

static int rpivid_irq_native_attach(void *context, unsigned int irq,
                                    xcpt_t handler, void *argument)
{
  (void)context;
  if (irq != RASPI4B_RPIVID_IRQ || irq >= (unsigned int)NR_IRQS)
    {
      return -EINVAL;
    }
  return irq_attach_exclusive((int)irq, handler, argument);
}

static int rpivid_irq_native_detach(void *context, unsigned int irq,
                                    xcpt_t handler, void *argument)
{
  (void)context;
  if (irq != RASPI4B_RPIVID_IRQ)
    {
      return -EINVAL;
    }
  return irq_detach_exclusive((int)irq, handler, argument);
}

static int rpivid_irq_native_enable(void *context, unsigned int irq)
{
  (void)context;
  if (irq != RASPI4B_RPIVID_IRQ || irq >= (unsigned int)NR_IRQS)
    {
      return -EINVAL;
    }
  up_enable_irq((int)irq);
  return 0;
}

static int rpivid_irq_native_disable(void *context, unsigned int irq)
{
  (void)context;
  if (irq != RASPI4B_RPIVID_IRQ || irq >= (unsigned int)NR_IRQS)
    {
      return -EINVAL;
    }
  up_disable_irq((int)irq);
  return 0;
}

static const struct bcm2711_rpivid_irq_ops_s g_rpivid_irq_ops =
{
  .read32 = rpivid_irq_native_read32,
  .write32 = rpivid_irq_native_write32,
  .attach = rpivid_irq_native_attach,
  .detach = rpivid_irq_native_detach,
  .enable = rpivid_irq_native_enable,
  .disable = rpivid_irq_native_disable
};

static int rpivid_irq_precondition(void)
{
  struct firmware_clock_s clock;
  bool enabled = false;
  int ret;

  ret = raspi4b_clock_firmware_provider(&clock);
  if (ret < 0)
    {
      return ret;
    }
  ret = firmware_clock_get_state(&clock, RASPI4B_RPIVID_CLOCK_ID, &enabled);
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

int raspi4b_rpivid_irq_initialize(struct raspi4b_rpivid_irq_s *session)
{
  struct raspi4b_rpivid_resources_s resources;
  int ret;

  if (session == NULL)
    {
      return -EINVAL;
    }
  if (session->irq.identity != NULL)
    {
      return -EBUSY;
    }
  ret = raspi4b_rpivid_resources_discover(fdt_get(), fdt_get_size(),
                                          &resources);
  if (ret < 0)
    {
      return ret;
    }
  ret = rpivid_irq_precondition();
  if (ret < 0)
    {
      return ret;
    }

  memset(session, 0, sizeof(*session));
  return bcm2711_rpivid_irq_initialize(&session->irq, &g_rpivid_irq_ops,
                                       session, resources.intc_base,
                                       resources.irq);
}

int raspi4b_rpivid_irq_start(struct raspi4b_rpivid_irq_s *session)
{
  int ret;

  if (session == NULL || session->irq.identity != &session->irq)
    {
      return -ENODEV;
    }
  ret = rpivid_irq_precondition();
  if (ret < 0)
    {
      return ret;
    }
  return bcm2711_rpivid_irq_start(&session->irq);
}

int raspi4b_rpivid_irq_restore(struct raspi4b_rpivid_irq_s *session)
{
  return bcm2711_rpivid_irq_restore(session == NULL ? NULL : &session->irq);
}

int raspi4b_rpivid_irq_close(struct raspi4b_rpivid_irq_s *session)
{
  int ret = bcm2711_rpivid_irq_close(session == NULL ? NULL : &session->irq);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_rpivid_irq_recover_close(struct raspi4b_rpivid_irq_s *session)
{
  int ret = bcm2711_rpivid_irq_recover_close(session == NULL ? NULL :
                                             &session->irq);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_rpivid_irq_selftest(
  struct raspi4b_rpivid_irq_test_result_s *result)
{
  struct raspi4b_rpivid_irq_test_result_s local;
  struct raspi4b_rpivid_device_s device;
  struct raspi4b_rpivid_irq_s irq;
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

  ret = raspi4b_rpivid_device_initialize(&device);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_rpivid_device_start(&device);
  if (ret == 0)
    {
      ret = raspi4b_rpivid_irq_initialize(&irq);
    }
  if (ret == 0)
    {
      ret = raspi4b_rpivid_irq_start(&irq);
    }
  if (irq.irq.identity != NULL)
    {
      cleanup = irq.irq.fault ? raspi4b_rpivid_irq_recover_close(&irq) :
                                raspi4b_rpivid_irq_close(&irq);
      if (cleanup < 0)
        {
          local.recovery_error = cleanup;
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
      cleanup = device.device.fault ?
                  raspi4b_rpivid_device_recover_close(&device) :
                  raspi4b_rpivid_device_close(&device);
      local.recovery_error = cleanup;
      local.restored = cleanup == 0;
      if (ret == 0 && cleanup < 0)
        {
          ret = cleanup;
        }
    }
  else
    {
      local.restored = cleanup == 0;
    }
  *result = local;
  return ret;
}
