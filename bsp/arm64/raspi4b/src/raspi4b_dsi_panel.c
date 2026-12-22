/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_panel.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_dsi_panel.h"

static bool dsi_panel_base_valid(const struct raspi4b_dsi_panel_s *binding)
{
  return binding != NULL && binding->identity == binding && binding->ready &&
         binding->dsi != NULL && binding->dsi->identity == binding->dsi &&
         binding->dsi->ready;
}

static bool dsi_panel_valid(const struct raspi4b_dsi_panel_s *binding)
{
  return dsi_panel_base_valid(binding) && binding->irq != NULL &&
         binding->irq->irq.identity == &binding->irq->irq &&
         binding->irq->irq.ready;
}

static int dsi_panel_fault(struct raspi4b_dsi_panel_s *binding, int error)
{
  binding->fault = true;
  binding->last_error = error;
  return error;
}

static int sideband_reset(void *context, bool asserted)
{
  struct raspi4b_dsi_panel_s *binding = context;

  return binding->sideband.reset == NULL ? -ENOSYS :
         binding->sideband.reset(binding->sideband.context, asserted);
}

static int sideband_supply(void *context, bool on)
{
  struct raspi4b_dsi_panel_s *binding = context;

  return binding->sideband.supply == NULL ? -ENOSYS :
         binding->sideband.supply(binding->sideband.context, on);
}

static int sideband_backlight(void *context, bool on)
{
  struct raspi4b_dsi_panel_s *binding = context;

  return binding->sideband.backlight == NULL ? -ENOSYS :
         binding->sideband.backlight(binding->sideband.context, on);
}

static int board_dcs_write(void *context, uint8_t channel, bool low_power,
                           uint8_t command, const uint8_t *parameters,
                           size_t length)
{
  struct raspi4b_dsi_panel_s *binding = context;

  return raspi4b_dsi_dcs_write(binding->dsi, channel, low_power, command,
                                parameters, length);
}

static int board_delay(void *context, unsigned int microseconds)
{
  (void)context;
  if (microseconds == 0u)
    {
      return -EINVAL;
    }
  if (microseconds >= 1000u)
    {
      up_mdelay(microseconds / 1000u);
      microseconds %= 1000u;
    }
  if (microseconds != 0u)
    {
      up_udelay(microseconds);
    }
  return 0;
}

