/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_clock.h"
#include "raspi4b_dsi.h"
#include "raspi4b_pm.h"

static bool dsi_valid(const struct raspi4b_dsi_s *session)
{
  return session != NULL && session->identity == session && session->ready;
}

static bool dsi_limits_valid(const struct raspi4b_dsi_clock_limits_s *limits)
{
  return limits != NULL && limits->phy_minimum_hz != 0u &&
         limits->phy_minimum_hz <= limits->phy_maximum_hz &&
         limits->escape_minimum_hz != 0u &&
         limits->escape_minimum_hz <= limits->escape_maximum_hz;
}

static int dsi_fault(struct raspi4b_dsi_s *session, int error)
{
  session->fault = true;
  return error;
}

int raspi4b_dsi_bind(
  struct raspi4b_dsi_s *session,
  const struct raspi4b_csi_dsi_resources_s *resources,
  unsigned int dsi_index, enum bcm2711_dsi_format_e format,
  struct raspi_firmware_power_s *power,
  struct bcm2711_cprman_s *cprman)
{
  const struct raspi4b_dsi_resources_s *dsi;
  int ret;

  if (session == NULL || resources == NULL || dsi_index >= 2u ||
      power == NULL || cprman == NULL)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  dsi = &resources->dsi[dsi_index];
  memset(session, 0, sizeof(*session));
  ret = raspi4b_dsi_native_initialize(&session->native, resources, dsi_index,
                                      format);
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
      return ret;
    }

  session->power = power;
  session->cprman = cprman;
  session->dsi_index = dsi_index;
  session->irq = dsi->irq;
  session->power_domain = dsi->power_domain;
  session->phy_clock_id = dsi->phy_clock;
  session->escape_clock_id = dsi->escape_clock;
  session->pixel_clock_id = dsi->pixel_clock;
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi4b_dsi_initialize(struct raspi4b_dsi_s *session,
                           unsigned int dsi_index,
                           enum bcm2711_dsi_format_e format)
{
  struct raspi4b_csi_dsi_resources_s resources;
  struct bcm2711_cprman_s *cprman;
  struct raspi_firmware_power_s *power;
  int ret;

  if (session == NULL)
    {
      return -EINVAL;
    }
  ret = raspi4b_csi_dsi_resources_parse(fdt_get(), fdt_get_size(),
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
  ret = raspi4b_clock_cprman(&cprman);
  if (ret < 0)
    {
      return ret;
    }
  return raspi4b_dsi_bind(session, &resources, dsi_index, format, power,
                          cprman);
}

int raspi4b_dsi_start(struct raspi4b_dsi_s *session,
                      const struct raspi4b_dsi_clock_limits_s *limits,
                      bool enable_video)
{
  uint32_t mask;
  uint32_t phy_hz;
  uint32_t escape_hz;
  uint32_t pixel_hz;
  int ret;

  if (!dsi_valid(session))
    {
      return -ENODEV;
    }
  if (!dsi_limits_valid(limits))
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->native.controller.fault)
    {
      return -EUCLEAN;
    }
  if (session->power_initialized || session->clock_initialized ||
      session->video_enabled || session->native.controller.active)
    {
      return -EBUSY;
    }

  mask = UINT32_C(1) << session->power_domain;
  ret = raspi_firmware_power_session_initialize(
    &session->power_session, session->power, mask, session->power_domain);
  if (ret < 0)
    {
      return dsi_fault(session, ret);
    }
  session->power_initialized = true;

  ret = bcm2711_cprman_initialize_dsi_clock(
    &session->dsi_clock, session->cprman, session->dsi_index);
  if (ret < 0)
    {
      return dsi_fault(session, ret);
    }
  session->clock_initialized = true;

  ret = raspi_firmware_power_session_set(&session->power_session, true);
  if (ret < 0)
    {
      return dsi_fault(session, ret);
    }

  ret = bcm2711_cprman_acquire_dsi_clocks(
    &session->dsi_clock,
    limits->phy_minimum_hz, limits->phy_maximum_hz,
    limits->escape_minimum_hz, limits->escape_maximum_hz,
    &phy_hz, &escape_hz, &pixel_hz);
  if (ret < 0)
    {
      if (session->dsi_clock.leased ||
          session->cprman->reservation == &session->dsi_clock)
        {
          session->clocks_acquired = true;
        }
      return dsi_fault(session, ret);
    }
  session->clocks_acquired = true;
  session->phy_clock_hz = phy_hz;
  session->escape_clock_hz = escape_hz;
  session->pixel_clock_hz = pixel_hz;

  ret = bcm2711_dsi_identify(&session->native.controller);
  if (ret < 0)
    {
      return dsi_fault(session, ret);
    }

  if (enable_video)
    {
      ret = bcm2711_dsi_start(&session->native.controller,
                              session->phy_clock_hz);
      if (ret < 0)
        {
          return dsi_fault(session, ret);
        }
      if (!session->native.controller.active)
        {
          return dsi_fault(session, -EUCLEAN);
        }
      session->video_enabled = true;
    }
  return 0;
}

