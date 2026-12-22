/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"

#include "drivers/gpu/bcm2711_dsi_panel.h"

enum event_kind_e
{
  EV_SUPPLY,
  EV_RESET,
  EV_BACKLIGHT,
  EV_DCS,
  EV_DELAY
};

struct event_s
{
  enum event_kind_e kind;
  int value;
  uint8_t command;
  size_t length;
};

static struct event_s g_events[96];
static unsigned int g_event_count;
static bool g_irq;
static bool g_fail_supply_on;
static bool g_fail_supply_off;
static bool g_fail_reset_assert;
static bool g_fail_reset_release;
static bool g_fail_backlight_on;
static bool g_fail_backlight_off;
static bool g_fail_dcs_29;
static bool g_fail_dcs_10;
static bool g_fail_delay_5000;

static void event(enum event_kind_e kind, int value, uint8_t command,
                  size_t length)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = (struct event_s)
    {kind, value, command, length};
}

bool up_interrupt_context(void)
{
  return g_irq;
}

static int ops_supply(void *context, bool on)
{
  (void)context;
  event(EV_SUPPLY, on ? 1 : 0, 0u, 0u);
  if ((on && g_fail_supply_on) || (!on && g_fail_supply_off))
    {
      return -EIO;
    }
  return 0;
}

static int ops_reset(void *context, bool asserted)
{
  (void)context;
  event(EV_RESET, asserted ? 1 : 0, 0u, 0u);
  if ((asserted && g_fail_reset_assert) ||
      (!asserted && g_fail_reset_release))
    {
      return -EIO;
    }
  return 0;
}

static int ops_backlight(void *context, bool on)
{
  (void)context;
  event(EV_BACKLIGHT, on ? 1 : 0, 0u, 0u);
  if ((on && g_fail_backlight_on) || (!on && g_fail_backlight_off))
    {
      return -EIO;
    }
  return 0;
}

static int ops_dcs(void *context, uint8_t channel, bool low_power,
                   uint8_t command, const uint8_t *parameters, size_t length)
{
  (void)context;
  assert(channel == 1u && low_power);
  assert(length == 0u || parameters != NULL);
  event(EV_DCS, 0, command, length);
  if (command == 0x29u && g_fail_dcs_29)
    {
      return -EIO;
    }
  if (command == 0x10u && g_fail_dcs_10)
    {
      return -EIO;
    }
  return 0;
}

static int ops_delay(void *context, unsigned int microseconds)
{
  (void)context;
  event(EV_DELAY, (int)microseconds, 0u, 0u);
  if (microseconds == 5000u && g_fail_delay_5000)
    {
      return -EIO;
    }
  return 0;
}

static struct bcm2711_dsi_panel_ops_s ops(void)
{
  return (struct bcm2711_dsi_panel_ops_s)
    {
      .dcs_write = ops_dcs,
      .reset = ops_reset,
      .supply = ops_supply,
      .backlight = ops_backlight,
      .delay_us = ops_delay,
      .context = NULL
    };
}

static const uint8_t g_init_parameter[] = { 0x01u };

static const struct bcm2711_dsi_panel_command_s g_init[] =
{
  { 0x11u, NULL, 0u, 120000u },
  { 0xffu, g_init_parameter, 1u, 1000u },
  { 0x29u, NULL, 0u, 5000u }
};

static const struct bcm2711_dsi_panel_command_s g_off[] =
{
  { 0x28u, NULL, 0u, 1000u },
  { 0x10u, NULL, 0u, 120000u }
};

static struct bcm2711_dsi_panel_config_s config(void)
{
  return (struct bcm2711_dsi_panel_config_s)
    {
      .channel = 1u,
      .low_power = true,
      .reset_assert_us = 10000u,
      .reset_release_us = 50000u,
      .supply_settle_us = 20000u,
      .init = g_init,
      .init_count = sizeof(g_init) / sizeof(g_init[0]),
      .off = g_off,
      .off_count = sizeof(g_off) / sizeof(g_off[0])
    };
}

static void model_reset(void)
{
  memset(g_events, 0, sizeof(g_events));
  g_event_count = 0u;
  g_irq = false;
  g_fail_supply_on = false;
  g_fail_supply_off = false;
  g_fail_reset_assert = false;
  g_fail_reset_release = false;
  g_fail_backlight_on = false;
  g_fail_backlight_off = false;
  g_fail_dcs_29 = false;
  g_fail_dcs_10 = false;
  g_fail_delay_5000 = false;
}

