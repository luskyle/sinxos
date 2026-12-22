/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_panel_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"

#include "raspi4b_csi_dsi_resources.h"
#include "raspi4b_dsi_panel_resources.h"

#define PANEL_GPIO_PATH "/soc/gpio@7e200000"
#define PANEL_PWM0_PATH "/soc/pwm@7e20c000"
#define PANEL_PWM1_PATH "/soc/pwm@7e20c800"

static uint32_t panel_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int panel_u32(const void *fdt, int node, const char *name,
                     uint32_t *value)
{
  const unsigned char *property;
  int length;

  property = dtb_property(fdt, node, name, &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : length;
    }
  if (length != 4)
    {
      return -EINVAL;
    }
  *value = panel_be32(property);
  return 0;
}

static int panel_remote_device(const void *fdt, int dsi_node,
                               int endpoint, int *device)
{
  int candidate;

  if (endpoint <= 0)
    {
      return -EINVAL;
    }
  candidate = dtb_parent(fdt, endpoint);
  for (unsigned int depth = 0; depth < 4u; depth++)
    {
      int parent;

      if (candidate <= 0)
        {
          return -EINVAL;
        }
      parent = dtb_parent(fdt, candidate);
      if (parent == dsi_node)
        {
          *device = candidate;
          return 0;
        }
      candidate = parent;
    }
  return -EINVAL;
}