static int dsi_dcs_result(struct raspi4b_dsi_s *session, int ret)
{
  if (session->native.controller.fault)
    {
      session->fault = true;
    }
  return ret;
}

int raspi4b_dsi_dcs_write(struct raspi4b_dsi_s *session, uint8_t channel,
                          bool low_power, uint8_t command,
                          const uint8_t *parameters, size_t length)
{
  int ret;

  if (!dsi_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->native.controller.fault)
    {
      return -EUCLEAN;
    }
  if (!session->video_enabled || !session->native.controller.active)
    {
      return -ENODEV;
    }
  ret = bcm2711_dsi_dcs_write(&session->native.controller, channel,
                              low_power, command, parameters, length);
  return dsi_dcs_result(session, ret);
}

int raspi4b_dsi_dcs_read(struct raspi4b_dsi_s *session, uint8_t channel,
                         bool low_power, uint8_t command, uint8_t *data,
                         size_t length)
{
  int ret;

  if (!dsi_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->native.controller.fault)
    {
      return -EUCLEAN;
    }
  if (!session->video_enabled || !session->native.controller.active)
    {
      return -ENODEV;
    }
  ret = bcm2711_dsi_dcs_read(&session->native.controller, channel,
                             low_power, command, data, length);
  return dsi_dcs_result(session, ret);
}

int raspi4b_dsi_stop(struct raspi4b_dsi_s *session)
{
  int ret;

  if (!dsi_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->native.controller.fault)
    {
      return -EUCLEAN;
    }
  if (!session->power_initialized && !session->clock_initialized &&
      !session->video_enabled)
    {
      return -EINVAL;
    }
  if (session->video_enabled != session->native.controller.active)
    {
      return dsi_fault(session, -EUCLEAN);
    }

  if (session->video_enabled)
    {
      ret = bcm2711_dsi_stop(&session->native.controller);
      if (ret < 0)
        {
          return dsi_fault(session, ret);
        }
      session->video_enabled = false;
    }

  if (session->clock_initialized)
    {
      if (session->clocks_acquired)
        {
          ret = bcm2711_cprman_release_dsi_clock(&session->dsi_clock);
          if (ret < 0)
            {
              return dsi_fault(session, ret);
            }
          session->clocks_acquired = false;
          session->phy_clock_hz = 0u;
          session->escape_clock_hz = 0u;
          session->pixel_clock_hz = 0u;
        }
      memset(&session->dsi_clock, 0, sizeof(session->dsi_clock));
      session->clock_initialized = false;
    }

  if (session->power_initialized)
    {
      ret = raspi_firmware_power_session_close(&session->power_session);
      if (ret < 0)
        {
          return dsi_fault(session, ret);
        }
      session->power_initialized = false;
    }
  return 0;
}

int raspi4b_dsi_close(struct raspi4b_dsi_s *session)
{
  int ret;

  if (!dsi_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->native.controller.fault)
    {
      return -EUCLEAN;
    }

  if (session->power_initialized || session->clock_initialized ||
      session->video_enabled || session->native.controller.active)
    {
      ret = raspi4b_dsi_stop(session);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = bcm2711_dsi_uninitialize(&session->native.controller);
  if (ret < 0)
    {
      return dsi_fault(session, ret);
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi4b_dsi_recover_close(struct raspi4b_dsi_s *session)
{
  int ret;

  if (!dsi_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }

  if (session->video_enabled || session->native.controller.active ||
      session->native.controller.fault)
    {
      ret = bcm2711_dsi_recover_close(&session->native.controller);
      if (ret < 0)
        {
          return dsi_fault(session, ret);
        }
      session->video_enabled = false;
    }

  if (session->clock_initialized)
    {
      if (session->clocks_acquired)
        {
          ret = bcm2711_cprman_release_dsi_clock(&session->dsi_clock);
          if (ret < 0)
            {
              return dsi_fault(session, ret);
            }
        }
      memset(&session->dsi_clock, 0, sizeof(session->dsi_clock));
      session->clocks_acquired = false;
      session->clock_initialized = false;
      session->phy_clock_hz = 0u;
      session->escape_clock_hz = 0u;
      session->pixel_clock_hz = 0u;
    }

  if (session->power_initialized)
    {
      ret = raspi_firmware_power_session_recover_close(
        &session->power_session);
      if (ret < 0)
        {
          return dsi_fault(session, ret);
        }
      session->power_initialized = false;
    }

  if (session->native.controller.identity != NULL)
    {
      if (session->native.controller.fault ||
          session->native.controller.active)
        {
          return dsi_fault(session, -EUCLEAN);
        }
      ret = bcm2711_dsi_uninitialize(&session->native.controller);
      if (ret < 0)
        {
          return dsi_fault(session, ret);
        }
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