static void expect_event(unsigned int index, enum event_kind_e kind,
                         int value)
{
  assert(index < g_event_count);
  assert(g_events[index].kind == kind && g_events[index].value == value);
}

static void expect_dcs(unsigned int index, uint8_t command, size_t length)
{
  assert(index < g_event_count);
  assert(g_events[index].kind == EV_DCS &&
         g_events[index].command == command &&
         g_events[index].length == length);
}

static void init_ok(struct bcm2711_dsi_panel_s *panel)
{
  struct bcm2711_dsi_panel_ops_s o = ops();
  struct bcm2711_dsi_panel_config_s c = config();

  memset(panel, 0, sizeof(*panel));
  assert(bcm2711_dsi_panel_initialize(panel, &o, &c) == 0 &&
         panel->identity == panel && panel->ready && !panel->fault);
  assert(g_event_count == 0u);
}

static void test_initialize_validation(void)
{
  struct bcm2711_dsi_panel_s panel;
  struct bcm2711_dsi_panel_ops_s o;
  struct bcm2711_dsi_panel_config_s c;
  struct bcm2711_dsi_panel_command_s bad[11];
  struct bcm2711_dsi_panel_command_s off[2];
  unsigned int index;

  model_reset();
  memset(&panel, 0, sizeof(panel));
  o = ops();
  c = config();
  assert(bcm2711_dsi_panel_initialize(NULL, &o, &c) == -EINVAL);
  assert(bcm2711_dsi_panel_initialize(&panel, NULL, &c) == -EINVAL);
  assert(bcm2711_dsi_panel_initialize(&panel, &o, NULL) == -EINVAL);
  o.dcs_write = NULL;
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == -EINVAL);
  o = ops();
  o.delay_us = NULL;
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == -EINVAL);
  o = ops();
  c.channel = 4u;
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == -EINVAL);
  c = config();
  c.init_count = BCM2711_DSI_PANEL_MAX_COMMANDS + 1u;
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == -EINVAL);
  c = config();
  c.init = NULL;
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == -EINVAL);
  c = config();
  memcpy(off, g_off, sizeof(off));
  off[1].parameters = NULL;
  off[1].length = 1u;
  c.off = off;
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == -EINVAL);
  c = config();
  memcpy(off, g_off, sizeof(off));
  off[1].parameters = g_init_parameter;
  off[1].length = BCM2711_DSI_DCS_MAX_PARAMETERS + 1u;
  c.off = off;
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == -EINVAL);
  c = config();
  memcpy(off, g_off, sizeof(off));
  off[1].delay_after_us = BCM2711_DSI_PANEL_MAX_COMMAND_DELAY_US + 1u;
  c.off = off;
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == -EINVAL);
  memset(bad, 0, sizeof(bad));
  for (index = 0u; index < 11u; index++)
    {
      bad[index].command = (uint8_t)(0x80u + index);
      bad[index].delay_after_us = 1000000u;
    }
  c = config();
  c.init = bad;
  c.init_count = 11u;
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == -EINVAL);
  o = ops();
  o.reset = NULL;
  c = config();
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == -EINVAL);
  o.reset = ops().reset;
  o.supply = NULL;
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == -EINVAL);
  assert(g_event_count == 0u);

  init_ok(&panel);
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == -EBUSY);
}

static void test_success_lifecycle(void)
{
  struct bcm2711_dsi_panel_s panel;

  model_reset();
  init_ok(&panel);
  assert(bcm2711_dsi_panel_start(&panel) == 0);
  assert(g_event_count == 13u && panel.started && !panel.fault);
  expect_event(0u, EV_SUPPLY, 1);
  expect_event(1u, EV_DELAY, 20000);
  expect_event(2u, EV_RESET, 1);
  expect_event(3u, EV_DELAY, 10000);
  expect_event(4u, EV_RESET, 0);
  expect_event(5u, EV_DELAY, 50000);
  expect_dcs(6u, 0x11u, 0u);
  expect_event(7u, EV_DELAY, 120000);
  expect_dcs(8u, 0xffu, 1u);
  expect_event(9u, EV_DELAY, 1000);
  expect_dcs(10u, 0x29u, 0u);
  expect_event(11u, EV_DELAY, 5000);
  expect_event(12u, EV_BACKLIGHT, 1);
  assert(bcm2711_dsi_panel_start(&panel) == -EBUSY);

  g_event_count = 0u;
  assert(bcm2711_dsi_panel_stop(&panel) == 0);
  assert(g_event_count == 8u && !panel.started && !panel.fault);
  expect_event(0u, EV_BACKLIGHT, 0);
  expect_dcs(1u, 0x28u, 0u);
  expect_event(2u, EV_DELAY, 1000);
  expect_dcs(3u, 0x10u, 0u);
  expect_event(4u, EV_DELAY, 120000);
  expect_event(5u, EV_RESET, 1);
  expect_event(6u, EV_DELAY, 10000);
  expect_event(7u, EV_SUPPLY, 0);
  assert(bcm2711_dsi_panel_stop(&panel) == -EINVAL);

  g_event_count = 0u;
  assert(bcm2711_dsi_panel_start(&panel) == 0);
  g_event_count = 0u;
  assert(bcm2711_dsi_panel_close(&panel) == 0);
  assert(panel.identity == NULL);
  expect_event(0u, EV_BACKLIGHT, 0);
  expect_event(g_event_count - 1u, EV_SUPPLY, 0);
}

