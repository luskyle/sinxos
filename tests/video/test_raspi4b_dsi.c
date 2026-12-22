/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"

#include "raspi4b_dsi.h"

#define DSI0_BASE 0x7e209000u
#define DSI1_BASE 0x7e700000u

enum event_e
{
  EV_POWER_INIT,
  EV_CLOCK_INIT,
  EV_POWER_SET,
  EV_CLOCK_ACQUIRE,
  EV_DSI_ID,
  EV_DSI_START,
  EV_DSI_STOP,
  EV_DSI_RECOVER,
  EV_CLOCK_RELEASE,
  EV_POWER_CLOSE,
  EV_POWER_RECOVER
};

static uint32_t g_regs[0x90u / sizeof(uint32_t)];
static unsigned int g_events[64];
static unsigned int g_event_count;
static uintptr_t g_base;
static size_t g_size;
static uint32_t g_id_offset;
static uint32_t g_intstat_offset;
static uint32_t g_rx_offset;
static uint32_t g_disp0_offset;
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_delays;
static unsigned int g_fail_write_after;
static unsigned int g_cleanup_event;
static bool g_start_seen;
static bool g_dcs_ready;
static bool g_dcs_two;
static bool g_irq;

static bool g_fail_power_init;
static bool g_fail_power_set;
static bool g_fail_power_close;
static bool g_fail_power_recover;
static bool g_fail_clock_init;
static bool g_fail_clock_acquire;
static bool g_retain_clock_on_failure;
static bool g_fail_clock_release;
static uint32_t g_phy_rate = 600000000u;
static uint32_t g_escape_rate = 20000000u;
static uint32_t g_pixel_rate = 75000000u;

static struct raspi_firmware_power_s g_power_provider;
static struct bcm2711_cprman_s g_cprman_provider;
static struct raspi4b_csi_dsi_resources_s g_parsed_resources;
static int g_parse_error;
static bool g_power_available = true;
static int g_cprman_error;

static void event(enum event_e value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = (unsigned int)value;
}

static void check_order(const unsigned int *expected, unsigned int count)
{
  assert(g_event_count == count);
  assert(memcmp(g_events, expected, count * sizeof(expected[0])) == 0);
}

bool up_interrupt_context(void)
{
  return g_irq;
}

uint32_t getreg32(unsigned long address)
{
  uint32_t offset;

  assert(address >= g_base &&
         (address < g_base + g_size ||
          (g_id_offset == 0x8cu && address == g_base + g_size)) &&
         ((address - g_base) & 3u) == 0u);
  offset = (uint32_t)(address - g_base);
  g_reads++;
  if (offset == g_id_offset)
    {
      event(EV_DSI_ID);
    }
  if (g_dcs_ready && offset == g_intstat_offset)
    {
      return g_id_offset == 0x8cu ? (UINT32_C(1) << 1) :
                                    (UINT32_C(3) << 23);
    }
  if (g_dcs_ready && offset == g_rx_offset)
    {
      uint32_t header = UINT32_C(0x1c) | (UINT32_C(0x5a) << 8);

      return g_dcs_two ? header | (UINT32_C(0x3c) << 16) : header;
    }
  return g_regs[offset / sizeof(uint32_t)];
}

void putreg32(uint32_t value, unsigned long address)
{
  uint32_t offset;

  assert(address >= g_base && address < g_base + g_size &&
         ((address - g_base) & 3u) == 0u);
  offset = (uint32_t)(address - g_base);
  assert(offset != g_id_offset);
  g_writes++;
  if (!g_start_seen)
    {
      event(EV_DSI_START);
      g_start_seen = true;
    }
  if (offset == g_disp0_offset && (value & 1u) == 0u &&
      g_cleanup_event != 0u)
    {
      event((enum event_e)g_cleanup_event);
      g_cleanup_event = 0u;
    }
  if (g_fail_write_after != 0u && g_writes >= g_fail_write_after)
    {
      return;
    }
  g_regs[offset / sizeof(uint32_t)] = value;
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 1u || microseconds == 1000u);
  g_delays++;
}

