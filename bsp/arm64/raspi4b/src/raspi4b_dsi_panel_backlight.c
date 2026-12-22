/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_panel_backlight.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_dsi_panel_backlight.h"

static bool backlight_valid(
  const struct raspi4b_dsi_panel_backlight_s *binding)
{
  return binding != NULL && binding->identity == binding && binding->ready;
}

static int backlight_fault(
  struct raspi4b_dsi_panel_backlight_s *binding, int error)
{
  binding->fault = true;
  binding->last_error = error;
  return error;
}

int raspi4b_dsi_panel_backlight_initialize(
  struct raspi4b_dsi_panel_backlight_s *binding,
  const struct raspi4b_dsi_panel_resources_s *resources,
  uint32_t max_clock_hz)
{
  if (binding == NULL || resources == NULL || max_clock_hz == 0u ||
      !resources->present || !resources->active ||
      resources->backlight_node <= 0 ||
      resources->backlight_pwm_index >= 2u ||
      resources->backlight_channel >= BCM2711_PWM_CHANNELS ||
      resources->backlight_period_ns == 0u)
    {
      return -EINVAL;
    }
  if (binding->identity != NULL)
    {
      return -EBUSY;
    }
  memset(binding, 0, sizeof(*binding));
  binding->backlight_node = resources->backlight_node;
  binding->pwm_index = resources->backlight_pwm_index;
  binding->channel = resources->backlight_channel;
  binding->period_ns = resources->backlight_period_ns;
  binding->max_clock_hz = max_clock_hz;
  binding->inverted = resources->backlight_inverted;
  binding->identity = binding;
  binding->ready = true;
  return 0;
}

int raspi4b_dsi_panel_backlight_acquire(
  struct raspi4b_dsi_panel_backlight_s *binding)
{
  struct raspi4b_pwm_session_status_s status;
  uint64_t product;
  uint64_t cycles;
  int ret;

  if (!backlight_valid(binding))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (binding->fault)
    {
      return -EUCLEAN;
    }
  if (binding->active)
    {
      return -EBUSY;
    }

  ret = raspi4b_pwm_session_open(&binding->pwm, binding->pwm_index,
                                 binding->max_clock_hz);
  if (ret < 0)
    {
      if (binding->pwm.identity != NULL)
        {
          binding->active = true;
          binding->fault = true;
          binding->last_error = ret;
        }
      return ret;
    }
  binding->active = true;
  ret = raspi4b_pwm_session_status(&binding->pwm, &status);
  if (ret < 0 || !status.open || status.parent_hz == 0u)
    {
      return backlight_fault(binding, ret < 0 ? ret : -ENODATA);
    }
  product = (uint64_t)status.parent_hz * binding->period_ns;
  cycles = (product + UINT64_C(500000000)) / UINT64_C(1000000000);
  if (cycles < 2u || cycles > UINT32_MAX)
    {
      return backlight_fault(binding, -ERANGE);
    }
  binding->range = (uint32_t)cycles;
  binding->fault = false;
  binding->last_error = 0;
  return 0;
}

int raspi4b_dsi_panel_backlight_set(
  struct raspi4b_dsi_panel_backlight_s *binding, bool on)
{
  uint32_t duty;
  int ret;

  if (!backlight_valid(binding))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (binding->fault)
    {
      return -EUCLEAN;
    }
  if (!binding->active || binding->range < 2u)
    {
      return -ENODATA;
    }
  duty = on ? binding->range : 0u;
  ret = raspi4b_pwm_session_apply(
    &binding->pwm, binding->channel, binding->range, duty,
    binding->inverted, false, true);
  if (ret < 0)
    {
      return backlight_fault(binding, ret);
    }
  binding->last_error = 0;
  return 0;
}

static int sideband_backlight(void *context, bool on)
{
  return raspi4b_dsi_panel_backlight_set(context, on);
}

int raspi4b_dsi_panel_backlight_sideband(
  struct raspi4b_dsi_panel_backlight_s *binding,
  struct raspi4b_dsi_panel_sideband_s *sideband)
{
  if (!backlight_valid(binding) || sideband == NULL)
    {
      return binding == NULL ? -EINVAL : -ENODEV;
    }
  memset(sideband, 0, sizeof(*sideband));
  sideband->backlight = sideband_backlight;
  sideband->context = binding;
  return 0;
}

int raspi4b_dsi_panel_backlight_restore(
  struct raspi4b_dsi_panel_backlight_s *binding)
{
  int ret;

  if (!backlight_valid(binding))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (binding->fault)
    {
      return -EUCLEAN;
    }
  if (!binding->active)
    {
      return -EINVAL;
    }
  ret = raspi4b_pwm_session_restore(&binding->pwm);
  if (ret < 0)
    {
      return backlight_fault(binding, ret);
    }
  binding->last_error = 0;
  return 0;
}

int raspi4b_dsi_panel_backlight_release(
  struct raspi4b_dsi_panel_backlight_s *binding)
{
  int ret;

  if (!backlight_valid(binding))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (binding->fault)
    {
      return -EUCLEAN;
    }
  if (!binding->active)
    {
      return -EINVAL;
    }
  ret = raspi4b_pwm_session_close(&binding->pwm);
  if (ret < 0)
    {
      return backlight_fault(binding, ret);
    }
  binding->active = false;
  binding->last_error = 0;
  return 0;
}

int raspi4b_dsi_panel_backlight_close(
  struct raspi4b_dsi_panel_backlight_s *binding)
{
  int ret;

  if (!backlight_valid(binding))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (binding->fault)
    {
      return -EUCLEAN;
    }
  if (binding->active)
    {
      ret = raspi4b_dsi_panel_backlight_release(binding);
      if (ret < 0)
        {
          return ret;
        }
    }
  memset(binding, 0, sizeof(*binding));
  return 0;
}

int raspi4b_dsi_panel_backlight_recover_close(
  struct raspi4b_dsi_panel_backlight_s *binding)
{
  struct raspi4b_pwm_session_status_s status;
  int ret;

  if (!backlight_valid(binding))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (binding->active)
    {
      ret = raspi4b_pwm_session_status(&binding->pwm, &status);
      if (ret < 0)
        {
          return backlight_fault(binding, ret);
        }
      ret = status.fault ?
            raspi4b_pwm_session_recover_close(&binding->pwm) :
            raspi4b_pwm_session_close(&binding->pwm);
      if (ret < 0)
        {
          return backlight_fault(binding, ret);
        }
      binding->active = false;
    }
  memset(binding, 0, sizeof(*binding));
  return 0;
}
