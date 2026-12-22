/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_v3d_device.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "raspi4b_clock.h"
#include "raspi4b_pm.h"
#include "raspi4b_v3d_device.h"

static int v3d_device_power_state(void *context, bool *on, bool *exists)
{
  struct raspi4b_v3d_device_s *session = context;

  return raspi_firmware_power_get_state(session->power,
                                        RASPI4B_V3D_POWER_DOMAIN,
                                        on, exists);
}

static int v3d_device_power_set(void *context, bool on)
{
  struct raspi4b_v3d_device_s *session = context;
  bool result = !on;
  bool exists = false;
  int ret = raspi_firmware_power_set_state(session->power,
                                           RASPI4B_V3D_POWER_DOMAIN, on,
                                           &result, &exists);

  if (ret > 0)
    {
      return -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  return exists && result == on ? 0 : -EUCLEAN;
}

static int v3d_device_clock_state(void *context, bool *enabled)
{
  struct raspi4b_v3d_device_s *session = context;

  return firmware_clock_get_state(&session->clock,
                                  RASPI4B_V3D_CLOCK_ID, enabled);
}

static int v3d_device_clock_set(void *context, bool enabled)
{
  struct raspi4b_v3d_device_s *session = context;
  bool result = !enabled;
  int ret = firmware_clock_set_state(&session->clock,
                                     RASPI4B_V3D_CLOCK_ID, enabled,
                                     &result);

  if (ret > 0)
    {
      return -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  return result == enabled ? 0 : -EUCLEAN;
}

static int v3d_device_reset_open(void *context)
{
  struct raspi4b_v3d_device_s *session = context;

  return raspi4b_v3d_reset_initialize(&session->reset);
}

static int v3d_device_reset_execute(void *context)
{
  struct raspi4b_v3d_device_s *session = context;

  return raspi4b_v3d_reset_execute(&session->reset);
}

static int v3d_device_reset_close(void *context)
{
  struct raspi4b_v3d_device_s *session = context;

  return raspi4b_v3d_reset_close(&session->reset);
}

static int v3d_device_reset_recover(void *context)
{
  struct raspi4b_v3d_device_s *session = context;

  return raspi4b_v3d_reset_recover_close(&session->reset);
}

static int v3d_device_read_identity(
  void *context, struct bcm2711_v3d_identity_s *identity)
{
  struct raspi4b_v3d_device_s *session = context;
  int ret = raspi4b_v3d_probe_native(&session->probe);

  if (ret == 0)
    {
      *identity = session->probe.identity;
    }
  return ret;
}

static const struct bcm2711_v3d_device_ops_s g_v3d_device_ops =
{
  .power_state = v3d_device_power_state,
  .power_set = v3d_device_power_set,
  .clock_state = v3d_device_clock_state,
  .clock_set = v3d_device_clock_set,
  .reset_open = v3d_device_reset_open,
  .reset_execute = v3d_device_reset_execute,
  .reset_close = v3d_device_reset_close,
  .reset_recover_close = v3d_device_reset_recover,
  .read_identity = v3d_device_read_identity
};

int raspi4b_v3d_device_initialize(struct raspi4b_v3d_device_s *session)
{
  struct raspi4b_v3d_resources_s resources;
  struct raspi_firmware_power_s *power;
  struct firmware_clock_s clock;
  int ret;

  if (session == NULL)
    {
      return -EINVAL;
    }
  if (session->device.identity != NULL ||
      session->reset.controller.identity != NULL)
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
  ret = bcm2711_v3d_device_initialize(&session->device,
                                      &g_v3d_device_ops, session);
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_device_start(struct raspi4b_v3d_device_s *session)
{
  return bcm2711_v3d_device_start(session == NULL ? NULL :
                                  &session->device);
}

int raspi4b_v3d_device_restore(struct raspi4b_v3d_device_s *session)
{
  return bcm2711_v3d_device_restore(session == NULL ? NULL :
                                    &session->device);
}

int raspi4b_v3d_device_close(struct raspi4b_v3d_device_s *session)
{
  int ret = bcm2711_v3d_device_close(session == NULL ? NULL :
                                     &session->device);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_device_recover_close(struct raspi4b_v3d_device_s *session)
{
  int ret = bcm2711_v3d_device_recover_close(session == NULL ? NULL :
                                             &session->device);

  if (ret == 0 && session != NULL)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_v3d_device_selftest(
  struct raspi4b_v3d_device_test_result_s *result)
{
  struct raspi4b_v3d_device_test_result_s local;
  struct raspi4b_v3d_device_s session;
  int cleanup = 0;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }
  memset(result, 0, sizeof(*result));
  memset(&local, 0, sizeof(local));
  memset(&session, 0, sizeof(session));

  ret = raspi4b_v3d_device_initialize(&session);
  if (ret < 0)
    {
      return ret;
    }
  local.powered_on = !session.device.power_original_on;
  local.clocked_on = !session.device.clock_original_enabled;
  ret = raspi4b_v3d_device_start(&session);
  if (ret == 0)
    {
      local.identity = session.device.hardware;
      cleanup = raspi4b_v3d_device_close(&session);
    }
  else
    {
      cleanup = raspi4b_v3d_device_recover_close(&session);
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
