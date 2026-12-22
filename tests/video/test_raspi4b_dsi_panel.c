/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"

#include "raspi4b_dsi_panel.h"

enum event_e
{
  EV_DSI_START,
  EV_DSI_STOP,
  EV_DSI_RECOVER,
  EV_SUPPLY,
  EV_RESET,
  EV_BACKLIGHT,
  EV_DCS,
  EV_DELAY,
  EV_IRQ_START,
  EV_IRQ_STOP,
  EV_IRQ_RECOVER
};

struct event_s
{
  enum event_e kind;
  int value;
};

static struct event_s g_events[96];
static unsigned int g_event_count;
static bool g_irq_context;
static bool g_fail_dsi_start;
static bool g_fail_dsi_stop;
static bool g_fail_dsi_recover;
static bool g_fail_panel_dcs;
static bool g_fail_irq_start;
static bool g_fail_irq_stop;

static void event(enum event_e kind, int value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = (struct event_s){kind, value};
}

bool up_interrupt_context(void)
{
  return g_irq_context;
}

void up_udelay(unsigned int microseconds)
{
  event(EV_DELAY, (int)microseconds);
}

void up_mdelay(unsigned int milliseconds)
{
  event(EV_DELAY, (int)(milliseconds * 1000u));
}

int raspi4b_dsi_start(struct raspi4b_dsi_s *session,
                      const struct raspi4b_dsi_clock_limits_s *limits,
                      bool enable_video)
{
  (void)limits;
  assert(enable_video);
  event(EV_DSI_START, 0);
  if (g_fail_dsi_start)
    {
      session->fault = true;
      return -EIO;
    }
  session->video_enabled = true;
  session->native.controller.active = true;
  return 0;
}

int raspi4b_dsi_dcs_write(struct raspi4b_dsi_s *session, uint8_t channel,
                          bool low_power, uint8_t command,
                          const uint8_t *parameters, size_t length)
{
  assert(session->video_enabled && session->native.controller.active);
  (void)channel;
  (void)low_power;
  (void)parameters;
  (void)length;
  event(EV_DCS, command);
  return g_fail_panel_dcs ? -EIO : 0;
}

int raspi4b_dsi_stop(struct raspi4b_dsi_s *session)
{
  event(EV_DSI_STOP, 0);
  if (g_fail_dsi_stop)
    {
      session->fault = true;
      return -EIO;
    }
  session->video_enabled = false;
  session->native.controller.active = false;
  return 0;
}

int raspi4b_dsi_recover_close(struct raspi4b_dsi_s *session)
{
  event(EV_DSI_RECOVER, 0);
  if (g_fail_dsi_recover)
    {
      session->fault = true;
      return -EIO;
    }
  session->video_enabled = false;
  session->native.controller.active = false;
  session->fault = false;
  return 0;
}

int raspi4b_dsi_irq_start(struct raspi4b_dsi_irq_s *binding)
{
  event(EV_IRQ_START, 0);
  if (g_fail_irq_start)
    {
      binding->irq.fault = true;
      return -EIO;
    }
  binding->irq.attached = true;
  binding->irq.active = true;
  return 0;
}

int raspi4b_dsi_irq_stop(struct raspi4b_dsi_irq_s *binding)
{
  event(EV_IRQ_STOP, 0);
  if (g_fail_irq_stop)
    {
      binding->irq.fault = true;
      return -EIO;
    }
  binding->irq.attached = false;
  binding->irq.active = false;
  return 0;
}

int raspi4b_dsi_irq_recover_close(struct raspi4b_dsi_irq_s *binding)
{
  event(EV_IRQ_RECOVER, 0);
  memset(binding, 0, sizeof(*binding));
  return 0;
}

static int sideband_supply(void *context, bool on)
{
  assert(context == (void *)0x4321);
  event(EV_SUPPLY, on ? 1 : 0);
  return 0;
}

static int sideband_reset(void *context, bool asserted)
{
  assert(context == (void *)0x4321);
  event(EV_RESET, asserted ? 1 : 0);
  return 0;
}

static int sideband_backlight(void *context, bool on)
{
  assert(context == (void *)0x4321);
  event(EV_BACKLIGHT, on ? 1 : 0);
  return 0;
}

static const struct bcm2711_dsi_panel_command_s g_init[] =
{
  { 0x11u, NULL, 0u, 500u }
};

static const struct bcm2711_dsi_panel_command_s g_off[] =
{
  { 0x10u, NULL, 0u, 0u }
};

static struct bcm2711_dsi_panel_config_s panel_config(void)
{
  return (struct bcm2711_dsi_panel_config_s)
    {
      .channel = 0u,
      .low_power = false,
      .reset_assert_us = 1000u,
      .reset_release_us = 0u,
      .supply_settle_us = 0u,
      .init = g_init,
      .init_count = 1u,
      .off = g_off,
      .off_count = 1u
    };
}

