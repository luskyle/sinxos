/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_vec.h"

#define BASE RASPI4B_VEC_CPU_BASE
#define REGISTERS RASPI4B_VEC_WINDOW_SIZE
#define WSE_RESET 0x0c0u
#define CFG       0x208u
#define DAC_MISC  0x214u

enum event_e
{
  EVENT_POWER_ON,
  EVENT_POWER_RESTORE,
  EVENT_CLOCK_RATE,
  EVENT_CLOCK_ENABLE,
  EVENT_CLOCK_DISABLE,
  EVENT_CLOCK_RELEASE,
  EVENT_CLOCK_RECOVER,
  EVENT_VEC_WRITE
};

static uint32_t g_regs[REGISTERS / 4u];
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_skip_write;
static unsigned int g_fail_read_once;
static unsigned int g_event_count;
static unsigned int g_event_kind[128];
static uint32_t g_event_value[128];
static uint32_t g_clock_hz;
static uint32_t g_clock_minimum_hz;
static uint32_t g_clock_maximum_hz;
static uint32_t g_clamp_hz;
static bool g_clock_enabled;
static bool g_power_on;
static bool g_interrupt;
static bool g_clock_acquired;
static bool g_fail_limits;
static bool g_fail_clock_init;
static bool g_fail_clock_acquire;
static bool g_fail_clock_get_state_once;
static bool g_fail_clock_rate_once;
static bool g_fail_clock_enable_once;
static bool g_fail_clock_disable_once;
static bool g_fail_clock_restore_rate_once;
static bool g_fail_clock_release_once;
static bool g_fail_clock_recover_once;
static bool g_fail_clock_original_enable_once;
static bool g_fail_power_init;
static bool g_fail_power_set_once;
static bool g_fail_power_close_once;
static bool g_fail_power_recover_once;
static unsigned int g_provider_calls;
static unsigned int g_power_provider_calls;
static struct raspi4b_vec_resources_s g_resource;
static struct raspi_firmware_power_s g_power_provider;

static void record(enum event_e kind, uint32_t value)
{
  assert(g_event_count < sizeof(g_event_kind) / sizeof(g_event_kind[0]));
  g_event_kind[g_event_count] = kind;
  g_event_value[g_event_count] = value;
  g_event_count++;
}

static unsigned int event_index(enum event_e kind, uint32_t value,
                                bool match_value)
{
  unsigned int index;

  for (index = 0; index < g_event_count; index++)
    {
      if (g_event_kind[index] == kind &&
          (!match_value || g_event_value[index] == value))
        {
          return index;
        }
    }
  assert(false);
  return g_event_count;
}

uint32_t getreg32(unsigned long address)
{
  uint32_t offset;

  assert(address >= BASE && address < BASE + REGISTERS &&
         ((address - BASE) & 3u) == 0u);
  g_reads++;
  if (g_fail_read_once != 0u && g_reads == g_fail_read_once)
    {
      g_fail_read_once = 0u;
      return UINT32_MAX;
    }
  offset = (uint32_t)(address - BASE);
  return g_regs[offset / 4u];
}

void putreg32(uint32_t value, unsigned long address)
{
  uint32_t offset;

  assert(address >= BASE && address < BASE + REGISTERS &&
         ((address - BASE) & 3u) == 0u);
  g_writes++;
  offset = (uint32_t)(address - BASE);
  record(EVENT_VEC_WRITE, offset);
  if (g_skip_write != 0u && g_writes == g_skip_write)
    {
      return;
    }
  g_regs[offset / 4u] = value;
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

int raspi4b_vec_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_vec_resources_s *resources)
{
  (void)fdt;
  (void)fdt_size;
  assert(resources != NULL);
  *resources = g_resource;
  return 0;
}

int raspi4b_clock_firmware_provider(struct firmware_clock_s *provider)
{
  g_provider_calls++;
  assert(provider != NULL);
  provider->mailbox_base = UINT32_C(0xfe00b880);
  provider->mailbox_bus_address = UINT32_C(0xfe00b880);
  return 0;
}

struct raspi_firmware_power_s *raspi4b_pm_firmware_power(void)
{
  g_power_provider_calls++;
  return &g_power_provider;
}