static void test_no_sideband(void)
{
  struct bcm2711_dsi_panel_s panel;
  struct bcm2711_dsi_panel_ops_s o = ops();
  struct bcm2711_dsi_panel_config_s c = config();

  model_reset();
  memset(&panel, 0, sizeof(panel));
  o.reset = NULL;
  o.supply = NULL;
  o.backlight = NULL;
  c.reset_assert_us = 0u;
  c.reset_release_us = 0u;
  c.supply_settle_us = 0u;
  assert(bcm2711_dsi_panel_initialize(&panel, &o, &c) == 0);
  assert(bcm2711_dsi_panel_start(&panel) == 0 && panel.started);
  assert(g_event_count == 6u);
  for (unsigned int index = 0u; index < g_event_count; index++)
    {
      assert(g_events[index].kind == EV_DCS ||
             g_events[index].kind == EV_DELAY);
    }
  g_event_count = 0u;
  assert(bcm2711_dsi_panel_stop(&panel) == 0);
  assert(g_event_count == 4u);
  for (unsigned int index = 0u; index < g_event_count; index++)
    {
      assert(g_events[index].kind == EV_DCS ||
             g_events[index].kind == EV_DELAY);
    }
  assert(bcm2711_dsi_panel_close(&panel) == 0);
}

static void test_start_failures(void)
{
  struct bcm2711_dsi_panel_s panel;

  model_reset();
  init_ok(&panel);
  g_fail_supply_on = true;
  assert(bcm2711_dsi_panel_start(&panel) == -EIO);
  assert(panel.fault && panel.supply_touched && !panel.started);
  assert(bcm2711_dsi_panel_stop(&panel) == -EUCLEAN);
  assert(bcm2711_dsi_panel_close(&panel) == -EUCLEAN);
  assert(g_event_count == 1u);
  assert(bcm2711_dsi_panel_recover_close(&panel) == 0);
  assert(g_event_count == 2u);
  expect_event(1u, EV_SUPPLY, 0);

  model_reset();
  init_ok(&panel);
  g_fail_reset_assert = true;
  assert(bcm2711_dsi_panel_start(&panel) == -EIO);
  g_event_count = 3u;
  g_fail_reset_assert = false;
  assert(bcm2711_dsi_panel_recover_close(&panel) == 0);
  assert(g_event_count == 6u);
  expect_event(3u, EV_RESET, 1);
  expect_event(4u, EV_DELAY, 10000);
  expect_event(5u, EV_SUPPLY, 0);

  model_reset();
  init_ok(&panel);
  g_fail_reset_release = true;
  assert(bcm2711_dsi_panel_start(&panel) == -EIO);
  g_event_count = 5u;
  g_fail_reset_release = false;
  assert(bcm2711_dsi_panel_recover_close(&panel) == 0);
  assert(g_event_count == 8u);
  expect_event(5u, EV_RESET, 1);
  expect_event(6u, EV_DELAY, 10000);
  expect_event(7u, EV_SUPPLY, 0);

  model_reset();
  init_ok(&panel);
  g_fail_dcs_29 = true;
  assert(bcm2711_dsi_panel_start(&panel) == -EIO);
  assert(g_event_count == 11u);
  g_event_count = 11u;
  g_fail_dcs_29 = false;
  assert(bcm2711_dsi_panel_recover_close(&panel) == 0);
  assert(g_event_count == 14u);
  expect_event(11u, EV_RESET, 1);
  expect_event(12u, EV_DELAY, 10000);
  expect_event(13u, EV_SUPPLY, 0);

  model_reset();
  init_ok(&panel);
  g_fail_delay_5000 = true;
  assert(bcm2711_dsi_panel_start(&panel) == -EIO);
  assert(g_event_count == 12u);
  g_event_count = 12u;
  g_fail_delay_5000 = false;
  assert(bcm2711_dsi_panel_recover_close(&panel) == 0);
  assert(g_event_count == 15u);
  expect_event(12u, EV_RESET, 1);
  expect_event(13u, EV_DELAY, 10000);
  expect_event(14u, EV_SUPPLY, 0);

  model_reset();
  init_ok(&panel);
  g_fail_backlight_on = true;
  assert(bcm2711_dsi_panel_start(&panel) == -EIO);
  assert(g_event_count == 13u);
  g_event_count = 13u;
  g_fail_backlight_on = false;
  assert(bcm2711_dsi_panel_recover_close(&panel) == 0);
  assert(g_event_count == 17u);
  expect_event(13u, EV_BACKLIGHT, 0);
  expect_event(14u, EV_RESET, 1);
  expect_event(15u, EV_DELAY, 10000);
  expect_event(16u, EV_SUPPLY, 0);
}

