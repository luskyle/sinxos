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
static uint32_t g_clock_maximum;
static uint32_t g_hd_control;
static uint32_t g_clock_stop;
static uint32_t g_timing_regs[8];
static uint32_t g_vid_ctl[2];
static bool g_scheduler_active;
static bool g_scheduler_fail_active;
static uint32_t g_phy_regs[15];
static uint32_t g_rm_regs[3];
static unsigned int g_phy_writes;
static bool g_fail_timing_read;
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
static unsigned int g_writes;
static unsigned int g_fail_put_at;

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
  uintptr_t hd = g_resources.port[0].window[BCM2711_HDMI_WINDOW_HD].base;
  uintptr_t dvp = g_resources.port[0].window[BCM2711_HDMI_WINDOW_DVP].base;

  assert(address == hdmi || address == hdmi + 0x1a8u || address == hd ||
         address == dvp + 0xbcu ||
         address == hd + 0xe0u || address == hd + 0xe4u ||
         address == hd + 0xe8u || address == hd + 0xecu ||
         address == hd + 0xf0u || address == hd + 0xf4u ||
         address == hd + 0xf8u || address == hd + 0x100u ||
         address == hd + 0x44u || address == hd + 0x48u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x4u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x8u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0xcu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x10u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x14u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x1cu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x20u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x28u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x34u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x44u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x4cu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x50u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x54u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x5cu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x18u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x1cu);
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
  if (address == hd)
    {
      return g_hd_control;
    }
  if (address == dvp + 0xbcu)
    {
      return g_clock_stop;
    }
  if (address >= hd + 0xe0u && address <= hd + 0xf8u)
    {
      if (g_fail_timing_read)
        {
          return UINT32_MAX;
        }
      return g_timing_regs[(address - (hd + 0xe0u)) / 4u];
    }
  if (address == hd + 0x100u)
    {
      return g_timing_regs[7];
    }
  if (address == hd + 0x44u || address == hd + 0x48u)
    {
      return g_vid_ctl[address == hd + 0x48u];
    }
  if (address >= g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base &&
      address < g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x60u)
    {
      uint32_t off = address -
        g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base;
      switch (off)
        {
          case 0x00u: return g_phy_regs[0];
          case 0x04u: return g_phy_regs[1];
          case 0x08u: return g_phy_regs[2];
          case 0x0cu: return g_phy_regs[3];
          case 0x10u: return g_phy_regs[4];
          case 0x14u: return g_phy_regs[5];
          case 0x1cu: return g_phy_regs[6];
          case 0x20u: return g_phy_regs[7];
          case 0x28u: return g_phy_regs[8];
          case 0x34u: return g_phy_regs[9];
          case 0x44u: return g_phy_regs[10];
          case 0x4cu: return g_phy_regs[11];
          case 0x50u: return g_phy_regs[12];
          case 0x54u: return g_phy_regs[13];
          case 0x5cu: return g_phy_regs[14];
          default: break;
        }
    }
  if (address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base)
    {
      return g_rm_regs[0];
    }
  if (address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x18u)
    {
      return g_rm_regs[1];
    }
  if (address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x1cu)
    {
      return g_rm_regs[2];
    }
  event(EV_READ_HPD);
  return g_hotplug;
}

