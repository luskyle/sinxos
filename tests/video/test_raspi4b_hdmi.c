/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_hdmi.h"

enum event_e { EV_CLOCK_INIT, EV_CLOCK_ACQUIRE, EV_CLOCK_SET, EV_CLOCK_RATE,
               EV_READ_REV, EV_READ_HPD, EV_CLOCK_RESTORE, EV_CLOCK_RECOVER };

static struct raspi4b_hdmi_resources_s g_resources;
static struct firmware_clock_s g_clock;
static uint32_t g_rev;
static uint32_t g_hotplug;
static uint32_t g_rate;
static bool g_enabled;
static bool g_interrupt;
static bool g_fail_init;
static bool g_fail_acquire;
static bool g_fail_set;
static bool g_fail_rate;
static bool g_fail_restore;
static bool g_fail_recover;
static bool g_fail_read;
static unsigned int g_event_count;
static enum event_e g_events[64];
static unsigned int g_reads;

static void event(enum event_e value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = value;
}

bool up_interrupt_context(void)
{
  return g_interrupt;
}

const char *fdt_get(void)
{
  return (const char *)1;
}

uint32_t fdt_get_size(void)
{
  return 0u;
}

uint32_t getreg32(unsigned long address)
{
  uintptr_t hdmi = g_resources.port[0].window[0].base;

  assert(address == hdmi || address == hdmi + 0x1a8u);
  g_reads++;
  if (g_fail_read)
    {
      return UINT32_MAX;
    }
  if (address == hdmi)
    {
      event(EV_READ_REV);
      return g_rev;
    }
  event(EV_READ_HPD);
  return g_hotplug;
}

int raspi4b_hdmi_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_hdmi_resources_s *resources)
{
  (void)fdt;
  (void)fdt_size;
  assert(resources != NULL);
  *resources = g_resources;
  return 0;
}

int raspi4b_clock_firmware_provider(struct firmware_clock_s *provider)
{
  assert(provider != NULL);
  *provider = g_clock;
  return 0;
}

int firmware_clock_state_session_initialize(
  struct firmware_clock_state_session_s *session,
  const struct firmware_clock_s *clock, unsigned int clock_id)
{
  assert(session != NULL && clock != NULL && clock_id == 13u &&
         session->identity == NULL);
  event(EV_CLOCK_INIT);
  if (g_fail_init)
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->identity = session;
  session->clock = *clock;
  session->clock_id = clock_id;
  session->ready = true;
  return 0;
}

int firmware_clock_state_session_acquire(
  struct firmware_clock_state_session_s *session)
{
  assert(session != NULL && session->identity == session);
  event(EV_CLOCK_ACQUIRE);
  if (g_fail_acquire)
    {
      return -EIO;
    }
  session->original_enabled = g_enabled;
  session->current_enabled = g_enabled;
  session->acquired = true;
  return 0;
}

int firmware_clock_state_session_set(
  struct firmware_clock_state_session_s *session, bool enabled)
{
  assert(session != NULL && session->acquired);
  event(EV_CLOCK_SET);
  if (g_fail_set)
    {
      session->fault = true;
      return -EIO;
    }
  session->current_enabled = enabled;
  g_enabled = enabled;
  return 0;
}

int firmware_clock_get_rate(struct firmware_clock_s *clock,
                            unsigned int clock_id, uint32_t *rate)
{
  assert(clock != NULL && clock_id == 13u && rate != NULL);
  event(EV_CLOCK_RATE);
  if (g_fail_rate)
    {
      return -EIO;
    }
  *rate = g_rate;
  return 0;
}

int firmware_clock_state_session_restore(
  struct firmware_clock_state_session_s *session)
{
  assert(session != NULL && session->acquired && !session->fault);
  event(EV_CLOCK_RESTORE);
  if (g_fail_restore)
    {
      g_fail_restore = false;
      session->fault = true;
      return -EIO;
    }
  g_enabled = session->original_enabled;
  session->current_enabled = session->original_enabled;
  session->acquired = false;
  return 0;
}

