/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_rpivid_device.c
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
#include "raspi4b_rpivid_device.h"

#define RPIVID_RPI_VERSION 0x3cu

static int rpivid_device_clock_state(void *context, bool *enabled)
{
  struct raspi4b_rpivid_device_s *session = context;
  int ret;

  if (session == NULL || enabled == NULL)
    {
      return -EINVAL;
    }
  ret = firmware_clock_get_state(&session->clock.clock,
                                 RASPI4B_RPIVID_CLOCK_ID, enabled);
  return ret > 0 ? -EIO : ret;
}

static int rpivid_device_clock_acquire(void *context)
{
  struct raspi4b_rpivid_device_s *session = context;

  return session == NULL ? -EINVAL :
         firmware_clock_state_session_acquire(&session->clock);
}

static int rpivid_device_clock_set(void *context, bool enabled)
{
  struct raspi4b_rpivid_device_s *session = context;

  return session == NULL ? -EINVAL :
         firmware_clock_state_session_set(&session->clock, enabled);
}

static int rpivid_device_clock_restore(void *context)
{
  struct raspi4b_rpivid_device_s *session = context;

  return session == NULL ? -EINVAL :
         firmware_clock_state_session_restore(&session->clock);
}

static int rpivid_device_clock_recover(void *context)
{
  struct raspi4b_rpivid_device_s *session = context;

  return session == NULL ? -EINVAL :
         firmware_clock_state_session_recover_close(&session->clock);
}

static int rpivid_device_native_read32(void *context, uintptr_t base,
                                       uint32_t offset, uint32_t *value)
{
  uintptr_t address;

  (void)context;
  if (value == NULL ||
      !((base == RASPI4B_RPIVID_INTC_ADDRESS && offset == 0) ||
        (base == RASPI4B_RPIVID_HEVC_ADDRESS && offset == RPIVID_RPI_VERSION)) ||
      base < CONFIG_DEVICEIO_BASEADDR ||
      base - CONFIG_DEVICEIO_BASEADDR >=
        CONFIG_DEVICEIO_SIZE - sizeof(uint32_t))
    {
      return -EINVAL;
    }
  address = base + offset;
  if ((address & 3u) != 0 || address - CONFIG_DEVICEIO_BASEADDR >
      CONFIG_DEVICEIO_SIZE - sizeof(uint32_t))
    {
      return -EINVAL;
    }
  *value = getreg32(address);
  return 0;
}

static int rpivid_device_read_identity(
  void *context, struct bcm2711_rpivid_identity_s *identity)
{
  static const struct bcm2711_rpivid_ops_s native =
    {
      .read32 = rpivid_device_native_read32
    };
  struct raspi4b_rpivid_device_s *session = context;

  if (session == NULL || identity == NULL)
    {
      return -EINVAL;
    }
  return bcm2711_rpivid_read_identity(&native, NULL,
                                      session->resources.intc_base,
                                      session->resources.hevc_base,
                                      identity);
}

static const struct bcm2711_rpivid_device_ops_s g_rpivid_device_ops =
{
  .clock_state = rpivid_device_clock_state,
  .clock_acquire = rpivid_device_clock_acquire,
  .clock_set = rpivid_device_clock_set,
  .clock_restore = rpivid_device_clock_restore,
  .clock_recover_close = rpivid_device_clock_recover,
  .read_identity = rpivid_device_read_identity
};

int raspi4b_rpivid_device_initialize(
  struct raspi4b_rpivid_device_s *session)
{
  struct firmware_clock_s clock;
  int ret;

  if (session == NULL)
    {
      return -EINVAL;
    }
  if (session->device.identity != NULL || session->clock.identity != NULL)
    {
      return -EBUSY;
    }

  memset(session, 0, sizeof(*session));
  ret = raspi4b_rpivid_resources_discover(fdt_get(), fdt_get_size(),
                                          &session->resources);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_clock_firmware_provider(&clock);
  if (ret < 0)
    {
      return ret;
    }
  ret = firmware_clock_state_session_initialize(&session->clock, &clock,
                                                RASPI4B_RPIVID_CLOCK_ID);
  if (ret == 0)
    {
      ret = bcm2711_rpivid_device_initialize(&session->device,
                                             &g_rpivid_device_ops, session);
    }
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_rpivid_device_start(struct raspi4b_rpivid_device_s *session)
{
  return bcm2711_rpivid_device_start(session == NULL ? NULL :
                                      &session->device);
}

int raspi4b_rpivid_device_cycle_clock(
  struct raspi4b_rpivid_device_s *session)
{
  return bcm2711_rpivid_device_cycle_clock(session == NULL ? NULL :
                                            &session->device);
}

int raspi4b_rpivid_device_restore(struct raspi4b_rpivid_device_s *session)
{
  return bcm2711_rpivid_device_restore(session == NULL ? NULL :
                                       &session->device);
}

int raspi4b_rpivid_device_close(struct raspi4b_rpivid_device_s *session)
{
  int ret = bcm2711_rpivid_device_close(session == NULL ? NULL :
                                        &session->device);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_rpivid_device_recover_close(
  struct raspi4b_rpivid_device_s *session)
{
  int ret = bcm2711_rpivid_device_recover_close(session == NULL ? NULL :
                                                 &session->device);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_rpivid_device_selftest(
  struct raspi4b_rpivid_device_test_result_s *result)
{
  struct raspi4b_rpivid_device_test_result_s local;
  struct raspi4b_rpivid_device_s session;
  int cleanup = 0;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  memset(&local, 0, sizeof(local));
  memset(&session, 0, sizeof(session));

  ret = raspi4b_rpivid_device_initialize(&session);
  if (ret < 0)
    {
      return ret;
    }
  local.clocked_on = !session.device.clock_original_enabled;
  ret = raspi4b_rpivid_device_start(&session);
  if (ret == 0)
    {
      ret = raspi4b_rpivid_device_cycle_clock(&session);
    }
  if (ret == 0)
    {
      local.clock_cycled = true;
      local.identity = session.device.hardware;
      cleanup = raspi4b_rpivid_device_close(&session);
    }
  else
    {
      cleanup = raspi4b_rpivid_device_recover_close(&session);
    }
  local.recovery_error = cleanup;
  local.restored = cleanup == 0;
  if (ret == 0 && cleanup < 0)
    {
      ret = cleanup;
    }
  *result = local;
  return ret;
}
