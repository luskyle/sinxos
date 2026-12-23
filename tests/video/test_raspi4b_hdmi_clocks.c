/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_hdmi_clocks.h"

enum event_e
{
  EV_INIT13,
  EV_INIT14,
  EV_ACQUIRE13,
  EV_ACQUIRE14,
  EV_GET_STATE13,
  EV_GET_STATE14,
  EV_SET_RATE13,
  EV_SET_RATE14,
  EV_SET_STATE13,
  EV_SET_STATE14,
  EV_RESTORE13,
  EV_RESTORE14,
  EV_RECOVER13,
  EV_RECOVER14
};

static struct firmware_clock_s g_clock;
static uint32_t g_hz[2];
static uint32_t g_max[2];
static bool g_enabled[2];
static bool g_session_acquired[2];
static bool g_clamp;
static bool g_fail_limits;
static bool g_fail_acquire[2];
static bool g_fail_get_state[2];
static bool g_fail_set_rate[2];
static bool g_fail_set_state[2];
static bool g_fail_release[2];
static bool g_fail_recover[2];
static unsigned int g_event_count;
static enum event_e g_events[128];
static bool g_interrupt;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static void event(enum event_e value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = value;
}

static unsigned int index_of(unsigned int clock_id)
{
  return clock_id == RASPI4B_HDMI_CLOCK_ID ? 0u : 1u;
}

int firmware_clock_get_limits(struct firmware_clock_s *clock,
                              unsigned int clock_id,
                              struct firmware_clock_limits_s *limits)
{
  unsigned int index = index_of(clock_id);
  assert(clock != NULL && clock->mailbox_base == g_clock.mailbox_base &&
         (clock_id == 13u || clock_id == 14u) && limits != NULL);
  if (g_fail_limits)
    {
      return -EIO;
    }
  limits->minimum_hz = g_hz[index] == 0u ? 0u : UINT32_C(1000000);
  limits->configured_hz = g_hz[index];
  limits->maximum_hz = g_max[index];
  return 0;
}

int firmware_clock_session_initialize(
  struct firmware_clock_session_s *session,
  const struct firmware_clock_s *clock, unsigned int clock_id,
  uint32_t minimum_hz, uint32_t maximum_hz)
{
  assert(session != NULL && clock != NULL && session->identity == NULL &&
         minimum_hz <= maximum_hz);
  event(clock_id == 13u ? EV_INIT13 : EV_INIT14);
  memset(session, 0, sizeof(*session));
  session->identity = session;
  session->clock = *clock;
  session->clock_id = clock_id;
  session->minimum_hz = minimum_hz;
  session->maximum_hz = maximum_hz;
  return 0;
}

int firmware_clock_session_acquire(struct firmware_clock_session_s *session)
{
  unsigned int index = index_of(session->clock_id);

  assert(session->identity == session);
  event(index == 0u ? EV_ACQUIRE13 : EV_ACQUIRE14);
  if (g_fail_acquire[index])
    {
      return -EIO;
    }
  assert(g_hz[index] >= session->minimum_hz &&
         g_hz[index] <= session->maximum_hz);
  g_session_acquired[index] = true;
  session->acquired = true;
  session->original_hz = g_hz[index];
  session->current_hz = g_hz[index];
  return 0;
}

int firmware_clock_session_set_rate(struct firmware_clock_session_s *session,
                                    uint32_t requested_hz,
                                    uint32_t *actual_hz)
{
  unsigned int index = index_of(session->clock_id);
  uint32_t actual = g_clamp ? requested_hz - 1u : requested_hz;

  assert(session->acquired && actual_hz != NULL);
  event(index == 0u ? EV_SET_RATE13 : EV_SET_RATE14);
  if (g_fail_set_rate[index])
    {
      session->fault = true;
      return -EIO;
    }
  *actual_hz = actual;
  g_hz[index] = actual;
  session->current_hz = actual;
  return 0;
}

int firmware_clock_session_release(
  struct firmware_clock_session_s *session)
{
  unsigned int index = index_of(session->clock_id);

  assert(session->acquired);
  event(index == 0u ? EV_RESTORE13 : EV_RESTORE14);
  if (g_fail_release[index])
    {
      g_fail_release[index] = false;
      session->fault = true;
      return -EIO;
    }
  g_hz[index] = session->original_hz;
  session->current_hz = session->original_hz;
  session->acquired = false;
  g_session_acquired[index] = false;
  return 0;
}

int firmware_clock_session_recover_close(
  struct firmware_clock_session_s *session)
{
  unsigned int index = index_of(session->clock_id);

  assert(session->acquired && session->fault);
  event(index == 0u ? EV_RECOVER13 : EV_RECOVER14);
  if (g_fail_recover[index])
    {
      g_fail_recover[index] = false;
      return -EIO;
    }
  g_hz[index] = session->original_hz;
  session->current_hz = session->original_hz;
  session->acquired = false;
  session->fault = false;
  g_session_acquired[index] = false;
  return 0;
}