int raspi4b_dsi_panel_bind(
  struct raspi4b_dsi_panel_s *binding, struct raspi4b_dsi_s *dsi,
  struct raspi4b_dsi_irq_s *irq,
  const struct bcm2711_dsi_panel_config_s *config,
  const struct raspi4b_dsi_panel_sideband_s *sideband)
{
  struct bcm2711_dsi_panel_ops_s ops;
  struct raspi4b_dsi_panel_s local;
  int ret;

  if (binding == NULL || dsi == NULL || dsi->identity != dsi || !dsi->ready ||
      dsi->native.identity != &dsi->native || !dsi->native.ready ||
      dsi->native.controller.identity != &dsi->native.controller ||
      !dsi->native.controller.ready || irq == NULL ||
      irq->irq.identity != &irq->irq || !irq->irq.ready ||
      irq->irq.dsi != &dsi->native.controller || config == NULL ||
      sideband == NULL || dsi->native.controller.active ||
      dsi->native.controller.interrupt_owner != NULL ||
      irq->irq.attached || irq->irq.active)
    {
      return -EINVAL;
    }
  if (binding->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  memset(&ops, 0, sizeof(ops));
  ops.dcs_write = board_dcs_write;
  ops.delay_us = board_delay;
  ops.context = binding;
  local.sideband = *sideband;
  if (sideband->reset != NULL)
    {
      ops.reset = sideband_reset;
    }
  if (sideband->supply != NULL)
    {
      ops.supply = sideband_supply;
    }
  if (sideband->backlight != NULL)
    {
      ops.backlight = sideband_backlight;
    }
  ret = bcm2711_dsi_panel_initialize(&local.panel, &ops, config);
  if (ret < 0)
    {
      return ret;
    }
  local.dsi = dsi;
  local.irq = irq;
  local.identity = binding;
  local.ready = true;
  *binding = local;
  binding->panel.identity = &binding->panel;
  return 0;
}

int raspi4b_dsi_panel_start(
  struct raspi4b_dsi_panel_s *binding,
  const struct raspi4b_dsi_clock_limits_s *limits, bool enable_irq)
{
  int ret;

  if (!dsi_panel_valid(binding))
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
  if (binding->irq_touched || binding->panel_touched ||
      binding->video_touched || binding->panel.started ||
      binding->dsi->native.controller.active)
    {
      return -EBUSY;
    }

  binding->video_touched = true;
  ret = raspi4b_dsi_start(binding->dsi, limits, true);
  if (ret < 0)
    {
      return dsi_panel_fault(binding, ret);
    }
  binding->panel_touched = true;
  ret = bcm2711_dsi_panel_start(&binding->panel);
  if (ret < 0)
    {
      return dsi_panel_fault(binding, ret);
    }
  if (enable_irq)
    {
      binding->irq_touched = true;
      ret = raspi4b_dsi_irq_start(binding->irq);
      if (ret < 0)
        {
          return dsi_panel_fault(binding, ret);
        }
    }
  binding->fault = false;
  binding->last_error = 0;
  return 0;
}

int raspi4b_dsi_panel_stop(struct raspi4b_dsi_panel_s *binding)
{
  int ret;

  if (!dsi_panel_valid(binding))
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
  if (!binding->irq_touched && !binding->panel_touched &&
      !binding->video_touched)
    {
      return -EINVAL;
    }

  if (binding->irq_touched)
    {
      ret = raspi4b_dsi_irq_stop(binding->irq);
      if (ret < 0)
        {
          return dsi_panel_fault(binding, ret);
        }
      binding->irq_touched = false;
    }
  if (binding->panel_touched)
    {
      ret = bcm2711_dsi_panel_stop(&binding->panel);
      if (ret < 0)
        {
          return dsi_panel_fault(binding, ret);
        }
      binding->panel_touched = false;
    }
  if (binding->video_touched)
    {
      ret = raspi4b_dsi_stop(binding->dsi);
      if (ret < 0)
        {
          return dsi_panel_fault(binding, ret);
        }
      binding->video_touched = false;
    }
  binding->fault = false;
  binding->last_error = 0;
  return 0;
}

int raspi4b_dsi_panel_close(struct raspi4b_dsi_panel_s *binding)
{
  int ret;

  if (!dsi_panel_valid(binding))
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
  if (binding->irq_touched || binding->panel_touched ||
      binding->video_touched)
    {
      ret = raspi4b_dsi_panel_stop(binding);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = bcm2711_dsi_panel_close(&binding->panel);
  if (ret < 0)
    {
      return dsi_panel_fault(binding, ret);
    }
  memset(binding, 0, sizeof(*binding));
  return 0;
}

int raspi4b_dsi_panel_recover_close(
  struct raspi4b_dsi_panel_s *binding)
{
  int ret;

  if (!dsi_panel_base_valid(binding))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }

  if (binding->irq_touched)
    {
      ret = raspi4b_dsi_irq_recover_close(binding->irq);
      if (ret < 0)
        {
          return dsi_panel_fault(binding, ret);
        }
      binding->irq_touched = false;
    }
  if (binding->panel_touched)
    {
      ret = bcm2711_dsi_panel_recover_close(&binding->panel);
      if (ret < 0)
        {
          return dsi_panel_fault(binding, ret);
        }
      binding->panel_touched = false;
    }
  if (binding->video_touched)
    {
      ret = raspi4b_dsi_recover_close(binding->dsi);
      if (ret < 0)
        {
          return dsi_panel_fault(binding, ret);
        }
      binding->video_touched = false;
    }
  memset(binding, 0, sizeof(*binding));
  return 0;
}