int firmware_clock_get_limits(struct firmware_clock_s *clock,
                              unsigned int clock_id,
                              struct firmware_clock_limits_s *limits)
{
  assert(clock != NULL && clock->mailbox_base == UINT32_C(0xfe00b880));
  assert(clock_id == RASPI4B_VEC_CLOCK_ID && limits != NULL);
  if (g_fail_limits)
    {
      return -EIO;
    }
  limits->minimum_hz = g_clock_minimum_hz;
  limits->configured_hz = g_clock_hz;
  limits->maximum_hz = g_clock_maximum_hz;
  return 0;
}

int firmware_clock_session_initialize(
  struct firmware_clock_session_s *session,
  const struct firmware_clock_s *clock, unsigned int clock_id,
  uint32_t minimum_hz, uint32_t maximum_hz)
{
  assert(session != NULL && clock != NULL && session->identity == NULL);
  assert(clock_id == RASPI4B_VEC_CLOCK_ID && minimum_hz != 0u &&
         minimum_hz <= maximum_hz);
  if (g_fail_clock_init)
    {
      return -EIO;
    }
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
  assert(session != NULL && session->identity == session);
  if (g_fail_clock_acquire)
    {
      return -EIO;
    }
  assert(g_clock_hz >= session->minimum_hz &&
         g_clock_hz <= session->maximum_hz);
  assert(!g_clock_acquired);
  g_clock_acquired = true;
  session->acquired = true;
  session->original_hz = g_clock_hz;
  session->current_hz = g_clock_hz;
  return 0;
}

int firmware_clock_session_set_rate(struct firmware_clock_session_s *session,
                                    uint32_t requested_hz,
                                    uint32_t *actual_hz)
{
  bool restore = requested_hz == session->original_hz;

  assert(session != NULL && session->acquired && actual_hz != NULL);
  assert(requested_hz >= session->minimum_hz &&
         requested_hz <= session->maximum_hz);
  if ((restore && g_fail_clock_restore_rate_once) ||
      (!restore && g_fail_clock_rate_once))
    {
      if (restore)
        {
          g_fail_clock_restore_rate_once = false;
        }
      else
        {
          g_fail_clock_rate_once = false;
        }
      session->fault = true;
      return -EIO;
    }
  *actual_hz = g_clamp_hz != 0u ? g_clamp_hz : requested_hz;
  g_clock_hz = *actual_hz;
  session->current_hz = *actual_hz;
  record(EVENT_CLOCK_RATE, *actual_hz);
  return 0;
}

int firmware_clock_session_release(
  struct firmware_clock_session_s *session)
{
  assert(session != NULL && session->acquired);
  if (g_fail_clock_release_once)
    {
      g_fail_clock_release_once = false;
      session->fault = true;
      return -EIO;
    }
  g_clock_hz = session->original_hz;
  session->current_hz = session->original_hz;
  session->acquired = false;
  g_clock_acquired = false;
  record(EVENT_CLOCK_RELEASE, session->original_hz);
  return 0;
}

int firmware_clock_session_recover_close(
  struct firmware_clock_session_s *session)
{
  assert(session != NULL && session->acquired && session->fault);
  record(EVENT_CLOCK_RECOVER, session->original_hz);
  if (g_fail_clock_recover_once)
    {
      g_fail_clock_recover_once = false;
      return -EIO;
    }
  g_clock_hz = session->original_hz;
  session->current_hz = session->original_hz;
  session->acquired = false;
  session->fault = false;
  g_clock_acquired = false;
  return 0;
}

int firmware_clock_get_state(struct firmware_clock_s *clock,
                             unsigned int clock_id, bool *enabled)
{
  assert(clock != NULL && clock_id == RASPI4B_VEC_CLOCK_ID &&
         enabled != NULL);
  if (g_fail_clock_get_state_once)
    {
      g_fail_clock_get_state_once = false;
      return -EIO;
    }
  *enabled = g_clock_enabled;
  return 0;
}