int raspi_firmware_power_session_initialize(
  struct raspi_firmware_power_session_s *session,
  const struct raspi_firmware_power_s *power, uint32_t mask,
  unsigned int domain)
{
  event(EV_POWER_INIT);
  if (g_fail_power_init)
    {
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  session->power = *power;
  session->allowed_mask = mask;
  session->domain = domain;
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi_firmware_power_session_set(
  struct raspi_firmware_power_session_s *session, bool on)
{
  event(EV_POWER_SET);
  assert(on && session->ready);
  if (g_fail_power_set)
    {
      session->fault = true;
      return -EIO;
    }
  session->current_on = on;
  return 0;
}

int raspi_firmware_power_session_close(
  struct raspi_firmware_power_session_s *session)
{
  event(EV_POWER_CLOSE);
  assert(session->ready);
  if (g_fail_power_close || session->fault)
    {
      return -EUCLEAN;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi_firmware_power_session_recover_close(
  struct raspi_firmware_power_session_s *session)
{
  event(EV_POWER_RECOVER);
  assert(session->ready);
  if (g_fail_power_recover)
    {
      session->fault = true;
      return -EIO;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_cprman_initialize_dsi_clock(
  struct bcm2711_cprman_dsi_clock_s *clock,
  struct bcm2711_cprman_s *controller, unsigned int index)
{
  event(EV_CLOCK_INIT);
  if (g_fail_clock_init)
    {
      return -EIO;
    }
  assert(clock->identity == NULL && index < 2u);
  memset(clock, 0, sizeof(*clock));
  clock->identity = clock;
  clock->controller = controller;
  clock->index = index;
  clock->ready = true;
  return 0;
}

int bcm2711_cprman_acquire_dsi_clocks(
  struct bcm2711_cprman_dsi_clock_s *clock,
  uint32_t phy_minimum_hz, uint32_t phy_maximum_hz,
  uint32_t escape_minimum_hz, uint32_t escape_maximum_hz,
  uint32_t *phy_actual_hz, uint32_t *escape_actual_hz,
  uint32_t *pixel_actual_hz)
{
  event(EV_CLOCK_ACQUIRE);
  assert(clock->ready && !clock->leased &&
         phy_minimum_hz == 250000000u && phy_maximum_hz == 1500000000u &&
         escape_minimum_hz == 10000000u && escape_maximum_hz == 100000000u &&
         phy_actual_hz != NULL && escape_actual_hz != NULL &&
         pixel_actual_hz != NULL);
  if (g_fail_clock_acquire)
    {
      if (g_retain_clock_on_failure)
        {
          clock->leased = true;
          clock->cm_leased = true;
          clock->fault = true;
          clock->controller->reservation = clock;
        }
      return -EIO;
    }
  clock->leased = true;
  clock->cm_leased = true;
  clock->controller->reservation = clock;
  *phy_actual_hz = g_phy_rate;
  *escape_actual_hz = g_escape_rate;
  *pixel_actual_hz = g_pixel_rate;
  return 0;
}

int bcm2711_cprman_release_dsi_clock(
  struct bcm2711_cprman_dsi_clock_s *clock)
{
  event(EV_CLOCK_RELEASE);
  assert(clock->leased && clock->controller->reservation == clock);
  if (g_fail_clock_release)
    {
      clock->fault = true;
      return -EIO;
    }
  clock->leased = false;
  clock->cm_leased = false;
  clock->fault = false;
  clock->controller->reservation = NULL;
  return 0;
}

const char *fdt_get(void)
{
  return (const char *)1;
}

uint32_t fdt_get_size(void)
{
  return 0;
}

int raspi4b_csi_dsi_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_csi_dsi_resources_s *resources)
{
  (void)fdt;
  (void)fdt_size;
  if (g_parse_error < 0)
    {
      return g_parse_error;
    }
  *resources = g_parsed_resources;
  return 0;
}

struct raspi_firmware_power_s *raspi4b_pm_firmware_power(void)
{
  return g_power_available ? &g_power_provider : NULL;
}

int raspi4b_clock_cprman(struct bcm2711_cprman_s **cprman)
{
  if (g_cprman_error < 0)
    {
      return g_cprman_error;
    }
  *cprman = &g_cprman_provider;
  return 0;
}

static struct raspi4b_csi_dsi_resources_s resources(unsigned int index)
{
  struct raspi4b_csi_dsi_resources_s result;

  memset(&result, 0, sizeof(result));
  result.active_count = 1u;
  result.dsi[index].present = true;
  result.dsi[index].active = true;
  result.dsi[index].base = index == 0u ? DSI0_BASE : DSI1_BASE;
  result.dsi[index].size = index == 0u ? 0x78u : 0x8cu;
  result.dsi[index].irq = index == 0u ? 132u : 140u;
  result.dsi[index].phy_clock = index == 0u ? 34u : 35u;
  result.dsi[index].escape_clock = index == 0u ? 47u : 48u;
  result.dsi[index].pixel_clock = index == 0u ? 49u : 50u;
  result.dsi[index].power_domain = index == 0u ? 17u : 18u;
  result.dsi[index].lane_count = index == 0u ? 4u : 3u;
  result.dsi[index].clock_noncontinuous = index == 1u;
  return result;
}

static struct raspi4b_dsi_clock_limits_s limits(void)
{
  return (struct raspi4b_dsi_clock_limits_s)
    {
      .phy_minimum_hz = 250000000u,
      .phy_maximum_hz = 1500000000u,
      .escape_minimum_hz = 10000000u,
      .escape_maximum_hz = 100000000u
    };
}

static void select_dsi(unsigned int index)
{
  g_base = index == 0u ? DSI0_BASE : DSI1_BASE;
  g_size = index == 0u ? 0x78u : 0x8cu;
  g_id_offset = index == 0u ? 0x74u : 0x8cu;
  g_intstat_offset = index == 0u ? 0x24u : 0x30u;
  g_rx_offset = index == 0u ? 0x0cu : 0x14u;
  g_disp0_offset = index == 0u ? 0x18u : 0x28u;
}

static void model_reset(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  memset(g_events, 0, sizeof(g_events));
  memset(&g_cprman_provider, 0, sizeof(g_cprman_provider));
  g_event_count = 0u;
  g_reads = 0u;
  g_writes = 0u;
  g_delays = 0u;
  g_fail_write_after = 0u;
  g_cleanup_event = 0u;
  g_start_seen = false;
  g_dcs_ready = false;
  g_dcs_two = false;
  g_irq = false;
  g_fail_power_init = false;
  g_fail_power_set = false;
  g_fail_power_close = false;
  g_fail_power_recover = false;
  g_fail_clock_init = false;
  g_fail_clock_acquire = false;
  g_retain_clock_on_failure = false;
  g_fail_clock_release = false;
  g_phy_rate = 600000000u;
  g_escape_rate = 20000000u;
  g_pixel_rate = 75000000u;
  g_parse_error = 0;
  g_power_available = true;
  g_cprman_error = 0;
  select_dsi(0u);
}

static void bind_ok(struct raspi4b_dsi_s *session, unsigned int index,
                    enum bcm2711_dsi_format_e format)
{
  struct raspi4b_csi_dsi_resources_s r = resources(index);

  memset(session, 0, sizeof(*session));
  assert(raspi4b_dsi_bind(session, &r, index, format, &g_power_provider,
                          &g_cprman_provider) == 0);
  assert(session->ready && session->dsi_index == index &&
         session->irq == (index == 0u ? 132u : 140u) &&
         session->power_domain == (index == 0u ? 17u : 18u) &&
         session->phy_clock_id == (index == 0u ? 34u : 35u) &&
         session->escape_clock_id == (index == 0u ? 47u : 48u) &&
         session->pixel_clock_id == (index == 0u ? 49u : 50u));
}

static void start_ok(struct raspi4b_dsi_s *session, bool enable_video)
{
  struct raspi4b_dsi_clock_limits_s l = limits();

  assert(raspi4b_dsi_start(session, &l, enable_video) == 0);
  assert(session->power_initialized && session->clock_initialized &&
         session->clocks_acquired && session->native.controller.identified &&
         session->native.controller.active == enable_video &&
         session->video_enabled == enable_video &&
         session->phy_clock_hz == g_phy_rate &&
         session->escape_clock_hz == g_escape_rate &&
         session->pixel_clock_hz == g_pixel_rate && !session->fault);
}

static void test_bind_and_discovery(void)
{
  struct raspi4b_dsi_s session;
  struct raspi4b_csi_dsi_resources_s r;
  static const struct raspi4b_dsi_clock_limits_s bad_range = {0, 1, 1, 1};

  model_reset();
  r = resources(0u);
  assert(raspi4b_dsi_bind(NULL, &r, 0u, BCM2711_DSI_FORMAT_RGB888,
                          &g_power_provider, &g_cprman_provider) == -EINVAL);
  memset(&session, 0, sizeof(session));
  assert(raspi4b_dsi_bind(&session, NULL, 0u, BCM2711_DSI_FORMAT_RGB888,
                          &g_power_provider, &g_cprman_provider) == -EINVAL);
  assert(raspi4b_dsi_bind(&session, &r, 2u, BCM2711_DSI_FORMAT_RGB888,
                          &g_power_provider, &g_cprman_provider) == -EINVAL);
  assert(raspi4b_dsi_bind(&session, &r, 0u, BCM2711_DSI_FORMAT_RGB888,
                          NULL, &g_cprman_provider) == -EINVAL);
  assert(g_event_count == 0u && g_reads == 0u && g_writes == 0u);

  bind_ok(&session, 0u, BCM2711_DSI_FORMAT_RGB888);
  assert(g_event_count == 0u && g_reads == 0u && g_writes == 0u);
  assert(raspi4b_dsi_bind(&session, &r, 0u, BCM2711_DSI_FORMAT_RGB888,
                          &g_power_provider, &g_cprman_provider) == -EBUSY);
  assert(raspi4b_dsi_start(&session, NULL, true) == -EINVAL);
  assert(raspi4b_dsi_start(&session, &bad_range, true) == -EINVAL);
  assert(g_event_count == 0u && session.fault == false);

  g_parsed_resources = resources(0u);
  memset(&session, 0, sizeof(session));
  g_parse_error = -EINVAL;
  assert(raspi4b_dsi_initialize(&session, 0u,
                                BCM2711_DSI_FORMAT_RGB888) == -EINVAL);
  g_parse_error = 0;
  g_power_available = false;
  assert(raspi4b_dsi_initialize(&session, 0u,
                                BCM2711_DSI_FORMAT_RGB888) == -ENODEV);
  g_power_available = true;
  g_cprman_error = -EIO;
  assert(raspi4b_dsi_initialize(&session, 0u,
                                BCM2711_DSI_FORMAT_RGB888) == -EIO);
  g_cprman_error = 0;
  assert(raspi4b_dsi_initialize(&session, 0u,
                                BCM2711_DSI_FORMAT_RGB888) == 0 &&
         session.ready && session.native.controller.config.variant ==
          BCM2711_DSI0);
  assert(g_event_count == 0u && g_reads == 0u && g_writes == 0u);
  assert(raspi4b_dsi_close(&session) == 0 && session.identity == NULL);

  g_parsed_resources = resources(1u);
  select_dsi(1u);
  assert(raspi4b_dsi_initialize(&session, 1u,
                                BCM2711_DSI_FORMAT_RGB666) == 0 &&
         session.native.controller.config.variant == BCM2711_DSI1 &&
         session.native.controller.config.lanes == 3u &&
         session.native.controller.config.clock_noncontinuous);
  assert(raspi4b_dsi_close(&session) == 0);
}

static void test_success_and_dcs(void)
{
  static const unsigned int start_order[] =
    {
      EV_POWER_INIT, EV_CLOCK_INIT, EV_POWER_SET, EV_CLOCK_ACQUIRE,
      EV_DSI_ID, EV_DSI_START
    };
  static const unsigned int stop_order[] =
    {
      EV_DSI_STOP, EV_CLOCK_RELEASE, EV_POWER_CLOSE
    };
  struct raspi4b_dsi_s session;
  uint8_t response[2] = { 0u, 0u };
  uint8_t payload[2] = { 0x01u, 0x02u };

  model_reset();
  g_regs[g_id_offset / sizeof(uint32_t)] = BCM2711_DSI_ID_VALUE;
  bind_ok(&session, 0u, BCM2711_DSI_FORMAT_RGB888);
  start_ok(&session, true);
  check_order(start_order, sizeof(start_order) / sizeof(start_order[0]));
  assert(session.native.controller.hs_clock_hz == g_phy_rate &&
         session.native.controller.identity_value == BCM2711_DSI_ID_VALUE &&
         session.native.controller.config.lanes == 4u);

  g_dcs_ready = true;
  assert(raspi4b_dsi_dcs_write(&session, 1u, true, 0x29u,
                               payload, sizeof(payload)) == 0);
  response[0] = 0u;
  assert(raspi4b_dsi_dcs_read(&session, 0u, false, 0x0au,
                              response, 1u) == 0 && response[0] == 0x5au);
  response[1] = 0u;
  g_dcs_two = true;
  assert(raspi4b_dsi_dcs_read(&session, 0u, true, 0x0bu,
                              response, 2u) == 0 &&
         response[0] == 0x5au && response[1] == 0x3cu);
  assert(!session.fault && !session.native.controller.fault);

  g_event_count = 0u;
  g_cleanup_event = EV_DSI_STOP;
  assert(raspi4b_dsi_stop(&session) == 0);
  check_order(stop_order, sizeof(stop_order) / sizeof(stop_order[0]));
  assert(!session.power_initialized && !session.clock_initialized &&
         !session.clocks_acquired && !session.video_enabled &&
         session.phy_clock_hz == 0u && session.escape_clock_hz == 0u &&
         session.pixel_clock_hz == 0u &&
         !session.native.controller.active);
  assert(raspi4b_dsi_stop(&session) == -EINVAL);

  g_event_count = 0u;
  g_dcs_ready = false;
  g_dcs_two = false;
  g_start_seen = false;
  g_base = DSI0_BASE;
  g_size = 0x78u;
  g_id_offset = 0x74u;
  g_regs[0x74u / sizeof(uint32_t)] = BCM2711_DSI_ID_VALUE;
  start_ok(&session, false);
  assert(g_event_count == 5u && g_events[4] == EV_DSI_ID &&
         !session.video_enabled);
  unsigned int writes_before = g_writes;
  assert(raspi4b_dsi_dcs_write(&session, 0u, true, 0x10u,
                               NULL, 0u) == -ENODEV &&
         g_writes == writes_before);
  g_event_count = 0u;
  assert(raspi4b_dsi_stop(&session) == 0);
  assert(g_event_count == 2u && g_events[0] == EV_CLOCK_RELEASE &&
         g_events[1] == EV_POWER_CLOSE);

  g_event_count = 0u;
  g_start_seen = false;
  g_regs[0x74u / sizeof(uint32_t)] = BCM2711_DSI_ID_VALUE;
  g_cleanup_event = EV_DSI_STOP;
  assert(raspi4b_dsi_close(&session) == 0);
  assert(g_event_count == 0u && session.identity == NULL);
}

static void test_dsi1_and_restart(void)
{
  static const unsigned int start_order[] =
    {
      EV_POWER_INIT, EV_CLOCK_INIT, EV_POWER_SET, EV_CLOCK_ACQUIRE,
      EV_DSI_ID, EV_DSI_START
    };
  static const unsigned int stop_order[] =
    {
      EV_DSI_STOP, EV_CLOCK_RELEASE, EV_POWER_CLOSE
    };
  struct raspi4b_dsi_s session;

  model_reset();
  select_dsi(1u);
  g_regs[g_id_offset / sizeof(uint32_t)] = BCM2711_DSI_ID_VALUE;
  g_phy_rate = 900000000u;
  g_escape_rate = 15000000u;
  g_pixel_rate = 112500000u;
  bind_ok(&session, 1u, BCM2711_DSI_FORMAT_RGB666);
  start_ok(&session, true);
  check_order(start_order, sizeof(start_order) / sizeof(start_order[0]));
  assert(session.native.controller.config.variant == BCM2711_DSI1 &&
         session.native.controller.hs_clock_hz == 900000000u &&
         g_base == DSI1_BASE);

  g_event_count = 0u;
  g_cleanup_event = EV_DSI_STOP;
  assert(raspi4b_dsi_stop(&session) == 0);
  g_event_count = 0u;
  g_start_seen = false;
  g_regs[g_id_offset / sizeof(uint32_t)] = BCM2711_DSI_ID_VALUE;
  assert(raspi4b_dsi_start(&session, &(struct raspi4b_dsi_clock_limits_s)
         {250000000u, 1500000000u, 10000000u, 100000000u}, true) == 0);
  assert(session.video_enabled && session.native.controller.active);
  g_event_count = 0u;
  g_cleanup_event = EV_DSI_STOP;
  assert(raspi4b_dsi_close(&session) == 0);
  check_order(stop_order, sizeof(stop_order) / sizeof(stop_order[0]));
}

static void test_start_failures(void)
{
  struct raspi4b_dsi_s session;
  struct raspi4b_dsi_clock_limits_s l = limits();
  int mode;

  for (mode = 0; mode < 5; mode++)
    {
      model_reset();
      if (mode == 1)
        {
          g_regs[g_id_offset / sizeof(uint32_t)] = BCM2711_DSI_ID_VALUE;
        }
      bind_ok(&session, 0u, BCM2711_DSI_FORMAT_RGB888);
      if (mode == 0) g_fail_power_init = true;
      if (mode == 1) g_fail_clock_init = true;
      if (mode == 2) g_fail_power_set = true;
      if (mode == 3) g_fail_clock_acquire = true;
      if (mode == 4) g_fail_clock_acquire = true;
      if (mode == 4) g_retain_clock_on_failure = true;
      assert(raspi4b_dsi_start(&session, &l, true) == -EIO);
      assert(session.fault);
      assert(raspi4b_dsi_stop(&session) == -EUCLEAN);
      assert(raspi4b_dsi_close(&session) == -EUCLEAN);
      assert(raspi4b_dsi_start(&session, &l, true) == -EUCLEAN);
      assert(raspi4b_dsi_recover_close(&session) == 0 &&
             session.identity == NULL);
      if (mode == 4)
        {
          assert(g_event_count >= 2u &&
                 g_events[g_event_count - 2u] == EV_CLOCK_RELEASE &&
                 g_events[g_event_count - 1u] == EV_POWER_RECOVER);
        }
    }

  model_reset();
  bind_ok(&session, 0u, BCM2711_DSI_FORMAT_RGB888);
  g_regs[g_id_offset / sizeof(uint32_t)] = 0u;
  assert(raspi4b_dsi_start(&session, &l, true) == -ENODEV);
  assert(session.fault && session.native.controller.fault);
  g_event_count = 0u;
  assert(raspi4b_dsi_recover_close(&session) == 0);
  assert(g_event_count == 2u && g_events[0] == EV_CLOCK_RELEASE &&
         g_events[1] == EV_POWER_RECOVER);

  model_reset();
  g_regs[g_id_offset / sizeof(uint32_t)] = BCM2711_DSI_ID_VALUE;
  bind_ok(&session, 0u, BCM2711_DSI_FORMAT_RGB888);
  g_fail_write_after = 10u;
  assert(raspi4b_dsi_start(&session, &l, true) < 0);
  assert(session.fault && session.native.controller.active &&
         session.native.controller.fault);
  g_fail_write_after = 0u;
  g_event_count = 0u;
  g_cleanup_event = EV_DSI_RECOVER;
  assert(raspi4b_dsi_recover_close(&session) == 0);
  assert(g_event_count == 3u && g_events[0] == EV_DSI_RECOVER &&
         g_events[1] == EV_CLOCK_RELEASE &&
         g_events[2] == EV_POWER_RECOVER);
}

static void test_stop_failures(void)
{
  static const unsigned int recovery_order[] =
    {
      EV_CLOCK_RELEASE, EV_POWER_RECOVER
    };
  static const unsigned int dsi_recovery_order[] =
    {
      EV_DSI_RECOVER, EV_CLOCK_RELEASE, EV_POWER_RECOVER
    };
  struct raspi4b_dsi_s session;

  model_reset();
  g_regs[g_id_offset / sizeof(uint32_t)] = BCM2711_DSI_ID_VALUE;
  bind_ok(&session, 0u, BCM2711_DSI_FORMAT_RGB888);
  start_ok(&session, true);
  g_fail_clock_release = true;
  g_cleanup_event = EV_DSI_STOP;
  assert(raspi4b_dsi_stop(&session) == -EIO);
  assert(session.fault && session.clock_initialized &&
         session.dsi_clock.leased && !session.video_enabled);
  g_fail_clock_release = false;
  g_event_count = 0u;
  assert(raspi4b_dsi_recover_close(&session) == 0);
  check_order(recovery_order,
              sizeof(recovery_order) / sizeof(recovery_order[0]));

  model_reset();
  g_regs[g_id_offset / sizeof(uint32_t)] = BCM2711_DSI_ID_VALUE;
  bind_ok(&session, 0u, BCM2711_DSI_FORMAT_RGB888);
  start_ok(&session, true);
  g_fail_power_close = true;
  g_cleanup_event = EV_DSI_STOP;
  assert(raspi4b_dsi_stop(&session) == -EUCLEAN);
  assert(session.fault && session.power_initialized);
  g_fail_power_close = false;
  g_event_count = 0u;
  assert(raspi4b_dsi_recover_close(&session) == 0);
  assert(g_event_count == 1u && g_events[0] == EV_POWER_RECOVER);

  model_reset();
  g_regs[g_id_offset / sizeof(uint32_t)] = BCM2711_DSI_ID_VALUE;
  bind_ok(&session, 0u, BCM2711_DSI_FORMAT_RGB888);
  start_ok(&session, true);
  g_fail_write_after = g_writes + 1u;
  g_cleanup_event = EV_DSI_STOP;
  assert(raspi4b_dsi_stop(&session) < 0);
  assert(session.fault && session.video_enabled &&
         session.native.controller.active && session.native.controller.fault);
  g_fail_write_after = 0u;
  g_event_count = 0u;
  g_cleanup_event = EV_DSI_RECOVER;
  assert(raspi4b_dsi_recover_close(&session) == 0);
  check_order(dsi_recovery_order,
              sizeof(dsi_recovery_order) / sizeof(dsi_recovery_order[0]));
}

static void test_interrupt_guards(void)
{
  struct raspi4b_dsi_s session;
  struct raspi4b_dsi_clock_limits_s l = limits();

  model_reset();
  bind_ok(&session, 0u, BCM2711_DSI_FORMAT_RGB888);
  g_irq = true;
  assert(raspi4b_dsi_start(&session, &l, true) == -EPERM);
  assert(raspi4b_dsi_stop(&session) == -EPERM);
  assert(raspi4b_dsi_close(&session) == -EPERM);
  assert(raspi4b_dsi_recover_close(&session) == -EPERM);
  assert(g_event_count == 0u && g_reads == 0u && g_writes == 0u);
  g_irq = false;
  assert(raspi4b_dsi_close(&session) == 0);
}

int main(void)
{
  test_bind_and_discovery();
  test_success_and_dcs();
  test_dsi1_and_restart();
  test_start_failures();
  test_stop_failures();
  test_interrupt_guards();

  puts("Raspberry Pi 4B DSI resource controller tests passed.");
  return 0;
}