static void test_stop_failures(void)
{
  struct bcm2711_dsi_panel_s panel;

  model_reset();
  init_ok(&panel);
  assert(bcm2711_dsi_panel_start(&panel) == 0);
  g_fail_backlight_off = true;
  assert(bcm2711_dsi_panel_stop(&panel) == -EIO);
  assert(panel.fault && panel.started && panel.backlight_touched);
  g_event_count = 0u;
  g_fail_backlight_off = false;
  assert(bcm2711_dsi_panel_recover_close(&panel) == 0);
  assert(g_event_count == 4u);
  expect_event(0u, EV_BACKLIGHT, 0);
  expect_event(1u, EV_RESET, 1);
  expect_event(2u, EV_DELAY, 10000);
  expect_event(3u, EV_SUPPLY, 0);

  model_reset();
  init_ok(&panel);
  assert(bcm2711_dsi_panel_start(&panel) == 0);
  g_fail_dcs_10 = true;
  assert(bcm2711_dsi_panel_stop(&panel) == -EIO);
  assert(panel.fault && panel.started && !panel.backlight_touched);
  g_event_count = 0u;
  g_fail_dcs_10 = false;
  assert(bcm2711_dsi_panel_recover_close(&panel) == 0);
  assert(g_event_count == 3u);
  expect_event(0u, EV_RESET, 1);
  expect_event(1u, EV_DELAY, 10000);
  expect_event(2u, EV_SUPPLY, 0);

  model_reset();
  init_ok(&panel);
  assert(bcm2711_dsi_panel_start(&panel) == 0);
  g_fail_reset_assert = true;
  assert(bcm2711_dsi_panel_stop(&panel) == -EIO);
  g_event_count = 0u;
  g_fail_reset_assert = false;
  assert(bcm2711_dsi_panel_recover_close(&panel) == 0);
  assert(g_event_count == 3u);
  expect_event(0u, EV_RESET, 1);
  expect_event(1u, EV_DELAY, 10000);
  expect_event(2u, EV_SUPPLY, 0);

  model_reset();
  init_ok(&panel);
  assert(bcm2711_dsi_panel_start(&panel) == 0);
  g_fail_supply_off = true;
  assert(bcm2711_dsi_panel_stop(&panel) == -EIO);
  g_event_count = 0u;
  g_fail_supply_off = false;
  assert(bcm2711_dsi_panel_recover_close(&panel) == 0);
  assert(g_event_count == 1u);
  expect_event(0u, EV_SUPPLY, 0);
}

static void test_interrupt_guards(void)
{
  struct bcm2711_dsi_panel_s panel;

  model_reset();
  init_ok(&panel);
  g_irq = true;
  assert(bcm2711_dsi_panel_start(&panel) == -EPERM);
  assert(bcm2711_dsi_panel_stop(&panel) == -EPERM);
  assert(bcm2711_dsi_panel_close(&panel) == -EPERM);
  assert(bcm2711_dsi_panel_recover_close(&panel) == -EPERM);
  assert(g_event_count == 0u && !panel.fault && !panel.started);
  g_irq = false;
  assert(bcm2711_dsi_panel_close(&panel) == 0);
}

int main(void)
{
  test_initialize_validation();
  test_success_lifecycle();
  test_no_sideband();
  test_start_failures();
  test_stop_failures();
  test_interrupt_guards();

  puts("BCM2711 DSI panel sequencing tests passed.");
  return 0;
}