int firmware_clock_set_state(struct firmware_clock_s *clock,
                             unsigned int clock_id, bool enabled,
                             bool *actual_enabled)
{
  assert(clock != NULL && clock_id == RASPI4B_VEC_CLOCK_ID &&
         actual_enabled != NULL);
  if ((enabled && g_fail_clock_enable_once) ||
      (!enabled && g_fail_clock_disable_once) ||
      (enabled && g_fail_clock_original_enable_once && !g_clock_acquired))
    {
      if (enabled && g_fail_clock_enable_once && g_clock_acquired &&
          g_clock_hz == RASPI4B_VEC_CLOCK_HZ && !g_clock_enabled)
        {
          g_fail_clock_enable_once = false;
        }
      else if (!enabled && g_fail_clock_disable_once)
        {
          g_fail_clock_disable_once = false;
        }
      else
        {
          g_fail_clock_original_enable_once = false;
        }
      return -EIO;
    }
  record(enabled ? EVENT_CLOCK_ENABLE : EVENT_CLOCK_DISABLE,
         enabled ? 1u : 0u);
  g_clock_enabled = enabled;
  *actual_enabled = enabled;
  return 0;
}

int raspi_firmware_power_session_initialize(
  struct raspi_firmware_power_session_s *session,
  const struct raspi_firmware_power_s *power,
  uint32_t allowed_mask, unsigned int domain)
{
  assert(session != NULL && power == &g_power_provider &&
         allowed_mask == (UINT32_C(1) << 7) && domain == 7u &&
         session->identity == NULL);
  if (g_fail_power_init)
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->power = *power;
  session->allowed_mask = allowed_mask;
  session->domain = domain;
  session->original_on = g_power_on;
  session->current_on = g_power_on;
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi_firmware_power_session_set(
  struct raspi_firmware_power_session_s *session, bool on)
{
  assert(session != NULL && session->identity == session && session->ready);
  if (g_fail_power_set_once)
    {
      g_fail_power_set_once = false;
      session->fault = true;
      return -EIO;
    }
  if (!on || !g_power_on)
    {
      record(EVENT_POWER_ON, on ? 1u : 0u);
    }
  g_power_on = on;
  session->current_on = on;
  return 0;
}

int raspi_firmware_power_session_close(
  struct raspi_firmware_power_session_s *session)
{
  assert(session != NULL && session->identity == session && !session->fault);
  if (g_fail_power_close_once)
    {
      g_fail_power_close_once = false;
      session->fault = true;
      return -EIO;
    }
  g_power_on = session->original_on;
  session->current_on = session->original_on;
  record(EVENT_POWER_RESTORE, g_power_on ? 1u : 0u);
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi_firmware_power_session_recover_close(
  struct raspi_firmware_power_session_s *session)
{
  assert(session != NULL && session->identity == session);
  if (g_fail_power_recover_once)
    {
      g_fail_power_recover_once = false;
      return -EIO;
    }
  g_power_on = session->original_on;
  session->current_on = session->original_on;
  session->fault = false;
  record(EVENT_POWER_RESTORE, g_power_on ? 1u : 0u);
  memset(session, 0, sizeof(*session));
  return 0;
}

static void reset_model(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_reads = 0u;
  g_writes = 0u;
  g_skip_write = 0u;
  g_fail_read_once = 0u;
  g_event_count = 0u;
  memset(g_event_kind, 0, sizeof(g_event_kind));
  memset(g_event_value, 0, sizeof(g_event_value));
  g_clock_hz = RASPI4B_VEC_CLOCK_HZ;
  g_clock_minimum_hz = UINT32_C(1000000);
  g_clock_maximum_hz = UINT32_C(300000000);
  g_clamp_hz = 0u;
  g_clock_enabled = false;
  g_power_on = false;
  g_interrupt = false;
  g_clock_acquired = false;
  g_fail_limits = false;
  g_fail_clock_init = false;
  g_fail_clock_acquire = false;
  g_fail_clock_get_state_once = false;
  g_fail_clock_rate_once = false;
  g_fail_clock_enable_once = false;
  g_fail_clock_disable_once = false;
  g_fail_clock_restore_rate_once = false;
  g_fail_clock_release_once = false;
  g_fail_clock_recover_once = false;
  g_fail_clock_original_enable_once = false;
  g_fail_power_init = false;
  g_fail_power_set_once = false;
  g_fail_power_close_once = false;
  g_fail_power_recover_once = false;
  g_provider_calls = 0u;
  g_power_provider_calls = 0u;
  g_resource = (struct raspi4b_vec_resources_s)
  {
    true, true, 17, BASE, REGISTERS, RASPI4B_VEC_IRQ,
    RASPI4B_VEC_CLOCK_ID, RASPI4B_VEC_POWER_DOMAIN
  };
}

static struct firmware_clock_s make_clock(void)
{
  struct firmware_clock_s clock = { 0xfe00b880u, 0xfe00b880u };
  return clock;
}

static struct bcm2711_vec_timing_s make_timing(void)
{
  struct bcm2711_vec_timing_s timing =
  {
    640u, 656u, 752u, 858u, 240u, 241u, 244u, 262u, false
  };
  return timing;
}

static void bind_ok(struct raspi4b_vec_s *session)
{
  struct firmware_clock_s clock = make_clock();

  memset(session, 0, sizeof(*session));
  assert(raspi4b_vec_bind(session, &g_resource, &clock,
                          &g_power_provider) == 0);
  assert(session->identity == session && session->ready &&
         !session->power_initialized && !session->clock_initialized &&
         !session->clock_acquired && !session->fault &&
         g_reads == 0u && g_writes == 0u && g_provider_calls == 0u);
}

static void test_bind_initialize_and_window(void)
{
  struct raspi4b_vec_resources_s bad;
  struct firmware_clock_s clock = make_clock();
  struct raspi4b_vec_s session;
  struct bcm2711_vec_ops_s ops;
  uint32_t value;

  reset_model();
  memset(&session, 0, sizeof(session));
  assert(raspi4b_vec_bind(NULL, &g_resource, &clock,
                          &g_power_provider) == -EINVAL);
  assert(raspi4b_vec_bind(&session, NULL, &clock,
                          &g_power_provider) == -EINVAL);
  assert(raspi4b_vec_bind(&session, &g_resource, NULL,
                          &g_power_provider) == -EINVAL);
  assert(raspi4b_vec_bind(&session, &g_resource, &clock, NULL) ==
         -EINVAL);
  bad = g_resource;
  bad.active = false;
  assert(raspi4b_vec_bind(&session, &bad, &clock,
                          &g_power_provider) == -ENODEV);
  bad = g_resource;
  bad.base++;
  assert(raspi4b_vec_bind(&session, &bad, &clock,
                          &g_power_provider) == -ENODEV);
  bad = g_resource;
  bad.clock_id = 14u;
  assert(raspi4b_vec_bind(&session, &bad, &clock,
                          &g_power_provider) == -ENODEV);
  bind_ok(&session);
  assert(raspi4b_vec_bind(&session, &g_resource, &clock,
                          &g_power_provider) == -EBUSY);

  ops = session.controller.ops;
  assert(ops.read32(ops.context, BASE, WSE_RESET, &value) == 0);
  assert(ops.read32(ops.context, BASE, 0x000u, &value) == -EINVAL);
  assert(ops.read32(ops.context, BASE, 0x20cu, &value) == -EINVAL);
  assert(ops.read32(ops.context, BASE, 0xc8u, &value) == -EINVAL);
  assert(ops.read32(ops.context, BASE + 4u, WSE_RESET, &value) ==
         -EINVAL);
  assert(ops.read32(ops.context, BASE, 0x0c2u, &value) == -EINVAL);
  assert(ops.read32(ops.context, BASE, REGISTERS, &value) == -EINVAL);
  assert(ops.write32(ops.context, BASE, DAC_MISC, 0u) == 0);
  assert(ops.write32(ops.context, BASE, 0x20cu, 0u) == -EINVAL);
  g_fail_read_once = g_reads + 1u;
  assert(ops.read32(ops.context, BASE, WSE_RESET, &value) == -EIO);
  assert(raspi4b_vec_close(&session) == 0 && session.identity == NULL);

  reset_model();
  memset(&session, 0, sizeof(session));
  g_resource.active = false;
  assert(raspi4b_vec_initialize(&session) == -ENODEV);
  assert(g_provider_calls == 0u && g_power_provider_calls == 0u &&
         g_reads == 0u && g_writes == 0u);
  g_resource.active = true;
  assert(raspi4b_vec_initialize(&session) == 0);
  assert(g_provider_calls == 1u && g_power_provider_calls == 1u &&
         session.ready && g_reads == 0u && g_writes == 0u);
  assert(raspi4b_vec_close(&session) == 0);
}

static void test_start_stop_and_order(void)
{
  struct bcm2711_vec_timing_s timing = make_timing();
  struct raspi4b_vec_s session;
  unsigned int vec;
  unsigned int power;
  unsigned int rate;
  unsigned int enable;
  unsigned int disable;
  unsigned int restore;

  reset_model();
  g_clock_hz = UINT32_C(50000000);
  g_clock_enabled = false;
  g_power_on = false;
  bind_ok(&session);
  assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) == 0);
  assert(session.clock_minimum_hz == UINT32_C(50000000) &&
         session.clock_maximum_hz == RASPI4B_VEC_CLOCK_HZ &&
         session.clock_original_hz == UINT32_C(50000000) &&
         session.clock_session.current_hz == RASPI4B_VEC_CLOCK_HZ &&
         g_clock_hz == RASPI4B_VEC_CLOCK_HZ && g_clock_enabled &&
         g_power_on && session.power_initialized &&
         session.clock_acquired && session.clock_touched &&
         session.controller.active && session.controller.configured &&
         !session.fault);
  power = event_index(EVENT_POWER_ON, 1u, true);
  rate = event_index(EVENT_CLOCK_RATE, RASPI4B_VEC_CLOCK_HZ, true);
  enable = event_index(EVENT_CLOCK_ENABLE, 1u, true);
  vec = event_index(EVENT_VEC_WRITE, WSE_RESET, true);
  assert(power < rate && rate < enable && enable < vec);
  assert((g_regs[CFG / 4u] & (UINT32_C(1) << 3)) != 0u);

  g_event_count = 0u;
  assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) == -EBUSY);
  assert(g_event_count == 0u);
  assert(raspi4b_vec_stop(&session) == 0);
  vec = event_index(EVENT_VEC_WRITE, CFG, true);
  disable = event_index(EVENT_CLOCK_DISABLE, 0u, true);
  restore = event_index(EVENT_CLOCK_RATE, UINT32_C(50000000), true);
  power = event_index(EVENT_POWER_RESTORE, 0u, true);
  assert(vec < disable && disable < restore && restore < power);
  assert(g_clock_hz == UINT32_C(50000000) && !g_clock_enabled &&
         !g_power_on && !session.clock_acquired &&
         !session.power_initialized && !session.controller.active);
  assert(raspi4b_vec_close(&session) == 0);

  reset_model();
  g_clock_hz = UINT32_C(120000000);
  g_clock_enabled = true;
  g_power_on = true;
  bind_ok(&session);
  assert(raspi4b_vec_start(&session, BCM2711_VEC_PAL, &timing) == -EINVAL);
  assert(g_event_count == 0u && g_reads == 0u && g_writes == 0u);
  timing.htotal = 864u;
  timing.hsync_end = 816u;
  assert(raspi4b_vec_start(&session, BCM2711_VEC_PAL, &timing) == 0);
  assert(session.clock_minimum_hz == RASPI4B_VEC_CLOCK_HZ &&
         session.clock_maximum_hz == UINT32_C(120000000) &&
         g_clock_hz == RASPI4B_VEC_CLOCK_HZ && g_clock_enabled &&
         g_power_on);
  assert(raspi4b_vec_stop(&session) == 0);
  assert(g_clock_hz == UINT32_C(120000000) && g_clock_enabled &&
         g_power_on);
  assert(raspi4b_vec_close(&session) == 0);
}