int firmware_clock_get_state(struct firmware_clock_s *clock,
                             unsigned int clock_id, bool *enabled)
{
  unsigned int index = index_of(clock_id);
  assert(clock != NULL && clock->mailbox_base == g_clock.mailbox_base);
  event(index == 0u ? EV_GET_STATE13 : EV_GET_STATE14);
  if (g_fail_get_state[index])
    {
      return -EIO;
    }
  *enabled = g_enabled[index];
  return 0;
}

int firmware_clock_set_state(struct firmware_clock_s *clock,
                             unsigned int clock_id, bool enabled,
                             bool *actual)
{
  unsigned int index = index_of(clock_id);
  assert(clock != NULL && clock->mailbox_base == g_clock.mailbox_base);
  event(index == 0u ? EV_SET_STATE13 : EV_SET_STATE14);
  if (g_fail_set_state[index])
    {
      return -EIO;
    }
  g_enabled[index] = enabled;
  *actual = enabled;
  return 0;
}

static void reset_model(void)
{
  g_clock.mailbox_base = UINT32_C(0xfe00b880);
  g_clock.mailbox_bus_address = UINT32_C(0xfe00b880);
  g_hz[0] = UINT32_C(27000000);
  g_hz[1] = UINT32_C(75000000);
  g_max[0] = UINT32_C(700000000);
  g_max[1] = UINT32_C(400000000);
  g_enabled[0] = false;
  g_enabled[1] = false;
  g_session_acquired[0] = false;
  g_session_acquired[1] = false;
  g_clamp = false;
  g_fail_limits = false;
  memset(g_fail_acquire, 0, sizeof(g_fail_acquire));
  memset(g_fail_get_state, 0, sizeof(g_fail_get_state));
  memset(g_fail_set_rate, 0, sizeof(g_fail_set_rate));
  memset(g_fail_set_state, 0, sizeof(g_fail_set_state));
  memset(g_fail_release, 0, sizeof(g_fail_release));
  memset(g_fail_recover, 0, sizeof(g_fail_recover));
  g_event_count = 0u;
  g_interrupt = false;
}

static void start_ok(struct raspi4b_hdmi_clocks_s *clocks,
                     uint32_t pixel_hz)
{
  reset_model();
  memset(clocks, 0, sizeof(*clocks));
  assert(raspi4b_hdmi_clocks_initialize(clocks, 0u, &g_clock) == 0);
  assert(raspi4b_hdmi_clocks_start(clocks, pixel_hz) == 0);
}

static void test_start_stop(void)
{
  struct raspi4b_hdmi_clocks_s clocks;

  start_ok(&clocks, UINT32_C(25000000));
  assert(g_hz[0] == UINT32_C(120000000) && g_hz[1] == UINT32_C(75000000));
  assert(g_enabled[0] && g_enabled[1] && g_session_acquired[0] &&
         g_session_acquired[1] && !clocks.fault);
  assert(raspi4b_hdmi_clocks_stop(&clocks) == 0);
  assert(g_hz[0] == UINT32_C(27000000) &&
         g_hz[1] == UINT32_C(75000000) && !g_enabled[0] &&
         !g_enabled[1] && !g_session_acquired[0] &&
         !g_session_acquired[1]);
  assert(raspi4b_hdmi_clocks_close(&clocks) == 0);

  reset_model();
  g_enabled[0] = g_enabled[1] = true;
  g_hz[0] = UINT32_C(300000000);
  g_hz[1] = UINT32_C(150000000);
  memset(&clocks, 0, sizeof(clocks));
  assert(raspi4b_hdmi_clocks_initialize(&clocks, 0u, &g_clock) == 0);
  assert(raspi4b_hdmi_clocks_start(&clocks, UINT32_C(148500000)) == 0);
  assert(g_hz[0] == UINT32_C(149985000) &&
         g_hz[1] == UINT32_C(75000000));
  {
    unsigned int first = g_event_count;

  assert(raspi4b_hdmi_clocks_stop(&clocks) == 0);
    assert(g_event_count - first == 10u &&
           g_events[first] == EV_GET_STATE14 &&
           g_events[first + 1u] == EV_SET_STATE14 &&
           g_events[first + 2u] == EV_GET_STATE13 &&
           g_events[first + 3u] == EV_SET_STATE13 &&
           g_events[first + 4u] == EV_SET_RATE14 &&
           g_events[first + 5u] == EV_SET_RATE13 &&
           g_events[first + 6u] == EV_SET_STATE14 &&
           g_events[first + 7u] == EV_SET_STATE13 &&
           g_events[first + 8u] == EV_RESTORE14 &&
           g_events[first + 9u] == EV_RESTORE13);
  }
  assert(g_hz[0] == UINT32_C(300000000) &&
         g_hz[1] == UINT32_C(150000000) && g_enabled[0] && g_enabled[1]);
  assert(raspi4b_hdmi_clocks_close(&clocks) == 0);
}