static int panel_gpio_node(const void *fdt, int *gpio)
{
  uint32_t cells;
  int actual;
  int match;
  int length;
  int ret;

  match = dtb_next_compatible(fdt, -1, "brcm,bcm2711-gpio");
  if (match < 0)
    {
      return match == DTB_ERR_NOTFOUND ? -ENODEV : match;
    }
  if (dtb_next_compatible(fdt, match, "brcm,bcm2711-gpio") !=
        DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  actual = dtb_path_offset(fdt, PANEL_GPIO_PATH);
  if (actual < 0 || match != actual)
    {
      return actual < 0 ? actual : -EINVAL;
    }
  ret = dtb_node_available_recursive(fdt, match);
  if (ret != 1)
    {
      return ret < 0 ? ret : -ENODEV;
    }
  if (dtb_property(fdt, match, "gpio-controller", &length) == NULL ||
      length != 0)
    {
      return -EINVAL;
    }
  ret = panel_u32(fdt, match, "#gpio-cells", &cells);
  if (ret < 0 || cells != 2u)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  *gpio = match;
  return 0;
}

static int panel_gpio(const void *fdt, int panel, const char *property,
                      int gpio,
                      struct raspi4b_dsi_panel_gpio_spec_s *result)
{
  const unsigned char *value;
  uint32_t line;
  uint32_t flags;
  int length;

  memset(result, 0, sizeof(*result));
  value = dtb_property(fdt, panel, property, &length);
  if (value == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? 0 : length;
    }
  if (length != 12)
    {
      return -EINVAL;
    }
  line = panel_be32(value + 4);
  flags = panel_be32(value + 8);
  if (dtb_phandle_node(fdt, panel_be32(value)) != gpio ||
      line < 2u || line > 27u || flags > 1u)
    {
      return -EINVAL;
    }
  result->present = true;
  result->pin = line;
  result->active_high = flags == 0u;
  return 0;
}

static int panel_compatible(const void *fdt, int node,
                            const char *compatible)
{
  for (int match = dtb_next_compatible(fdt, -1, compatible);
       match >= 0;
       match = dtb_next_compatible(fdt, match, compatible))
    {
      if (match == node)
        {
          return 1;
        }
    }
  return 0;
}

static int panel_backlight(const void *fdt, int panel,
                           struct raspi4b_dsi_panel_resources_s *result)
{
  const unsigned char *value;
  const unsigned char *pwms;
  uint32_t channel;
  uint32_t flags;
  uint32_t period;
  unsigned int instance;
  int node;
  int length;
  int pwm_length;

  result->backlight_node = DTB_ERR_NOTFOUND;
  value = dtb_property(fdt, panel, "backlight", &length);
  if (value == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? 0 : length;
    }
  if (length != 4)
    {
      return -EINVAL;
    }
  node = dtb_phandle_node(fdt, panel_be32(value));
  if (node < 0 || dtb_node_available_recursive(fdt, node) != 1 ||
      panel_compatible(fdt, node, "pwm-backlight") != 1)
    {
      return -EINVAL;
    }
  pwms = dtb_property(fdt, node, "pwms", &pwm_length);
  if (pwms == NULL || pwm_length != 16)
    {
      return -EINVAL;
    }
  channel = panel_be32(pwms + 4);
  period = panel_be32(pwms + 8);
  flags = panel_be32(pwms + 12);
  if (period == 0u || channel > 1u || flags > 1u)
    {
      return -EINVAL;
    }
  int pwm = dtb_phandle_node(fdt, panel_be32(pwms));
  if (pwm == dtb_path_offset(fdt, PANEL_PWM0_PATH))
    {
      instance = 0u;
    }
  else if (pwm == dtb_path_offset(fdt, PANEL_PWM1_PATH))
    {
      instance = 1u;
    }
  else
    {
      return -EINVAL;
    }
  if (pwm < 0 || dtb_node_available_recursive(fdt, pwm) != 1 ||
      panel_compatible(fdt, pwm, "brcm,bcm2835-pwm") != 1)
    {
      return -EINVAL;
    }
  result->backlight_node = node;
  result->backlight_pwm_index = instance;
  result->backlight_channel = channel;
  result->backlight_period_ns = period;
  result->backlight_inverted = flags != 0u;
  return 0;
}

int raspi4b_dsi_panel_resources_parse(
  const void *fdt, unsigned int fdt_size, const char *compatible,
  struct raspi4b_dsi_panel_resources_s *resources)
{
  struct raspi4b_csi_dsi_resources_s video;
  struct raspi4b_dsi_panel_resources_s local;
  int matches = 0;
  int active_matches = 0;
  int active_panel = -1;
  int gpio = DTB_ERR_NOTFOUND;
  int ret;

  if (fdt == NULL || resources == NULL || compatible == NULL ||
      compatible[0] == '\0' || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  memset(&local, 0, sizeof(local));
  for (int match = dtb_next_compatible(fdt, -1, compatible);
       match >= 0;
       match = dtb_next_compatible(fdt, match, compatible))
    {
      matches++;
      ret = dtb_node_available_recursive(fdt, match);
      if (ret < 0)
        {
          return ret;
        }
      if (ret == 1)
        {
          active_matches++;
          active_panel = match;
        }
    }
  if (matches == 0)
    {
      *resources = local;
      return 0;
    }

  local.present = true;
  if (active_matches == 0)
    {
      *resources = local;
      return 0;
    }
  if (active_matches != 1)
    {
      return -EINVAL;
    }
  ret = raspi4b_csi_dsi_resources_parse(fdt, fdt_size, &video);
  if (ret < 0)
    {
      return ret;
    }
  int active = 0;
  for (unsigned int index = 0; index < 2u; index++)
    {
      int device;

      if (!video.dsi[index].active)
        {
          continue;
        }
      ret = panel_remote_device(fdt, video.dsi[index].node,
                                video.dsi[index].remote_endpoint, &device);
      if (ret < 0)
        {
          return ret;
        }
      if (device == active_panel)
        {
          active++;
          local.dsi_index = index;
          local.dsi_node = video.dsi[index].node;
          local.endpoint = video.dsi[index].remote_endpoint;
          local.panel_node = device;
        }
    }
  if (active == 0)
    {
      *resources = local;
      return 0;
    }
  if (active != 1)
    {
      return -EINVAL;
    }

  int reset_length;
  int enable_length;
  bool has_gpio = dtb_property(fdt, local.panel_node, "reset-gpios",
                               &reset_length) != NULL ||
                  dtb_property(fdt, local.panel_node, "enable-gpios",
                               &enable_length) != NULL;
  if (has_gpio)
    {
      ret = panel_gpio_node(fdt, &gpio);
      if (ret < 0)
        {
          return ret;
        }
    }
  local.gpio_node = gpio;
  local.backlight_node = DTB_ERR_NOTFOUND;
  ret = panel_gpio(fdt, local.panel_node, "reset-gpios", gpio,
                   &local.reset);
  if (ret < 0)
    {
      return ret;
    }
  ret = panel_gpio(fdt, local.panel_node, "enable-gpios", gpio,
                   &local.enable);
  if (ret < 0)
    {
      return ret;
    }
  if (local.reset.present && local.enable.present &&
      local.reset.pin == local.enable.pin)
    {
      return -EINVAL;
    }
  ret = panel_backlight(fdt, local.panel_node, &local);
  if (ret < 0)
    {
      return ret;
    }
  local.active = true;
  *resources = local;
  return 0;
}
