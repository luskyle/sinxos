/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_display.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_dsi_display.h"
#include "raspi4b_dsi_panel_resources.h"

static bool display_valid(const struct raspi4b_dsi_display_s *display)
{
  return display != NULL && display->identity == display && display->ready;
}

static int display_fault(struct raspi4b_dsi_display_s *display, int error)
{
  display->fault = true;
  display->last_error = error;
  return error;
}

int raspi4b_dsi_display_initialize(
  struct raspi4b_dsi_display_s *display, const char *panel_compatible,
  enum bcm2711_dsi_format_e format,
  const struct bcm2711_dsi_panel_config_s *panel_config,
  const struct raspi4b_dsi_panel_gpio_config_s *gpio_config)
{
  struct raspi4b_dsi_panel_sideband_s sideband;
  struct raspi4b_dsi_panel_resources_s resources;
  int ret;

  if (display == NULL || panel_compatible == NULL || panel_config == NULL ||
      gpio_config == NULL)
    {
      return -EINVAL;
    }
  if (display->identity != NULL)
    {
      return -EBUSY;
    }
  memset(display, 0, sizeof(*display));
  ret = raspi4b_dsi_panel_resources_parse(
    fdt_get(), fdt_get_size(), panel_compatible, &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (!resources.present || !resources.active)
    {
      return -ENODEV;
    }
  display->resources = resources;

  ret = raspi4b_dsi_initialize(&display->dsi, resources.dsi_index, format);
  if (ret == 0)
    {
      ret = raspi4b_dsi_irq_initialize(&display->irq, &display->dsi);
    }
  if (ret == 0)
    {
      ret = raspi4b_dsi_panel_gpio_initialize(
        &display->gpio, &resources, gpio_config);
    }
  if (ret == 0)
    {
      ret = raspi4b_dsi_panel_gpio_sideband(&display->gpio, &sideband);
    }
  if (ret == 0)
    {
      ret = raspi4b_dsi_panel_bind(&display->panel, &display->dsi,
                                    &display->irq, panel_config, &sideband);
    }
  if (ret < 0)
    {
      memset(display, 0, sizeof(*display));
      return ret;
    }
  display->identity = display;
  display->ready = true;
  return 0;
}

int raspi4b_dsi_display_start(
  struct raspi4b_dsi_display_s *display,
  const struct raspi4b_dsi_clock_limits_s *limits, bool enable_irq)
{
  int ret;

  if (!display_valid(display))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (display->fault)
    {
      return -EUCLEAN;
    }
  if (display->panel_owned || display->gpio_owned)
    {
      return -EBUSY;
    }

  display->gpio_owned = true;
  ret = raspi4b_dsi_panel_gpio_acquire(&display->gpio);
  if (ret < 0)
    {
      return display_fault(display, ret);
    }
  display->panel_owned = true;
  ret = raspi4b_dsi_panel_start(&display->panel, limits, enable_irq);
  if (ret < 0)
    {
      return display_fault(display, ret);
    }
  display->fault = false;
  display->last_error = 0;
  return 0;
}

int raspi4b_dsi_display_stop(struct raspi4b_dsi_display_s *display)
{
  int ret;

  if (!display_valid(display))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (display->fault)
    {
      return -EUCLEAN;
    }
  if (!display->panel_owned && !display->gpio_owned)
    {
      return -EINVAL;
    }

  if (display->panel_owned)
    {
      ret = raspi4b_dsi_panel_stop(&display->panel);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->panel_owned = false;
    }
  if (display->gpio_owned)
    {
      ret = raspi4b_dsi_panel_gpio_restore(&display->gpio);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->gpio_owned = false;
    }
  display->fault = false;
  display->last_error = 0;
  return 0;
}

int raspi4b_dsi_display_close(struct raspi4b_dsi_display_s *display)
{
  int ret;

  if (!display_valid(display))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (display->fault)
    {
      return -EUCLEAN;
    }
  if (display->panel_owned || display->gpio_owned)
    {
      ret = raspi4b_dsi_display_stop(display);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = raspi4b_dsi_panel_close(&display->panel);
  if (ret == 0)
    {
      ret = raspi4b_dsi_panel_gpio_close(&display->gpio);
    }
  if (ret == 0)
    {
      ret = raspi4b_dsi_irq_close(&display->irq);
    }
  if (ret == 0)
    {
      ret = raspi4b_dsi_close(&display->dsi);
    }
  if (ret < 0)
    {
      return display_fault(display, ret);
    }
  memset(display, 0, sizeof(*display));
  return 0;
}

int raspi4b_dsi_display_recover_close(
  struct raspi4b_dsi_display_s *display)
{
  int ret;

  if (!display_valid(display))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (display->panel_owned)
    {
      ret = raspi4b_dsi_panel_recover_close(&display->panel);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->panel_owned = false;
    }
  if (display->gpio_owned)
    {
      ret = raspi4b_dsi_panel_gpio_recover_close(&display->gpio);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->gpio_owned = false;
    }
  memset(display, 0, sizeof(*display));
  return 0;
}