static void recover_ok(struct raspi4b_vec_s *session)
{
  assert(session->fault);
  assert(raspi4b_vec_recover_close(session) == 0);
  assert(!session->fault && !session->controller.fault &&
         !session->controller.active && !session->power_initialized &&
         !session->clock_initialized && !session->clock_acquired &&
         !session->clock_state_known && !session->clock_touched &&
         !g_clock_acquired && !g_clock_enabled && !g_power_on);
}

static void test_start_failure_matrix(void)
{
  struct bcm2711_vec_timing_s timing = make_timing();
  struct raspi4b_vec_s session;
  unsigned int index;

  for (index = 0; index < 9u; index++)
    {
      reset_model();
      g_clock_hz = UINT32_C(50000000);
      bind_ok(&session);
      switch (index)
        {
          case 0:
            g_fail_power_init = true;
            break;
          case 1:
            g_fail_limits = true;
            break;
          case 2:
            g_fail_clock_init = true;
            break;
          case 3:
            g_fail_clock_acquire = true;
            break;
          case 4:
            g_fail_clock_get_state_once = true;
            break;
          case 5:
            g_fail_clock_rate_once = true;
            break;
          case 6:
            g_fail_clock_enable_once = true;
            break;
          case 7:
            g_clamp_hz = UINT32_C(100000000);
            break;
          default:
            g_skip_write = 4u;
            break;
        }
      assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) < 0);
      assert(session.fault);
      g_fail_power_init = false;
      g_fail_limits = false;
      g_fail_clock_init = false;
      g_fail_clock_acquire = false;
      g_fail_clock_get_state_once = false;
      g_fail_clock_rate_once = false;
      g_fail_clock_enable_once = false;
      g_fail_clock_disable_once = false;
      g_fail_clock_restore_rate_once = false;
      g_fail_clock_release_once = false;
      g_fail_clock_recover_once = false;
      g_fail_clock_original_enable_once = false;
      g_fail_power_set_once = false;
      g_fail_power_close_once = false;
      g_fail_power_recover_once = false;
      g_clamp_hz = 0u;
      g_skip_write = 0u;
      recover_ok(&session);
      assert(g_clock_hz == UINT32_C(50000000));
      assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) == 0);
      assert(raspi4b_vec_stop(&session) == 0);
      assert(raspi4b_vec_close(&session) == 0);
    }

  reset_model();
  g_clock_maximum_hz = UINT32_C(100000000);
  bind_ok(&session);
  assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) ==
         -ERANGE);
  assert(g_event_count == 0u && g_writes == 0u);
  recover_ok(&session);
  assert(raspi4b_vec_close(&session) == 0);

  reset_model();
  g_clock_hz = 0u;
  bind_ok(&session);
  assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) ==
         -ERANGE);
  assert(g_event_count == 0u && g_writes == 0u);
  recover_ok(&session);
  assert(raspi4b_vec_close(&session) == 0);
}

