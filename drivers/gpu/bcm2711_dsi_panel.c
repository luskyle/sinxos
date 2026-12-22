/****************************************************************************
 * drivers/gpu/bcm2711_dsi_panel.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_dsi_panel.h"

static bool panel_valid(const struct bcm2711_dsi_panel_s *panel)
{
  return panel != NULL && panel->identity == panel && panel->ready;
}

static int panel_error(struct bcm2711_dsi_panel_s *panel, int error)
{
  panel->last_error = error;
  panel->fault = true;
  return error;
}

static int panel_normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int panel_delay(struct bcm2711_dsi_panel_s *panel,
                       unsigned int microseconds)
{
  int ret;

  if (microseconds == 0u)
    {
      return 0;
    }
  ret = panel_normal(panel->ops.delay_us(panel->ops.context, microseconds));
  return ret < 0 ? ret : 0;
}

static int panel_sequence_validate(
  const struct bcm2711_dsi_panel_command_s *commands, size_t count,
  uint32_t *total_delay_us)
{
  uint64_t total = 0u;
  size_t index;

  if (count > BCM2711_DSI_PANEL_MAX_COMMANDS ||
      (count != 0u && commands == NULL))
    {
      return -EINVAL;
    }
  for (index = 0; index < count; index++)
    {
      const struct bcm2711_dsi_panel_command_s *command = &commands[index];

      if (command->length > BCM2711_DSI_DCS_MAX_PARAMETERS ||
          (command->length != 0u && command->parameters == NULL) ||
          command->delay_after_us >
            BCM2711_DSI_PANEL_MAX_COMMAND_DELAY_US)
        {
          return -EINVAL;
        }
      total += command->delay_after_us;
      if (total > BCM2711_DSI_PANEL_MAX_TOTAL_DELAY_US)
        {
          return -EINVAL;
        }
    }
  *total_delay_us = (uint32_t)total;
  return 0;
}

int bcm2711_dsi_panel_initialize(
  struct bcm2711_dsi_panel_s *panel,
  const struct bcm2711_dsi_panel_ops_s *ops,
  const struct bcm2711_dsi_panel_config_s *config)
{
  uint64_t lifecycle_delay;
  uint32_t init_delay;
  uint32_t off_delay;
  int ret;

  if (panel == NULL || ops == NULL || config == NULL ||
      ops->dcs_write == NULL || ops->delay_us == NULL ||
      config->channel > 3u)
    {
      return -EINVAL;
    }
  if (panel->identity != NULL)
    {
      return -EBUSY;
    }
  if ((ops->supply == NULL && config->supply_settle_us != 0u) ||
      (ops->reset == NULL &&
       (config->reset_assert_us != 0u || config->reset_release_us != 0u)) ||
      config->supply_settle_us > BCM2711_DSI_PANEL_MAX_TOTAL_DELAY_US ||
      config->reset_assert_us > BCM2711_DSI_PANEL_MAX_TOTAL_DELAY_US ||
      config->reset_release_us > BCM2711_DSI_PANEL_MAX_TOTAL_DELAY_US)
    {
      return -EINVAL;
    }
  ret = panel_sequence_validate(config->init, config->init_count,
                                &init_delay);
  if (ret < 0)
    {
      return ret;
    }
  ret = panel_sequence_validate(config->off, config->off_count, &off_delay);
  if (ret < 0)
    {
      return ret;
    }
  lifecycle_delay = init_delay;
  if (ops->supply != NULL)
    {
      lifecycle_delay += config->supply_settle_us;
    }
  if (ops->reset != NULL)
    {
      lifecycle_delay += config->reset_assert_us;
      lifecycle_delay += config->reset_release_us;
      lifecycle_delay += config->reset_assert_us;
    }
  if (lifecycle_delay > BCM2711_DSI_PANEL_MAX_TOTAL_DELAY_US ||
      off_delay + (ops->reset == NULL ? 0u : config->reset_assert_us) >
        BCM2711_DSI_PANEL_MAX_TOTAL_DELAY_US)
    {
      return -EINVAL;
    }

  memset(panel, 0, sizeof(*panel));
  panel->ops = *ops;
  panel->config = *config;
  panel->identity = panel;
  panel->ready = true;
  return 0;
}

static int panel_send_sequence(struct bcm2711_dsi_panel_s *panel,
                               const struct bcm2711_dsi_panel_command_s *commands,
                               size_t count)
{
  size_t index;

  for (index = 0; index < count; index++)
    {
      const struct bcm2711_dsi_panel_command_s *command = &commands[index];
      int ret;

      ret = panel_normal(panel->ops.dcs_write(
        panel->ops.context, panel->config.channel,
        panel->config.low_power, command->command, command->parameters,
        command->length));
      if (ret < 0)
        {
          return ret;
        }
      ret = panel_delay(panel, command->delay_after_us);
      if (ret < 0)
        {
          return ret;
        }
    }
  return 0;
}

int bcm2711_dsi_panel_start(struct bcm2711_dsi_panel_s *panel)
{
  int ret;

  if (!panel_valid(panel))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (panel->fault)
    {
      return -EUCLEAN;
    }
  if (panel->started || panel->supply_touched || panel->reset_touched ||
      panel->backlight_touched)
    {
      return -EBUSY;
    }

  panel->fault = true;
  panel->last_error = 0;
  if (panel->ops.supply != NULL)
    {
      panel->supply_touched = true;
      ret = panel_normal(panel->ops.supply(panel->ops.context, true));
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
      ret = panel_delay(panel, panel->config.supply_settle_us);
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
    }
  if (panel->ops.reset != NULL)
    {
      panel->reset_touched = true;
      ret = panel_normal(panel->ops.reset(panel->ops.context, true));
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
      ret = panel_delay(panel, panel->config.reset_assert_us);
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
      ret = panel_normal(panel->ops.reset(panel->ops.context, false));
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
      ret = panel_delay(panel, panel->config.reset_release_us);
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
    }

  ret = panel_send_sequence(panel, panel->config.init,
                            panel->config.init_count);
  if (ret < 0)
    {
      return panel_error(panel, ret);
    }
  if (panel->ops.backlight != NULL)
    {
      panel->backlight_touched = true;
      ret = panel_normal(panel->ops.backlight(panel->ops.context, true));
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
    }
  panel->started = true;
  panel->fault = false;
  panel->last_error = 0;
  return 0;
}

int bcm2711_dsi_panel_stop(struct bcm2711_dsi_panel_s *panel)
{
  int ret;

  if (!panel_valid(panel))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (panel->fault)
    {
      return -EUCLEAN;
    }
  if (!panel->started)
    {
      return -EINVAL;
    }

  if (panel->backlight_touched)
    {
      ret = panel_normal(panel->ops.backlight(panel->ops.context, false));
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
      panel->backlight_touched = false;
    }
  ret = panel_send_sequence(panel, panel->config.off,
                            panel->config.off_count);
  if (ret < 0)
    {
      return panel_error(panel, ret);
    }
  if (panel->ops.reset != NULL && panel->reset_touched)
    {
      ret = panel_normal(panel->ops.reset(panel->ops.context, true));
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
      ret = panel_delay(panel, panel->config.reset_assert_us);
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
      panel->reset_touched = false;
    }
  if (panel->ops.supply != NULL && panel->supply_touched)
    {
      ret = panel_normal(panel->ops.supply(panel->ops.context, false));
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
      panel->supply_touched = false;
    }
  panel->reset_touched = false;
  panel->started = false;
  panel->fault = false;
  panel->last_error = 0;
  return 0;
}

int bcm2711_dsi_panel_close(struct bcm2711_dsi_panel_s *panel)
{
  int ret;

  if (!panel_valid(panel))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (panel->fault)
    {
      return -EUCLEAN;
    }
  if (panel->started)
    {
      ret = bcm2711_dsi_panel_stop(panel);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (panel->supply_touched || panel->reset_touched ||
      panel->backlight_touched)
    {
      return panel_error(panel, -EUCLEAN);
    }
  memset(panel, 0, sizeof(*panel));
  return 0;
}

int bcm2711_dsi_panel_recover_close(struct bcm2711_dsi_panel_s *panel)
{
  int ret;

  if (!panel_valid(panel))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }

  if (panel->backlight_touched)
    {
      ret = panel_normal(panel->ops.backlight(panel->ops.context, false));
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
      panel->backlight_touched = false;
    }
  if (panel->reset_touched && panel->ops.reset != NULL)
    {
      ret = panel_normal(panel->ops.reset(panel->ops.context, true));
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
      ret = panel_delay(panel, panel->config.reset_assert_us);
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
      panel->reset_touched = false;
    }
  if (panel->supply_touched)
    {
      ret = panel_normal(panel->ops.supply(panel->ops.context, false));
      if (ret < 0)
        {
          return panel_error(panel, ret);
        }
      panel->supply_touched = false;
    }
  memset(panel, 0, sizeof(*panel));
  return 0;
}