static struct raspi4b_dsi_panel_sideband_s sideband(void)
{
  return (struct raspi4b_dsi_panel_sideband_s)
    {
      .reset = sideband_reset,
      .supply = sideband_supply,
      .backlight = sideband_backlight,
      .context = (void *)0x4321
    };
}

static void model_reset(void)
{
  memset(g_events, 0, sizeof(g_events));
  g_event_count = 0u;
  g_irq_context = false;
  g_fail_dsi_start = false;
  g_fail_dsi_stop = false;
  g_fail_dsi_recover = false;
  g_fail_panel_dcs = false;
  g_fail_irq_start = false;
  g_fail_irq_stop = false;
}

static void objects_init(struct raspi4b_dsi_s *dsi,
                         struct raspi4b_dsi_irq_s *irq)
{
  memset(dsi, 0, sizeof(*dsi));
  memset(irq, 0, sizeof(*irq));
  dsi->identity = dsi;
  dsi->ready = true;
  dsi->native.identity = &dsi->native;
  dsi->native.ready = true;
  dsi->native.controller.identity = &dsi->native.controller;
  dsi->native.controller.ready = true;
  irq->irq.identity = &irq->irq;
  irq->irq.ready = true;
  irq->irq.dsi = &dsi->native.controller;
}

static void bind_ok(struct raspi4b_dsi_panel_s *binding,
                    struct raspi4b_dsi_s *dsi,
                    struct raspi4b_dsi_irq_s *irq)
{
  struct bcm2711_dsi_panel_config_s config = panel_config();
  struct raspi4b_dsi_panel_sideband_s side = sideband();

  objects_init(dsi, irq);
  memset(binding, 0, sizeof(*binding));
  assert(raspi4b_dsi_panel_bind(binding, dsi, irq, &config, &side) == 0);
  assert(binding->ready && binding->identity == binding &&
         g_event_count == 0u);
}

static void expect_event(unsigned int index, enum event_e kind, int value)
{
  assert(index < g_event_count);
  assert(g_events[index].kind == kind && g_events[index].value == value);
}

static void test_bind_and_lifecycle(void)
{
  struct raspi4b_dsi_s dsi;
  struct raspi4b_dsi_irq_s irq;
  struct raspi4b_dsi_panel_s binding = { 0 };
  struct bcm2711_dsi_panel_config_s config = panel_config();
  struct raspi4b_dsi_panel_sideband_s side = sideband();
  struct raspi4b_dsi_clock_limits_s limits = {250000000u, 1500000000u,
                                              10000000u, 100000000u};

  model_reset();
  objects_init(&dsi, &irq);
  assert(raspi4b_dsi_panel_bind(NULL, &dsi, &irq, &config, &side) == -EINVAL);
  assert(raspi4b_dsi_panel_bind(&binding, NULL, &irq, &config, &side) ==
         -EINVAL);
  assert(raspi4b_dsi_panel_bind(&binding, &dsi, NULL, &config, &side) ==
         -EINVAL);
  assert(raspi4b_dsi_panel_bind(&binding, &dsi, &irq, NULL, &side) ==
         -EINVAL);
  assert(raspi4b_dsi_panel_bind(&binding, &dsi, &irq, &config, NULL) ==
         -EINVAL);
  irq.irq.dsi = NULL;
  assert(raspi4b_dsi_panel_bind(&binding, &dsi, &irq, &config, &side) ==
         -EINVAL);
  irq.irq.dsi = &dsi.native.controller;
  dsi.native.controller.active = true;
  assert(raspi4b_dsi_panel_bind(&binding, &dsi, &irq, &config, &side) ==
         -EINVAL);
  dsi.native.controller.active = false;
  assert(g_event_count == 0u);

  assert(raspi4b_dsi_panel_bind(&binding, &dsi, &irq, &config, &side) == 0);
  assert(raspi4b_dsi_panel_bind(&binding, &dsi, &irq, &config, &side) ==
         -EBUSY);
  assert(raspi4b_dsi_panel_start(&binding, &limits, true) == 0);
  assert(g_event_count == 9u && binding.video_touched &&
         binding.panel_touched && binding.irq_touched && !binding.fault);
  expect_event(0u, EV_DSI_START, 0);
  expect_event(1u, EV_SUPPLY, 1);
  expect_event(2u, EV_RESET, 1);
  expect_event(3u, EV_DELAY, 1000);
  expect_event(4u, EV_RESET, 0);
  expect_event(5u, EV_DCS, 0x11);
  expect_event(6u, EV_DELAY, 500);
  expect_event(7u, EV_BACKLIGHT, 1);
  expect_event(8u, EV_IRQ_START, 0);
  assert(raspi4b_dsi_panel_start(&binding, &limits, true) == -EBUSY);

  g_event_count = 0u;
  assert(raspi4b_dsi_panel_stop(&binding) == 0);
  assert(g_event_count == 7u && !binding.video_touched &&
         !binding.panel_touched && !binding.irq_touched);
  expect_event(0u, EV_IRQ_STOP, 0);
  expect_event(1u, EV_BACKLIGHT, 0);
  expect_event(2u, EV_DCS, 0x10);
  expect_event(3u, EV_RESET, 1);
  expect_event(4u, EV_DELAY, 1000);
  expect_event(5u, EV_SUPPLY, 0);
  expect_event(6u, EV_DSI_STOP, 0);
  assert(raspi4b_dsi_panel_stop(&binding) == -EINVAL);

  g_event_count = 0u;
  assert(raspi4b_dsi_panel_start(&binding, &limits, false) == 0);
  assert(g_event_count == 8u);
  g_event_count = 0u;
  assert(raspi4b_dsi_panel_stop(&binding) == 0);
  assert(g_event_count == 6u && g_events[0].kind == EV_BACKLIGHT &&
         g_events[5].kind == EV_DSI_STOP);

  g_event_count = 0u;
  assert(raspi4b_dsi_panel_start(&binding, &limits, true) == 0);
  g_event_count = 0u;
  assert(raspi4b_dsi_panel_close(&binding) == 0 && binding.identity == NULL);
  assert(g_event_count == 7u && g_events[0].kind == EV_IRQ_STOP &&
         g_events[6].kind == EV_DSI_STOP);
}