static void test_stop_failure_and_drift_recovery(void)
{
  struct bcm2711_vec_timing_s timing = make_timing();
  struct raspi4b_vec_s session;

  reset_model();
  g_clock_hz = UINT32_C(50000000);
  bind_ok(&session);
  assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) == 0);
  g_fail_clock_disable_once = true;
  assert(raspi4b_vec_stop(&session) == -EIO);
  assert(session.fault && !session.controller.active &&
         session.clock_acquired);
  g_fail_clock_disable_once = false;
  recover_ok(&session);
  assert(g_clock_hz == UINT32_C(50000000));
  assert(raspi4b_vec_close(&session) == 0);

  reset_model();
  g_clock_hz = UINT32_C(50000000);
  bind_ok(&session);
  assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) == 0);
  g_fail_clock_restore_rate_once = true;
  assert(raspi4b_vec_stop(&session) == -EIO);
  assert(session.fault && session.clock_acquired);
  g_fail_clock_recover_once = true;
  assert(raspi4b_vec_recover_close(&session) == -EIO);
  assert(session.fault && session.clock_acquired &&
         session.clock_session.fault && g_clock_acquired);
  recover_ok(&session);
  assert(g_clock_hz == UINT32_C(50000000));
  assert(raspi4b_vec_close(&session) == 0);

  reset_model();
  g_clock_hz = UINT32_C(50000000);
  bind_ok(&session);
  assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) == 0);
  g_fail_clock_release_once = true;
  assert(raspi4b_vec_stop(&session) == -EIO);
  assert(session.fault && session.clock_acquired &&
         session.clock_session.fault);
  recover_ok(&session);
  assert(g_clock_hz == UINT32_C(50000000));
  assert(raspi4b_vec_close(&session) == 0);

  reset_model();
  g_clock_hz = UINT32_C(50000000);
  bind_ok(&session);
  assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) == 0);
  g_fail_power_close_once = true;
  assert(raspi4b_vec_stop(&session) == -EIO);
  assert(session.fault && !session.controller.active &&
         !session.clock_acquired && session.power_initialized);
  g_fail_power_recover_once = true;
  assert(raspi4b_vec_recover_close(&session) == -EIO);
  assert(session.fault && session.power_initialized && g_power_on);
  g_fail_power_close_once = false;
  recover_ok(&session);
  assert(raspi4b_vec_close(&session) == 0);

  reset_model();
  g_clock_hz = UINT32_C(50000000);
  bind_ok(&session);
  assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) == 0);
  g_clock_enabled = false;
  assert(raspi4b_vec_stop(&session) == -EUCLEAN);
  assert(session.fault && !session.controller.active);
  recover_ok(&session);
  assert(g_clock_hz == UINT32_C(50000000));
  assert(raspi4b_vec_close(&session) == 0);

  reset_model();
  g_clock_hz = UINT32_C(50000000);
  bind_ok(&session);
  assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) == 0);
  g_skip_write = g_writes + 1u;
  assert(raspi4b_vec_stop(&session) == -EUCLEAN);
  assert(session.fault && session.controller.fault &&
         session.controller.active);
  g_skip_write = 0u;
  recover_ok(&session);
  assert(g_clock_hz == UINT32_C(50000000));
  assert(raspi4b_vec_close(&session) == 0);
}

