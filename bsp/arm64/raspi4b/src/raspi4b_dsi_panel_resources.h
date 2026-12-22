/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_dsi_panel_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

struct raspi4b_dsi_panel_gpio_spec_s
{
  bool present;
  unsigned int pin;
  bool active_high;
};

struct raspi4b_dsi_panel_resources_s
{
  bool present;
  bool active;
  unsigned int dsi_index;
  int dsi_node;
  int endpoint;
  int panel_node;
  int gpio_node;
  int backlight_node;
  struct raspi4b_dsi_panel_gpio_spec_s reset;
  struct raspi4b_dsi_panel_gpio_spec_s enable;
};

/* Read the runtime DTB and find exactly one active panel matching compatible
 * on an active validated DSI0/DSI1 endpoint. The panel may be directly below
 * the DSI node or below a nested ports container. Parse one optional standard
 * reset-gpios and enable-gpios spec each from the active BCM2711 header GPIO
 * controller, requiring pin2..27 and only ACTIVE_HIGH/LOW flags; reject the
 * same line for both functions. An optional backlight phandle is checked for
 * an active node and recorded, but no backlight driver is selected. Disabled
 * or unlinked matching panels are reported present/inactive. No GPIO, MMIO,
 * regulator, PWM, I2C, clock or power operation is performed. */
int raspi4b_dsi_panel_resources_parse(
  const void *fdt, unsigned int fdt_size, const char *compatible,
  struct raspi4b_dsi_panel_resources_s *resources);