int firmware_clock_state_session_recover_close(
  struct firmware_clock_state_session_s *session)
{
  assert(session != NULL && session->acquired && session->fault);
  event(EV_CLOCK_RECOVER);
  if (g_fail_recover)
    {
      g_fail_recover = false;
      return -EIO;
    }
  g_enabled = session->original_enabled;
  session->current_enabled = session->original_enabled;
  session->acquired = false;
  session->fault = false;
  return 0;
}

static void reset_model(void)
{
  static const uint32_t sizes[BCM2711_HDMI_WINDOW_COUNT] =
  {
    0x300u, 0x200u, 0x80u, 0x80u, 0x200u, 0x400u, 0x80u, 0x100u,
    0x100u, 0x30u
  };
  unsigned int index;

  memset(&g_resources, 0, sizeof(g_resources));
  g_resources.port[0].present = true;
  g_resources.port[0].active = true;
  for (index = 0; index < BCM2711_HDMI_WINDOW_COUNT; index++)
    {
      g_resources.port[0].window[index].base =
        UINT32_C(0xfef00700) + index * 0x1000u;
      g_resources.port[0].window[index].size = sizes[index];
    }
  g_resources.port[0].window[0].base = UINT32_C(0xfef00700);
  g_resources.port[0].window[0].size = 0x300u;
  g_clock.mailbox_base = UINT32_C(0xfe00b880);
  g_clock.mailbox_bus_address = UINT32_C(0xfe00b880);
  g_rev = UINT32_C(0x27110001);
  g_hotplug = 1u;
  g_rate = UINT32_C(27000000);
  g_enabled = false;
  g_interrupt = false;
  g_fail_init = false;
  g_fail_acquire = false;
  g_fail_set = false;
  g_fail_rate = false;
  g_fail_restore = false;
  g_fail_recover = false;
  g_fail_read = false;
  g_event_count = 0u;
  g_reads = 0u;
}

static void bind_ok(struct raspi4b_hdmi_s *session)
{
  memset(session, 0, sizeof(*session));
  assert(raspi4b_hdmi_bind(session, &g_resources, 0u, &g_clock) == 0);
  assert(session->identity == session && session->ready &&
         !session->clock_initialized && !session->clock_acquired &&
         !session->fault && g_event_count == 0u && g_reads == 0u);
}