static void test_interrupt_rejection(void)
{
  struct bcm2711_vec_timing_s timing = make_timing();
  struct raspi4b_vec_s session;

  reset_model();
  bind_ok(&session);
  g_interrupt = true;
  assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) ==
         -EPERM);
  assert(g_event_count == 0u && g_writes == 0u);
  g_interrupt = false;
  assert(raspi4b_vec_start(&session, BCM2711_VEC_NTSC, &timing) == 0);
  g_interrupt = true;
  assert(raspi4b_vec_stop(&session) == -EPERM);
  assert(raspi4b_vec_recover_close(&session) == -EPERM);
  assert(raspi4b_vec_close(&session) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_vec_stop(&session) == 0);
  assert(raspi4b_vec_close(&session) == 0);
}

static void test_prepare_enable_disable_release(void)
{
  struct bcm2711_vec_timing_s timing = make_timing();
  struct raspi4b_vec_s session;
  unsigned int writes;

  reset_model();
  g_clock_hz = UINT32_C(50000000);
  bind_ok(&session);
  assert(raspi4b_vec_enable(&session) == -EINVAL);
  assert(g_event_count == 0u && g_writes == 0u);
  assert(raspi4b_vec_prepare(&session, BCM2711_VEC_NTSC, &timing) == 0);
  assert(session.prepared && !session.controller.active &&
         session.power_initialized && session.clock_acquired &&
         g_power_on && g_clock_enabled &&
         g_clock_hz == RASPI4B_VEC_CLOCK_HZ && g_writes == 0u);
  assert(raspi4b_vec_prepare(&session, BCM2711_VEC_NTSC, &timing) ==
         -EBUSY);
  assert(raspi4b_vec_enable(&session) == 0);
  assert(!session.prepared && session.controller.active &&
         session.controller.configured && g_writes > 0u);
  assert(raspi4b_vec_release(&session) == -EBUSY);
  writes = g_writes;
  assert(raspi4b_vec_disable(&session) == 0);
  assert(!session.controller.active && session.prepared &&
         g_power_on && g_clock_enabled && g_writes > writes);
  assert(raspi4b_vec_enable(&session) == 0);
  assert(raspi4b_vec_disable(&session) == 0);
  assert(raspi4b_vec_release(&session) == 0);
  assert(!session.prepared && !session.power_initialized &&
         !session.clock_acquired && !g_power_on && !g_clock_enabled &&
         g_clock_hz == UINT32_C(50000000));
  assert(raspi4b_vec_close(&session) == 0);

  reset_model();
  g_clock_hz = UINT32_C(50000000);
  bind_ok(&session);
  assert(raspi4b_vec_prepare(&session, BCM2711_VEC_NTSC, &timing) == 0);
  g_skip_write = 4u;
  assert(raspi4b_vec_enable(&session) == -EUCLEAN);
  assert(session.fault && session.controller.active &&
         session.controller.fault);
  g_skip_write = 0u;
  assert(raspi4b_vec_recover_output(&session) == 0);
  assert(session.fault && session.prepared &&
         !session.controller.active && !session.controller.fault &&
         g_power_on && g_clock_enabled);
  assert(raspi4b_vec_recover_close(&session) == 0);
  assert(!session.fault && !session.prepared && !g_power_on &&
         !g_clock_enabled && g_clock_hz == UINT32_C(50000000));
  assert(raspi4b_vec_close(&session) == 0);
}

int main(void)
{
  reset_model();
  test_bind_initialize_and_window();
  test_start_stop_and_order();
  test_start_failure_matrix();
  test_stop_failure_and_drift_recovery();
  test_interrupt_rejection();
  test_prepare_enable_disable_release();
  puts("Pi 4B VEC power/clock/MMIO session tests passed.");
  return 0;
}