void putreg32(uint32_t value, unsigned long address)
{
  uintptr_t hd = g_resources.port[0].window[BCM2711_HDMI_WINDOW_HD].base;
  uintptr_t dvp = g_resources.port[0].window[BCM2711_HDMI_WINDOW_DVP].base;

  assert(address == hd || address == dvp + 0xbcu ||
         address == hd + 0xe0u || address == hd + 0xe4u ||
         address == hd + 0xe8u || address == hd + 0xecu ||
         address == hd + 0xf0u || address == hd + 0xf4u ||
         address == hd + 0xf8u || address == hd + 0x100u ||
         address == hd + 0x44u || address == hd + 0x48u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x4u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x8u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0xcu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x10u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x14u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x1cu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x20u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x28u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x34u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x44u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x4cu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x50u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x54u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x5cu ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x18u ||
         address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x1cu);
  g_writes++;
  if (g_fail_put_at != 0u && g_writes == g_fail_put_at)
    {
      return;
    }
  if (address == hd)
    {
      g_hd_control = value;
    }
  else if (address == hd + 0xe0u)
    {
      g_scheduler_active = !g_scheduler_fail_active &&
                           (value & BCM2711_HDMI_SCHEDULER_MODE_HDMI) != 0u;
      g_timing_regs[0] = value |
        (g_scheduler_active ? BCM2711_HDMI_SCHEDULER_HDMI_ACTIVE : 0u);
      g_timing_regs[0] &= ~(g_scheduler_active ?
                           0u : BCM2711_HDMI_SCHEDULER_HDMI_ACTIVE);
    }
  else if (address >= hd + 0xe0u && address <= hd + 0xf8u)
    {
      g_timing_regs[(address - (hd + 0xe0u)) / 4u] = value;
    }
  else if (address == hd + 0x100u)
    {
      g_timing_regs[7] = value;
    }
  else if (address == hd + 0x44u || address == hd + 0x48u)
    {
      g_vid_ctl[address == hd + 0x48u] = value;
    }
  else if (address >= g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base &&
           address < g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base + 0x60u)
    {
      uint32_t off = address -
        g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base;
      g_phy_writes++;
      switch (off)
        {
          case 0x00u: g_phy_regs[0] = value; break;
          case 0x04u: g_phy_regs[1] = value; break;
          case 0x08u: g_phy_regs[2] = value; break;
          case 0x0cu: g_phy_regs[3] = value; break;
          case 0x10u: g_phy_regs[4] = value; break;
          case 0x14u: g_phy_regs[5] = value; break;
          case 0x1cu: g_phy_regs[6] = value; break;
          case 0x20u: g_phy_regs[7] = value; break;
          case 0x28u: g_phy_regs[8] = value; break;
          case 0x34u: g_phy_regs[9] = value; break;
          case 0x44u: g_phy_regs[10] = value; break;
          case 0x4cu: g_phy_regs[11] = value; break;
          case 0x50u: g_phy_regs[12] = value; break;
          case 0x54u: g_phy_regs[13] = value; break;
          case 0x5cu: g_phy_regs[14] = value; break;
          default: break;
        }
    }
  else if (address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base)
    {
      g_rm_regs[0] = value;
    }
  else if (address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x18u)
    {
      g_rm_regs[1] = value;
    }
  else if (address == g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base + 0x1cu)
    {
      g_rm_regs[2] = value;
    }
  else
    {
      g_clock_stop = value;
    }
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

int firmware_clock_get_limits(struct firmware_clock_s *clock,
                              unsigned int clock_id,
                              struct firmware_clock_limits_s *limits)
{
  assert(clock != NULL && limits != NULL);
  assert(clock_id == RASPI4B_HDMI_CLOCK_ID ||
         clock_id == RASPI4B_HDMI_BVB_CLOCK_ID);
  limits->minimum_hz = UINT32_C(1000000);
  limits->configured_hz = g_rate;
  limits->maximum_hz = g_clock_maximum;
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
  g_clock_maximum = UINT32_C(700000000);
  g_hd_control = UINT32_C(0xdeadbeef);
  g_clock_stop = 4u;
  memset(g_timing_regs, 0, sizeof(g_timing_regs));
  memset(g_vid_ctl, 0, sizeof(g_vid_ctl));
  g_scheduler_active = false;
  g_scheduler_fail_active = false;
  memset(g_phy_regs, 0, sizeof(g_phy_regs));
  memset(g_rm_regs, 0, sizeof(g_rm_regs));
  g_phy_writes = 0u;
  g_enabled = false;
  g_interrupt = false;
  g_fail_init = false;
  g_fail_acquire = false;
  g_fail_set = false;
  g_fail_rate = false;
  g_fail_restore = false;
  g_fail_recover = false;
  g_fail_read = false;
  g_fail_timing_read = false;
  g_event_count = 0u;
  g_reads = 0u;
  g_writes = 0u;
  g_fail_put_at = 0u;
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
  assert(ops.write32(ops.context, BCM2711_HDMI_WINDOW_HD,
                     session.base[BCM2711_HDMI_WINDOW_HD], 0u, 0u) == 0);
  assert(ops.write32(ops.context, BCM2711_HDMI_WINDOW_DVP,
                     session.base[BCM2711_HDMI_WINDOW_DVP],
                     0xbcu, 2u) == 0);
  assert(ops.write32(ops.context, BCM2711_HDMI_WINDOW_HDMI,
                     session.base[0], 0u, 0u) == -EINVAL);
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

static void test_reset_and_recovery(void)
{
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hdmi_reset(&session) == 0);
  assert(g_hd_control == 0u && g_clock_stop == 6u && g_writes == 2u &&
         !session.fault && !session.clock_acquired && !g_enabled);
  assert(g_events[g_event_count - 1u] == EV_CLOCK_RESTORE);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_fail_put_at = 2u;
  assert(raspi4b_hdmi_reset(&session) == -EUCLEAN);
  assert(session.fault && session.controller.fault &&
         session.clock_acquired && g_clock_stop == 4u);
  assert(raspi4b_hdmi_close(&session) == -EUCLEAN);
  g_fail_put_at = 0u;
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(!session.fault && !session.controller.fault &&
         !session.clock_acquired && g_hd_control == 0u &&
         g_clock_stop == 6u && !g_enabled);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_timing_apply_and_restore(void)
{
  struct bcm2711_hdmi_timing_s timing =
  {
    640u, 656u, 752u, 800u,
    480u, 490u, 492u, 525u,
    false, false, false, false
  };
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  g_timing_regs[0] = 0x10u;
  g_timing_regs[7] = 0xa5u;
  assert(raspi4b_hdmi_apply_timing(&session, &timing) == 0);
  assert(g_events[g_event_count - 1u] == EV_CLOCK_RESTORE);
  assert(g_timing_regs[0] == (0x10u | 0x8020u));
  assert(g_timing_regs[1] == UINT32_C(0x00100280));
  assert(g_timing_regs[2] == UINT32_C(0x00300060));
  assert(g_timing_regs[3] == UINT32_C(0x020a01e0));
  assert(g_timing_regs[4] == UINT32_C(0x01900021));
  assert(g_timing_regs[5] == UINT32_C(0x020a01e0));
  assert(g_timing_regs[6] == UINT32_C(0x01900021));
  assert(g_timing_regs[7] == 0xa0u);
  assert(!session.clock_acquired && !session.fault);
  assert(raspi4b_hdmi_restore_timing(&session) == 0);
  assert(g_timing_regs[0] == 0x10u && g_timing_regs[7] == 0xa5u);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_timing_regs[0] = 0x10u;
  g_fail_put_at = 1u;
  assert(raspi4b_hdmi_apply_timing(&session, &timing) == -EUCLEAN);
  assert(session.fault && session.timing.fault);
  g_fail_put_at = 0u;
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(!session.fault && !session.timing.fault);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_timing_regs[0] = 0x10u;
  g_fail_timing_read = true;
  assert(raspi4b_hdmi_apply_timing(&session, &timing) == -EIO);
  assert(session.fault && session.timing.fault &&
         !session.timing.snapshot_valid);
  g_fail_timing_read = false;
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_phy_apply_and_restore(void)
{
  struct raspi4b_hdmi_s session;
  uint32_t phy = g_resources.port[0].window[BCM2711_HDMI_WINDOW_PHY].base;
  uint32_t rm = g_resources.port[0].window[BCM2711_HDMI_WINDOW_RM].base;

  reset_model();
  bind_ok(&session);
  g_phy_regs[0] = 0x10u;
  g_phy_regs[14] = 0x100u;
  g_rm_regs[0] = 0x200u;
  (void)phy;
  (void)rm;
  assert(raspi4b_hdmi_apply_phy(&session, 25000000u) == 0);
  assert(g_events[g_event_count - 1u] == EV_CLOCK_RESTORE);
  assert(g_phy_writes > 0u);
  assert(g_phy_regs[0] == 0x30u);
  assert(g_rm_regs[2] == (session.phy.saved[BCM2711_HDMI_PHY_REG_RM_FORMAT] |
                          (UINT32_C(2) << 24)));
  assert(!session.clock_acquired && !session.fault);
  assert(raspi4b_hdmi_restore_phy(&session) == 0);
  assert(g_phy_regs[0] == 0x10u && g_phy_regs[14] == 0x100u &&
         g_rm_regs[0] == 0x200u);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_scheduler_start_and_stop(void)
{
  struct bcm2711_hdmi_timing_s timing =
  {
    640u, 656u, 752u, 800u,
    480u, 490u, 492u, 525u,
    true, true, false, false
  };
  struct raspi4b_hdmi_s session;
  unsigned int writes;

  reset_model();
  bind_ok(&session);
  g_timing_regs[0] = 0x10u;
  g_vid_ctl[0] = 0x20u;
  assert(raspi4b_hdmi_start_scheduler(&session, true, true) == -EINVAL);

  assert(raspi4b_hdmi_apply_timing(&session, &timing) == 0);
  assert(raspi4b_hdmi_start_scheduler(&session, true, true) == -EINVAL);
  assert(raspi4b_hdmi_apply_phy(&session, 25000000u) == 0);
  assert(g_timing_regs[0] == (0x10u | 0x8020u));
  assert(raspi4b_hdmi_start_scheduler(&session, true, true) == 0);
  assert(session.scheduler.enabled && g_scheduler_active);
  assert(g_timing_regs[0] == (0x10u | 0x8021u | 0x2u));
  assert(g_vid_ctl[0] == UINT32_C(0xe0800000));
  assert(raspi4b_hdmi_start_scheduler(&session, true, true) == -EBUSY);
  assert(raspi4b_hdmi_restore_timing(&session) == -EBUSY);
  assert(raspi4b_hdmi_restore_phy(&session) == -EBUSY);
  assert(raspi4b_hdmi_recover_close(&session) == -EBUSY);
  assert(raspi4b_hdmi_close(&session) == -EBUSY);
  g_interrupt = true;
  assert(raspi4b_hdmi_stop_scheduler(&session) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hdmi_stop_scheduler(&session) == 0);
  assert(!session.scheduler.enabled && !g_scheduler_active);
  assert((g_timing_regs[0] &
          ~BCM2711_HDMI_SCHEDULER_HDMI_ACTIVE) == (0x10u | 0x8020u) &&
         g_vid_ctl[0] == 0x20u);
  assert(raspi4b_hdmi_restore_phy(&session) == 0);
  assert(raspi4b_hdmi_restore_timing(&session) == 0);
  assert(raspi4b_hdmi_close(&session) == 0);

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hdmi_apply_timing(&session, &timing) == 0);
  assert(raspi4b_hdmi_apply_phy(&session, 25000000u) == 0);
  g_scheduler_fail_active = true;
  writes = g_writes;
  assert(raspi4b_hdmi_start_scheduler(&session, true, true) == -ETIMEDOUT);
  assert(session.fault && session.scheduler.fault);
  assert(g_writes > writes);
  g_scheduler_fail_active = false;
  assert(raspi4b_hdmi_recover_close(&session) == 0);
  assert(!session.fault && !session.scheduler.fault &&
         !session.scheduler.enabled && !g_scheduler_active);
  assert(raspi4b_hdmi_restore_phy(&session) == 0);
  assert(raspi4b_hdmi_restore_timing(&session) == 0);
  assert(raspi4b_hdmi_close(&session) == 0);
}

static void test_clock_plan_preflight(void)
{
  struct bcm2711_hdmi_clock_plan_s plan;
  struct raspi4b_hdmi_s session;

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hdmi_plan_clocks(&session, UINT32_C(148500000),
                                  &plan) == 0);
  assert(plan.hsm_hz == UINT32_C(149985000) &&
         plan.bvb_hz == UINT32_C(75000000) && g_event_count == 0u);
  g_clock_maximum = UINT32_C(500000000);
  assert(raspi4b_hdmi_plan_clocks(&session, UINT32_C(600000000),
                                  &plan) == -ERANGE);
  assert(g_event_count == 0u);
  g_clock_maximum = UINT32_C(700000000);
  g_interrupt = true;
  assert(raspi4b_hdmi_plan_clocks(&session, UINT32_C(25000000),
                                  &plan) == -EPERM);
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
  test_reset_and_recovery();
  test_timing_apply_and_restore();
  test_phy_apply_and_restore();
  test_scheduler_start_and_stop();
  test_clock_plan_preflight();
  puts("Pi 4B HDMI observation/clock session tests passed.");
  return 0;
}