static void test_start_failures(void)
{
  struct raspi4b_dsi_s dsi;
  struct raspi4b_dsi_irq_s irq;
  struct raspi4b_dsi_panel_s binding;
  struct raspi4b_dsi_clock_limits_s limits = {250000000u, 1500000000u,
                                              10000000u, 100000000u};

  model_reset();
  bind_ok(&binding, &dsi, &irq);
  g_fail_dsi_start = true;
  assert(raspi4b_dsi_panel_start(&binding, &limits, true) == -EIO);
  assert(binding.fault && binding.video_touched && !binding.panel_touched &&
         !binding.irq_touched);
  g_event_count = 0u;
  assert(raspi4b_dsi_panel_recover_close(&binding) == 0);
  assert(g_event_count == 1u && g_events[0].kind == EV_DSI_RECOVER);

  model_reset();
  bind_ok(&binding, &dsi, &irq);
  g_fail_panel_dcs = true;
  assert(raspi4b_dsi_panel_start(&binding, &limits, true) == -EIO);
  assert(binding.fault && binding.video_touched && binding.panel_touched &&
         !binding.irq_touched);
  g_fail_panel_dcs = false;
  g_event_count = 0u;
  assert(raspi4b_dsi_panel_recover_close(&binding) == 0);
  assert(g_event_count == 4u);
  expect_event(0u, EV_RESET, 1);
  expect_event(1u, EV_DELAY, 1000);
  expect_event(2u, EV_SUPPLY, 0);
  expect_event(3u, EV_DSI_RECOVER, 0);

  model_reset();
  bind_ok(&binding, &dsi, &irq);
  g_fail_irq_start = true;
  assert(raspi4b_dsi_panel_start(&binding, &limits, true) == -EIO);
  g_fail_irq_start = false;
  assert(binding.irq_touched && binding.panel_touched &&
         binding.video_touched);
  g_event_count = 0u;
  assert(raspi4b_dsi_panel_recover_close(&binding) == 0);
  assert(g_event_count == 6u);
  expect_event(0u, EV_IRQ_RECOVER, 0);
  expect_event(1u, EV_BACKLIGHT, 0);
  expect_event(2u, EV_RESET, 1);
  expect_event(3u, EV_DELAY, 1000);
  expect_event(4u, EV_SUPPLY, 0);
  expect_event(5u, EV_DSI_RECOVER, 0);
}

