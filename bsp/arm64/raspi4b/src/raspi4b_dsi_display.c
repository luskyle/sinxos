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

static int display_reset(void *context, bool asserted)
{
  struct raspi4b_dsi_display_s *display = context;

  return raspi4b_dsi_panel_gpio_set_reset(&display->gpio, asserted);
}

static int display_enable(void *context, bool on)
{
  struct raspi4b_dsi_display_s *display = context;

  return raspi4b_dsi_panel_gpio_set_enable(&display->gpio, on);
}

static int display_backlight(void *context, bool on)
{
  struct raspi4b_dsi_display_s *display = context;

  return raspi4b_dsi_panel_backlight_set(&display->backlight, on);
}

int raspi4b_dsi_display_initialize(
  struct raspi4b_dsi_display_s *display, const char *panel_compatible,
  enum bcm2711_dsi_format_e format,
  const struct bcm2711_dsi_panel_config_s *panel_config,
  const struct raspi4b_dsi_panel_gpio_config_s *gpio_config,
  uint32_t backlight_max_clock_hz)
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
      memset(&sideband, 0, sizeof(sideband));
      sideband.context = display;
      if (resources.reset.present)
        {
          sideband.reset = display_reset;
        }
      if (resources.enable.present)
        {
          sideband.supply = display_enable;
        }
      if (resources.backlight_node > 0)
        {
          if (backlight_max_clock_hz == 0u)
            {
              ret = -EINVAL;
            }
          else
            {
              ret = raspi4b_dsi_panel_backlight_initialize(
                &display->backlight, &resources, backlight_max_clock_hz);
              if (ret == 0)
                {
                  sideband.backlight = display_backlight;
                }
            }
        }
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
  if (display->panel_owned || display->gpio_owned ||
      display->backlight_owned)
    {
      return -EBUSY;
    }

  display->gpio_owned = true;
  ret = raspi4b_dsi_panel_gpio_acquire(&display->gpio);
  if (ret < 0)
    {
      return display_fault(display, ret);
    }
  if (display->backlight.ready)
    {
      display->backlight_owned = true;
      ret = raspi4b_dsi_panel_backlight_acquire(&display->backlight);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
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
  if (!display->panel_owned && !display->backlight_owned &&
      !display->gpio_owned)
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
  if (display->backlight_owned)
    {
      ret = raspi4b_dsi_panel_backlight_release(&display->backlight);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->backlight_owned = false;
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
  if (display->panel_owned || display->backlight_owned ||
      display->gpio_owned)
    {
      ret = raspi4b_dsi_display_stop(display);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = raspi4b_dsi_panel_close(&display->panel);
  if (ret == 0 && display->backlight.ready)
    {
      ret = raspi4b_dsi_panel_backlight_close(&display->backlight);
    }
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
  if (display->backlight_owned)
    {
      ret = raspi4b_dsi_panel_backlight_recover_close(&display->backlight);
      if (ret < 0)
        {
          return display_fault(display, ret);
        }
      display->backlight_owned = false;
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