static void test_bind_and_native_offsets(void)
{
  struct bcm2711_hdmi_ops_s ops;
  struct raspi4b_hdmi_resources_s bad;
  struct raspi4b_hdmi_s session;
  uint32_t value;

  reset_model();
  memset(&session, 0, sizeof(session));
  assert(raspi4b_hdmi_bind(NULL, &g_resources, 0u, &g_clock) == -EINVAL);
  assert(raspi4b_hdmi_bind(&session, NULL, 0u, &g_clock) == -EINVAL);
  assert(raspi4b_hdmi_bind(&session, &g_resources, 0u, NULL) == -EINVAL);
  assert(raspi4b_hdmi_bind(&session, &g_resources, 2u, &g_clock) == -EINVAL);
  bad = g_resources;
  bad.port[0].active = false;
  assert(raspi4b_hdmi_bind(&session, &bad, 0u, &g_clock) == -ENODEV);
  bad = g_resources;
  bad.port[0].window[3].base = 0u;
  assert(raspi4b_hdmi_bind(&session, &bad, 0u, &g_clock) == -ENODEV);
  bind_ok(&session);
  assert(raspi4b_hdmi_bind(&session, &g_resources, 0u, &g_clock) ==
         -EBUSY);
  ops = session.controller.ops;
  assert(ops.read32(ops.context, BCM2711_HDMI_WINDOW_HDMI,
                    session.base[0], 0u, &value) == 0);
  assert(ops.read32(ops.context, BCM2711_HDMI_WINDOW_DVP,
                    session.base[0], 0u, &value) == -EINVAL);
  assert(ops.read32(ops.context, BCM2711_HDMI_WINDOW_HDMI,
                    session.base[0], 0x10u, &value) == -EINVAL);
  g_fail_read = true;
  assert(ops.read32(ops.context, BCM2711_HDMI_WINDOW_HDMI,
                    session.base[0], 0u, &value) == -EIO);
  g_fail_read = false;
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  memset(&session, 0, sizeof(session));
  g_resources.port[0].active = false;
  assert(raspi4b_hdmi_initialize(&session, 0u) == -ENODEV);
  assert(g_event_count == 0u && g_reads == 0u);
  g_resources.port[0].active = true;
  assert(raspi4b_hdmi_initialize(&session, 0u) == 0);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_observe_and_clock_restore(void)
{
  struct bcm2711_hdmi_status_s status;
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hdmi_observe(&session, &status) == 0);
  assert(status.observed && status.core_revision == g_rev &&
         status.connected && g_event_count == 7u);
  assert(g_events[0] == EV_CLOCK_INIT && g_events[1] == EV_CLOCK_ACQUIRE &&
         g_events[2] == EV_CLOCK_SET && g_events[3] == EV_CLOCK_RATE &&
         g_events[4] == EV_READ_REV && g_events[5] == EV_READ_HPD &&
         g_events[6] == EV_CLOCK_RESTORE);
  assert(!session.clock_initialized && !session.clock_acquired &&
         !g_enabled && !session.fault);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  g_enabled = true;
  g_hotplug = 0u;
  bind_ok(&session);
  assert(raspi4b_hdmi_observe(&session, &status) == 0);
  assert(!status.connected && g_enabled);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_clock_and_read_failures(void)
{
  struct bcm2711_hdmi_status_s status;
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  g_rate = 0u;
  assert(raspi4b_hdmi_observe(&session, &status) == -EINVAL);
  assert(g_reads == 0u && !session.clock_acquired && !g_enabled &&
         !session.fault);

  reset_model();
  bind_ok(&session);
  g_fail_read = true;
  assert(raspi4b_hdmi_observe(&session, &status) == -EIO);
  assert(!session.clock_acquired && !g_enabled && !session.fault);

  reset_model();
  bind_ok(&session);
  g_fail_set = true;
  assert(raspi4b_hdmi_observe(&session, &status) == -EIO);
  assert(!session.fault && !session.clock_acquired &&
         g_events[g_event_count - 1u] == EV_CLOCK_RECOVER);
  g_fail_set = false;
  assert(raspi4b_hdmi_observe(&session, &status) == 0);

  reset_model();
  bind_ok(&session);
  g_fail_restore = true;
  assert(raspi4b_hdmi_observe(&session, &status) == -EIO);
  assert(session.fault && session.clock_acquired);
  assert(raspi4b_hdmi_close(&session) == -EUCLEAN);
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(!session.fault && !session.clock_acquired && !g_enabled);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_fail_restore = true;
  assert(raspi4b_hdmi_observe(&session, &status) == -EIO);
  g_fail_recover = true;
  assert(raspi4b_hdmi_recover_close(&session) == -EIO);
  assert(session.fault && session.clock_acquired);
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_interrupt_rejection(void)
{
  struct bcm2711_hdmi_status_s status;
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  g_interrupt = true;
  assert(raspi4b_hdmi_observe(&session, &status) == -EPERM);
  assert(raspi4b_hdmi_recover_close(&session) == -EPERM);
  assert(raspi4b_hdmi_close(&session) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hdmi_close(&session) == 0);
}

int main(void)
{
  reset_model();
  test_bind_and_native_offsets();
  test_observe_and_clock_restore();
  test_clock_and_read_failures();
  test_interrupt_rejection();
  puts("Pi 4B HDMI observation/clock session tests passed.");
  return 0;
}
