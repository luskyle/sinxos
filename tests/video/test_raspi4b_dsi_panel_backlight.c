/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"

#include "raspi4b_dsi_panel_backlight.h"

enum event_e
{
  EV_OPEN,
  EV_STATUS,
  EV_APPLY,
  EV_RESTORE,
  EV_CLOSE,
  EV_RECOVER
};

struct event_s
{
  enum event_e kind;
  int value;
};

static struct event_s g_events[32];
static unsigned int g_event_count;
static bool g_irq;
static uint32_t g_parent_hz = 50000000u;
static bool g_fail_open;
static bool g_open_retains;
static bool g_fail_status;
static bool g_fail_apply;
static bool g_apply_fault;
static bool g_fail_restore;
static bool g_fail_close;
static unsigned int g_applied_channel;
static uint32_t g_applied_range;
static uint32_t g_applied_duty;
static bool g_applied_inverted;
static bool g_applied_idle_high;
static bool g_applied_enabled;

static void event(enum event_e kind, int value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = (struct event_s){kind, value};
}

bool up_interrupt_context(void)
{
  return g_irq;
}

int raspi4b_pwm_session_open(struct raspi4b_pwm_session_s *session,
                             unsigned int instance, uint32_t max_clock_hz)
{
  event(EV_OPEN, (int)instance);
  assert(max_clock_hz == 100000000u);
  if (g_fail_open)
    {
      if (g_open_retains)
        {
          session->identity = session;
          session->instance = instance;
          session->max_clock_hz = max_clock_hz;
          session->fault = true;
        }
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->identity = session;
  session->instance = instance;
  session->max_clock_hz = max_clock_hz;
  session->ready = true;
  return 0;
}

int raspi4b_pwm_session_status(
  const struct raspi4b_pwm_session_s *session,
  struct raspi4b_pwm_session_status_s *status)
{
  event(EV_STATUS, 0);
  assert(session->identity == session);
  if (g_fail_status)
    {
      return -EIO;
    }
  memset(status, 0, sizeof(*status));
  status->open = true;
  status->ready = session->ready;
  status->fault = session->fault;
  status->parent_hz = g_parent_hz;
  return 0;
}

int raspi4b_pwm_session_apply(struct raspi4b_pwm_session_s *session,
                              unsigned int channel, uint32_t range,
                              uint32_t duty, bool inverted, bool idle_high,
                              bool enabled)
{
  event(EV_APPLY, (int)channel);
  assert(session->identity == session);
  g_applied_channel = channel;
  g_applied_range = range;
  g_applied_duty = duty;
  g_applied_inverted = inverted;
  g_applied_idle_high = idle_high;
  g_applied_enabled = enabled;
  if (g_fail_apply)
    {
      if (g_apply_fault)
        {
          session->fault = true;
        }
      return -EIO;
    }
  return 0;
}

int raspi4b_pwm_session_restore(struct raspi4b_pwm_session_s *session)
{
  event(EV_RESTORE, 0);
  assert(session->identity == session);
  if (g_fail_restore)
    {
      session->fault = true;
      return -EIO;
    }
  return 0;
}

int raspi4b_pwm_session_close(struct raspi4b_pwm_session_s *session)
{
  event(EV_CLOSE, 0);
  assert(session->identity == session);
  if (g_fail_close || session->fault)
    {
      session->fault = true;
      return -EUCLEAN;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi4b_pwm_session_recover_close(struct raspi4b_pwm_session_s *session)
{
  event(EV_RECOVER, 0);
  assert(session->identity == session);
  if (g_fail_close)
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

static struct raspi4b_dsi_panel_resources_s resources(void)
{
  return (struct raspi4b_dsi_panel_resources_s)
    {
      .present = true,
      .active = true,
      .dsi_node = 1,
      .panel_node = 2,
      .backlight_node = 3,
      .backlight_pwm_index = 1u,
      .backlight_channel = 1u,
      .backlight_period_ns = 1000000u,
      .backlight_inverted = true
    };
}

static void model_reset(void)
{
  memset(g_events, 0, sizeof(g_events));
  g_event_count = 0u;
  g_irq = false;
  g_parent_hz = 50000000u;
  g_fail_open = false;
  g_open_retains = false;
  g_fail_status = false;
  g_fail_apply = false;
  g_apply_fault = false;
  g_fail_restore = false;
  g_fail_close = false;
  g_applied_channel = 0u;
  g_applied_range = 0u;
  g_applied_duty = 0u;
  g_applied_inverted = false;
  g_applied_idle_high = true;
  g_applied_enabled = false;
}

static void init_ok(struct raspi4b_dsi_panel_backlight_s *binding)
{
  struct raspi4b_dsi_panel_resources_s r = resources();

  model_reset();
  memset(binding, 0, sizeof(*binding));
  assert(raspi4b_dsi_panel_backlight_initialize(
           binding, &r, 100000000u) == 0);
  assert(binding->identity == binding && binding->ready &&
         !binding->active && g_event_count == 0u);
}

static void test_initialize(void)
{
  struct raspi4b_dsi_panel_backlight_s binding = { 0 };
  struct raspi4b_dsi_panel_sideband_s side;
  struct raspi4b_dsi_panel_resources_s r = resources();

  model_reset();
  assert(raspi4b_dsi_panel_backlight_initialize(NULL, &r, 100u) == -EINVAL);
  assert(raspi4b_dsi_panel_backlight_initialize(&binding, NULL, 100u) ==
         -EINVAL);
  assert(raspi4b_dsi_panel_backlight_initialize(&binding, &r, 0u) ==
         -EINVAL);
  r.active = false;
  assert(raspi4b_dsi_panel_backlight_initialize(&binding, &r, 100u) ==
         -EINVAL);
  r = resources();
  r.backlight_channel = 2u;
  assert(raspi4b_dsi_panel_backlight_initialize(&binding, &r, 100u) ==
         -EINVAL);
  r = resources();
  r.backlight_period_ns = 0u;
  assert(raspi4b_dsi_panel_backlight_initialize(&binding, &r, 100u) ==
         -EINVAL);
  r = resources();
  assert(raspi4b_dsi_panel_backlight_initialize(&binding, &r, 100000000u) ==
         0);
  assert(raspi4b_dsi_panel_backlight_initialize(&binding, &r, 100000000u) ==
         -EBUSY);
  assert(raspi4b_dsi_panel_backlight_sideband(NULL, &side) == -EINVAL);
  assert(raspi4b_dsi_panel_backlight_sideband(&binding, NULL) == -ENODEV);
  assert(raspi4b_dsi_panel_backlight_sideband(&binding, &side) == 0 &&
         side.backlight != NULL && side.reset == NULL && side.supply == NULL &&
         side.context == &binding);
  assert(raspi4b_dsi_panel_backlight_acquire(NULL) == -ENODEV);
  assert(raspi4b_dsi_panel_backlight_set(&binding, true) == -ENODATA);
  assert(raspi4b_dsi_panel_backlight_close(&binding) == 0 &&
         binding.identity == NULL);
}

static void test_success(void)
{
  struct raspi4b_dsi_panel_backlight_s binding;
  struct raspi4b_dsi_panel_sideband_s side;

  init_ok(&binding);
  assert(raspi4b_dsi_panel_backlight_sideband(&binding, &side) == 0);
  assert(raspi4b_dsi_panel_backlight_acquire(&binding) == 0);
  assert(binding.active && !binding.fault && binding.range == 50000u &&
         g_event_count == 2u);
  assert(g_events[0].kind == EV_OPEN && g_events[0].value == 1 &&
         g_events[1].kind == EV_STATUS);
  assert(raspi4b_dsi_panel_backlight_acquire(&binding) == -EBUSY);

  assert(side.backlight(side.context, true) == 0);
  assert(g_applied_channel == 1u && g_applied_range == 50000u &&
         g_applied_duty == 50000u && g_applied_inverted &&
         !g_applied_idle_high && g_applied_enabled);
  assert(raspi4b_dsi_panel_backlight_set(&binding, false) == 0 &&
         g_applied_range == 50000u && g_applied_duty == 0u &&
         g_applied_inverted && g_applied_enabled);
  assert(raspi4b_dsi_panel_backlight_restore(&binding) == 0 &&
         binding.active && g_events[g_event_count - 1].kind == EV_RESTORE);
  assert(raspi4b_dsi_panel_backlight_release(&binding) == 0 &&
         !binding.active && binding.identity == &binding && binding.ready &&
         g_events[g_event_count - 1].kind == EV_CLOSE);
  assert(raspi4b_dsi_panel_backlight_release(&binding) == -EINVAL);
  assert(raspi4b_dsi_panel_backlight_acquire(&binding) == 0 &&
         binding.active);
  assert(raspi4b_dsi_panel_backlight_set(&binding, true) == 0);
  assert(raspi4b_dsi_panel_backlight_close(&binding) == 0 &&
         binding.identity == NULL &&
         g_events[g_event_count - 1].kind == EV_CLOSE);
}

static void test_failures(void)
{
  struct raspi4b_dsi_panel_backlight_s binding;

  init_ok(&binding);
  g_fail_open = true;
  assert(raspi4b_dsi_panel_backlight_acquire(&binding) == -EIO);
  assert(!binding.active && !binding.fault);
  assert(raspi4b_dsi_panel_backlight_recover_close(&binding) == 0);

  init_ok(&binding);
  g_fail_open = true;
  g_open_retains = true;
  assert(raspi4b_dsi_panel_backlight_acquire(&binding) == -EIO);
  assert(binding.active && binding.fault && binding.pwm.identity == &binding.pwm);
  assert(raspi4b_dsi_panel_backlight_recover_close(&binding) == 0);
  assert(g_events[g_event_count - 1].kind == EV_RECOVER);

  init_ok(&binding);
  g_fail_status = true;
  assert(raspi4b_dsi_panel_backlight_acquire(&binding) == -EIO);
  assert(binding.active && binding.fault);
  g_fail_status = false;
  assert(raspi4b_dsi_panel_backlight_recover_close(&binding) == 0);

  init_ok(&binding);
  g_parent_hz = 1u;
  assert(raspi4b_dsi_panel_backlight_acquire(&binding) == -ERANGE);
  assert(binding.active && binding.fault);
  g_parent_hz = 50000000u;
  assert(raspi4b_dsi_panel_backlight_recover_close(&binding) == 0);

  init_ok(&binding);
  assert(raspi4b_dsi_panel_backlight_acquire(&binding) == 0);
  g_fail_apply = true;
  g_apply_fault = true;
  assert(raspi4b_dsi_panel_backlight_set(&binding, true) == -EIO);
  assert(binding.fault && binding.pwm.fault);
  g_fail_apply = false;
  assert(raspi4b_dsi_panel_backlight_recover_close(&binding) == 0);
  assert(g_events[g_event_count - 1].kind == EV_RECOVER);

  init_ok(&binding);
  assert(raspi4b_dsi_panel_backlight_acquire(&binding) == 0);
  g_fail_restore = true;
  assert(raspi4b_dsi_panel_backlight_restore(&binding) == -EIO);
  assert(binding.fault && binding.active);
  g_fail_restore = false;
  assert(raspi4b_dsi_panel_backlight_close(&binding) == -EUCLEAN);
  assert(raspi4b_dsi_panel_backlight_recover_close(&binding) == 0);
  assert(g_events[g_event_count - 1].kind == EV_RECOVER);
}

static void test_guards(void)
{
  struct raspi4b_dsi_panel_backlight_s binding;

  init_ok(&binding);
  g_irq = true;
  assert(raspi4b_dsi_panel_backlight_acquire(&binding) == -EPERM);
  assert(raspi4b_dsi_panel_backlight_set(&binding, true) == -EPERM);
  assert(raspi4b_dsi_panel_backlight_restore(&binding) == -EPERM);
  assert(raspi4b_dsi_panel_backlight_close(&binding) == -EPERM);
  assert(raspi4b_dsi_panel_backlight_recover_close(&binding) == -EPERM);
  assert(g_event_count == 0u);
  g_irq = false;
  assert(raspi4b_dsi_panel_backlight_close(&binding) == 0);
}

int main(void)
{
  test_initialize();
  test_success();
  test_failures();
  test_guards();

  puts("Raspberry Pi 4B DSI panel backlight tests passed.");
  return 0;
}