static void test_sideband_optional(void)
{
  struct raspi4b_dsi_s dsi;
  struct raspi4b_dsi_irq_s irq;
  struct raspi4b_dsi_panel_s binding = { 0 };
  struct bcm2711_dsi_panel_config_s config = panel_config();
  struct raspi4b_dsi_panel_sideband_s side = { 0 };
  struct raspi4b_dsi_clock_limits_s limits = {250000000u, 1500000000u,
                                              10000000u, 100000000u};

  model_reset();
  objects_init(&dsi, &irq);
  config.reset_assert_us = 0u;
  assert(raspi4b_dsi_panel_bind(&binding, &dsi, &irq, &config, &side) == 0);
  assert(raspi4b_dsi_panel_start(&binding, &limits, false) == 0);
  assert(g_event_count == 3u);
  expect_event(0u, EV_DSI_START, 0);
  expect_event(1u, EV_DCS, 0x11);
  expect_event(2u, EV_DELAY, 500);
  g_event_count = 0u;
  assert(raspi4b_dsi_panel_stop(&binding) == 0);
  assert(g_event_count == 2u);
  expect_event(0u, EV_DCS, 0x10);
  expect_event(1u, EV_DSI_STOP, 0);
  assert(raspi4b_dsi_panel_close(&binding) == 0);
}

static void test_stop_failures_and_retry(void)
{
  struct raspi4b_dsi_s dsi;
  struct raspi4b_dsi_irq_s irq;
  struct raspi4b_dsi_panel_s binding;
  struct raspi4b_dsi_clock_limits_s limits = {250000000u, 1500000000u,
                                              10000000u, 100000000u};

  model_reset();
  bind_ok(&binding, &dsi, &irq);
  assert(raspi4b_dsi_panel_start(&binding, &limits, true) == 0);
  g_fail_irq_stop = true;
  assert(raspi4b_dsi_panel_stop(&binding) == -EIO);
  assert(binding.fault && binding.irq_touched);
  g_fail_irq_stop = false;
  g_event_count = 0u;
  assert(raspi4b_dsi_panel_recover_close(&binding) == 0);
  assert(g_event_count == 6u && g_events[0].kind == EV_IRQ_RECOVER &&
         g_events[5].kind == EV_DSI_RECOVER);

  model_reset();
  bind_ok(&binding, &dsi, &irq);
  assert(raspi4b_dsi_panel_start(&binding, &limits, true) == 0);
  g_fail_panel_dcs = true;
  assert(raspi4b_dsi_panel_stop(&binding) == -EIO);
  g_fail_panel_dcs = false;
  g_event_count = 0u;
  assert(raspi4b_dsi_panel_recover_close(&binding) == 0);
  assert(g_event_count == 4u);
  expect_event(0u, EV_RESET, 1);
  expect_event(1u, EV_DELAY, 1000);
  expect_event(2u, EV_SUPPLY, 0);
  expect_event(3u, EV_DSI_RECOVER, 0);

  model_reset();
  bind_ok(&binding, &dsi, &irq);
  assert(raspi4b_dsi_panel_start(&binding, &limits, true) == 0);
  g_fail_dsi_stop = true;
  assert(raspi4b_dsi_panel_stop(&binding) == -EIO);
  g_fail_dsi_stop = false;
  g_event_count = 0u;
  assert(raspi4b_dsi_panel_recover_close(&binding) == 0);
  assert(g_event_count == 1u && g_events[0].kind == EV_DSI_RECOVER);

  model_reset();
  bind_ok(&binding, &dsi, &irq);
  assert(raspi4b_dsi_panel_start(&binding, &limits, true) == 0);
  g_fail_irq_stop = true;
  assert(raspi4b_dsi_panel_stop(&binding) == -EIO);
  g_fail_irq_stop = false;
  g_fail_dsi_recover = true;
  assert(raspi4b_dsi_panel_recover_close(&binding) == -EIO);
  assert(binding.fault && binding.video_touched &&
         !binding.irq_touched && !binding.panel_touched);
  g_fail_dsi_recover = false;
  assert(raspi4b_dsi_panel_recover_close(&binding) == 0 &&
         binding.identity == NULL);
}

static void test_interrupt_guard(void)
{
  struct raspi4b_dsi_s dsi;
  struct raspi4b_dsi_irq_s irq;
  struct raspi4b_dsi_panel_s binding;
  struct raspi4b_dsi_clock_limits_s limits = {250000000u, 1500000000u,
                                              10000000u, 100000000u};

  model_reset();
  bind_ok(&binding, &dsi, &irq);
  g_irq_context = true;
  assert(raspi4b_dsi_panel_start(&binding, &limits, true) == -EPERM);
  assert(raspi4b_dsi_panel_stop(&binding) == -EPERM);
  assert(raspi4b_dsi_panel_close(&binding) == -EPERM);
  assert(raspi4b_dsi_panel_recover_close(&binding) == -EPERM);
  assert(g_event_count == 0u);
  g_irq_context = false;
  assert(raspi4b_dsi_panel_close(&binding) == 0);
}

int main(void)
{
  test_bind_and_lifecycle();
  test_start_failures();
  test_sideband_optional();
  test_stop_failures_and_retry();
  test_interrupt_guard();

  puts("Raspberry Pi 4B DSI panel lifecycle tests passed.");
  return 0;
}