static void expect_recover(struct raspi4b_hdmi_clocks_s *clocks)
{
  assert(clocks->fault);
  assert(raspi4b_hdmi_clocks_recover_close(clocks) == 0);
  assert(!clocks->fault && !g_session_acquired[0] &&
         !g_session_acquired[1] && !g_enabled[0] && !g_enabled[1] &&
         g_hz[0] == UINT32_C(27000000) &&
         g_hz[1] == UINT32_C(75000000));
}

static void test_failures(void)
{
  struct raspi4b_hdmi_clocks_s clocks;

  reset_model();
  memset(&clocks, 0, sizeof(clocks));
  assert(raspi4b_hdmi_clocks_initialize(&clocks, 0u, &g_clock) == 0);
  g_max[0] = UINT32_C(100000000);
  assert(raspi4b_hdmi_clocks_start(&clocks, UINT32_C(25000000)) ==
         -ERANGE);
  assert(g_event_count == 0u && !clocks.fault);

  reset_model();
  g_hz[0] = 0u;
  memset(&clocks, 0, sizeof(clocks));
  assert(raspi4b_hdmi_clocks_initialize(&clocks, 0u, &g_clock) == 0);
  assert(raspi4b_hdmi_clocks_start(&clocks, UINT32_C(25000000)) ==
         -ERANGE);
  assert(g_event_count == 0u);

  reset_model();
  g_fail_acquire[1] = true;
  memset(&clocks, 0, sizeof(clocks));
  assert(raspi4b_hdmi_clocks_initialize(&clocks, 0u, &g_clock) == 0);
  assert(raspi4b_hdmi_clocks_start(&clocks, UINT32_C(25000000)) == -EIO);
  g_fail_acquire[1] = false;
  expect_recover(&clocks);

  reset_model();
  g_fail_get_state[1] = true;
  memset(&clocks, 0, sizeof(clocks));
  assert(raspi4b_hdmi_clocks_initialize(&clocks, 0u, &g_clock) == 0);
  assert(raspi4b_hdmi_clocks_start(&clocks, UINT32_C(25000000)) == -EIO);
  g_fail_get_state[1] = false;
  expect_recover(&clocks);

  reset_model();
  g_fail_set_rate[1] = true;
  memset(&clocks, 0, sizeof(clocks));
  assert(raspi4b_hdmi_clocks_initialize(&clocks, 0u, &g_clock) == 0);
  assert(raspi4b_hdmi_clocks_start(&clocks, UINT32_C(25000000)) == -EIO);
  g_fail_set_rate[1] = false;
  g_fail_recover[1] = true;
  assert(raspi4b_hdmi_clocks_recover_close(&clocks) == -EIO);
  assert(clocks.fault);
  expect_recover(&clocks);

  reset_model();
  g_clamp = true;
  memset(&clocks, 0, sizeof(clocks));
  assert(raspi4b_hdmi_clocks_initialize(&clocks, 0u, &g_clock) == 0);
  assert(raspi4b_hdmi_clocks_start(&clocks, UINT32_C(25000000)) ==
         -EUCLEAN);
  g_clamp = false;
  expect_recover(&clocks);

  reset_model();
  g_fail_set_state[1] = true;
  memset(&clocks, 0, sizeof(clocks));
  assert(raspi4b_hdmi_clocks_initialize(&clocks, 0u, &g_clock) == 0);
  assert(raspi4b_hdmi_clocks_start(&clocks, UINT32_C(25000000)) == -EIO);
  g_fail_set_state[1] = false;
  expect_recover(&clocks);

  start_ok(&clocks, UINT32_C(25000000));
  g_fail_release[1] = true;
  assert(raspi4b_hdmi_clocks_stop(&clocks) == -EIO);
  assert(clocks.fault);
  expect_recover(&clocks);
}

static void test_interrupt_rejection(void)
{
  struct raspi4b_hdmi_clocks_s clocks;

  reset_model();
  memset(&clocks, 0, sizeof(clocks));
  assert(raspi4b_hdmi_clocks_initialize(&clocks, 2u, &g_clock) == -EINVAL);
  assert(raspi4b_hdmi_clocks_initialize(&clocks, 0u, &g_clock) == 0);
  g_interrupt = true;
  assert(raspi4b_hdmi_clocks_start(&clocks, UINT32_C(25000000)) ==
         -EPERM);
  assert(raspi4b_hdmi_clocks_recover_close(&clocks) == -EPERM);
  assert(raspi4b_hdmi_clocks_close(&clocks) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hdmi_clocks_close(&clocks) == 0);
}

int main(void)
{
  reset_model();
  test_start_stop();
  test_failures();
  test_interrupt_rejection();
  puts("Pi 4B HDMI HSM/BVB clock session tests passed.");
  return 0;
}
