// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/clock/bcm2711_cprman.h"
#include "drivers/clock/firmware_clock.h"
#include "drivers/power/raspi_firmware_power.h"
#include "drivers/power/raspi_firmware_power_session.h"
#include "raspi4b_unicam.h"

#define BASE 0x7e800000u
#define CONTROL 0x7e802000u

static uint32_t g_regs[0x800u / 4u];
static uint32_t g_gate;
static unsigned int g_relaxes;
static unsigned int g_invalidates;
static unsigned int g_scenarios;
static bool g_irq;
static bool g_all_ones;
static int g_fail_read;
static int g_reads;
static int g_fail_write;
static int g_writes;
static bool g_fail_write_applies;
static unsigned int g_events[32];
static unsigned int g_event_count;

enum event_e
{
  EV_POWER_INIT,
  EV_POWER_SET,
  EV_POWER_CLOSE,
  EV_POWER_RECOVER,
  EV_VPU_INIT,
  EV_VPU_ACQUIRE,
  EV_VPU_SET,
  EV_VPU_RESTORE,
  EV_VPU_RECOVER,
  EV_VPU_MEASURE,
  EV_CAM_ACQUIRE,
  EV_CAM_RELEASE
};

static bool g_fail_power_init;
static bool g_fail_power_set;
static bool g_fail_power_close;
static bool g_fail_power_recover;
static bool g_fail_vpu_init;
static bool g_fail_vpu_acquire;
static bool g_fail_vpu_set;
static bool g_fail_vpu_restore;
static bool g_fail_vpu_recover;
static bool g_fail_cam_acquire;
static bool g_cam_acquire_retains;
static bool g_fail_cam_release;
static uint32_t g_vpu_rate;
static uint32_t g_cam_rate;

bool up_interrupt_context(void)
{
  return g_irq;
}

uint32_t getreg32(unsigned long address)
{
  g_reads++;
  if (g_fail_read > 0 && g_reads == g_fail_read)
    {
      return UINT32_MAX;
    }
  if (g_all_ones)
    {
      return UINT32_MAX;
    }
  if (address == CONTROL)
    {
      return g_gate;
    }
  assert(address >= BASE && address < BASE + 0x800u &&
         ((address - BASE) & 3u) == 0);
  return g_regs[(address - BASE) / 4u];
}

void putreg32(uint32_t value, unsigned long address)
{
  g_writes++;
  if (g_fail_write > 0 && g_writes == g_fail_write &&
      !g_fail_write_applies)
    {
      return;
    }
  if (address == CONTROL)
    {
      assert((value & 0xff000000u) == 0x5a000000u);
      g_gate = value & 0xffffu;
      return;
    }
  assert(address >= BASE && address < BASE + 0x800u &&
         ((address - BASE) & 3u) == 0);
  if (address == BASE + 4u || address == BASE + 0x104u)
    {
      g_regs[(address - BASE) / 4u] &= ~value;
    }
  else
    {
      g_regs[(address - BASE) / 4u] = value;
    }
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 1u);
  g_relaxes++;
  if (g_relaxes >= 2u)
    {
      g_regs[0x004u / 4u] = 1u << 15;
      g_regs[0x11cu / 4u] = 0x1100u;
    }
}

void up_invalidate_dcache(uintptr_t start, uintptr_t end)
{
  assert(start == 0x90000000u && end == 0x90000100u);
  g_invalidates++;
}

const char *fdt_get(void)
{
  return (const void *)1;
}

uint32_t fdt_get_size(void)
{
  return 0;
}

int raspi4b_csi_dsi_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_csi_dsi_resources_s *resources)
{
  (void)fdt; (void)fdt_size; (void)resources;
  return -EINVAL;
}

static void event(enum event_e value)
{
  assert(g_event_count < sizeof(g_events) / sizeof(g_events[0]));
  g_events[g_event_count++] = value;
}

int raspi_firmware_power_session_initialize(
  struct raspi_firmware_power_session_s *session,
  const struct raspi_firmware_power_s *power, uint32_t mask,
  unsigned int domain)
{
  (void)session; (void)power; (void)mask; (void)domain;
  event(EV_POWER_INIT);
  return g_fail_power_init ? -EIO : 0;
}

int raspi_firmware_power_session_set(
  struct raspi_firmware_power_session_s *session, bool on)
{
  (void)session;
  assert(on);
  event(EV_POWER_SET);
  return g_fail_power_set ? -EIO : 0;
}

int raspi_firmware_power_session_close(
  struct raspi_firmware_power_session_s *session)
{
  (void)session;
  event(EV_POWER_CLOSE);
  return g_fail_power_close ? -EIO : 0;
}

int raspi_firmware_power_session_recover_close(
  struct raspi_firmware_power_session_s *session)
{
  (void)session;
  event(EV_POWER_RECOVER);
  return g_fail_power_recover ? -EIO : 0;
}

int firmware_clock_state_session_initialize(
  struct firmware_clock_state_session_s *session,
  const struct firmware_clock_s *clock, unsigned int id)
{
  (void)session; (void)clock;
  assert(id == FIRMWARE_CLOCK_CORE);
  event(EV_VPU_INIT);
  return g_fail_vpu_init ? -EIO : 0;
}

int firmware_clock_state_session_acquire(
  struct firmware_clock_state_session_s *session)
{
  (void)session;
  event(EV_VPU_ACQUIRE);
  return g_fail_vpu_acquire ? -EIO : 0;
}

int firmware_clock_state_session_set(
  struct firmware_clock_state_session_s *session, bool enabled)
{
  (void)session;
  assert(enabled);
  event(EV_VPU_SET);
  return g_fail_vpu_set ? -EIO : 0;
}

int firmware_clock_state_session_restore(
  struct firmware_clock_state_session_s *session)
{
  (void)session;
  event(EV_VPU_RESTORE);
  return g_fail_vpu_restore ? -EIO : 0;
}

int firmware_clock_state_session_recover_close(
  struct firmware_clock_state_session_s *session)
{
  (void)session;
  event(EV_VPU_RECOVER);
  return g_fail_vpu_recover ? -EIO : 0;
}

int firmware_clock_get_measured_rate(struct firmware_clock_s *clock,
                                     unsigned int id, uint32_t *rate)
{
  (void)clock;
  assert(id == FIRMWARE_CLOCK_CORE);
  event(EV_VPU_MEASURE);
  *rate = g_vpu_rate;
  return 0;
}

int bcm2711_cprman_acquire_fixed_clock(struct bcm2711_cprman_s *cprman,
                                       unsigned int id, uint32_t maximum,
                                       uint32_t *actual)
{
  (void)cprman;
  assert(id == BCM2711_CPRMAN_CLOCK_CAM0);
  assert(maximum == 100000000u);
  event(EV_CAM_ACQUIRE);
  if (g_fail_cam_acquire)
    {
      if (g_cam_acquire_retains)
        {
          cprman->leased = true;
          cprman->fault = true;
        }
      return -EIO;
    }
  *actual = g_cam_rate;
  return 0;
}

int bcm2711_cprman_release_clock(struct bcm2711_cprman_s *cprman)
{
  event(EV_CAM_RELEASE);
  if (g_fail_cam_release)
    {
      return -EIO;
    }
  cprman->leased = false;
  cprman->fault = false;
  return 0;
}

struct raspi_firmware_power_s *raspi4b_pm_firmware_power(void)
{
  return (struct raspi_firmware_power_s *)0x10;
}

int raspi4b_clock_firmware_provider(struct firmware_clock_s *provider)
{
  provider->mailbox_base = 0xfe00b880u;
  provider->mailbox_bus_address = 0xc0000000u;
  return 0;
}

int raspi4b_clock_cprman(struct bcm2711_cprman_s **cprman)
{
  static struct bcm2711_cprman_s value;

  *cprman = &value;
  return 0;
}

static void model_reset(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_gate = 0;
  g_relaxes = 0;
  g_invalidates = 0;
  g_irq = false;
  g_all_ones = false;
  g_fail_read = 0;
  g_reads = 0;
  g_fail_write = 0;
  g_writes = 0;
  g_fail_write_applies = false;
  g_event_count = 0;
  g_fail_power_init = false;
  g_fail_power_set = false;
  g_fail_power_close = false;
  g_fail_power_recover = false;
  g_fail_vpu_init = false;
  g_fail_vpu_acquire = false;
  g_fail_vpu_set = false;
  g_fail_vpu_restore = false;
  g_fail_vpu_recover = false;
  g_fail_cam_acquire = false;
  g_cam_acquire_retains = false;
  g_fail_cam_release = false;
  g_vpu_rate = 250000000u;
  g_cam_rate = 100000000u;
}

static struct raspi4b_csi_dsi_resources_s resources(void)
{
  struct raspi4b_csi_dsi_resources_s r;

  memset(&r, 0, sizeof(r));
  r.active_count = 1;
  r.csi[0].present = true;
  r.csi[0].active = true;
  r.csi[0].base = BASE;
  r.csi[0].size = 0x800u;
  r.csi[0].control_base = CONTROL;
  r.csi[0].control_size = 4u;
  r.csi[0].irq = 134u;
  r.csi[0].power_domain = 12u;
  r.csi[0].lane_count = 4u;
  return r;
}

static struct bcm2835_unicam_capture_config_s config(void)
{
  return (struct bcm2835_unicam_capture_config_s)
    {
      .width = 64u,
      .height = 4u,
      .stride = 64u,
      .dma_address = 0x1000u,
      .cpu_address = 0x90000000u,
      .data_lanes = 2u,
      .data_type = 0x2au,
      .unpack = BCM2835_UNICAM_UNPACK_10,
      .pack = BCM2835_UNICAM_PACK_16
    };
}

static void bind_ok(struct raspi4b_unicam_s *session)
{
  struct raspi4b_csi_dsi_resources_s r = resources();
  struct raspi_firmware_power_s power;
  struct firmware_clock_s clock;
  struct bcm2711_cprman_s cprman;

  memset(&power, 0, sizeof(power));
  memset(&clock, 0, sizeof(clock));
  memset(&cprman, 0, sizeof(cprman));
  memset(session, 0, sizeof(*session));
  assert(raspi4b_unicam_bind(session, &r, 0, &power, &clock,
                            &cprman) == 0);
  assert(session->ready && session->power_domain == 12u &&
         session->csi_clock_id == BCM2711_CPRMAN_CLOCK_CAM0);
}

static void check_order(const unsigned int *expected, unsigned int count)
{
  assert(g_event_count == count);
  assert(memcmp(g_events, expected, count * sizeof(expected[0])) == 0);
}

static void test_bind_and_real_init(void)
{
  static const unsigned int no_events[] = { 0 };
  struct raspi4b_unicam_s session;
  struct raspi4b_csi_dsi_resources_s r = resources();
  struct raspi_firmware_power_s power;
  struct firmware_clock_s clock;
  struct bcm2711_cprman_s cprman;

  model_reset();
  assert(raspi4b_unicam_bind(NULL, &r, 0, &power, &clock, &cprman) == -EINVAL);
  assert(raspi4b_unicam_bind(&session, &r, 2, &power, &clock,
                             &cprman) == -EINVAL);
  assert(raspi4b_unicam_bind(&session, &r, 0, NULL, &clock,
                             &cprman) == -EINVAL);
  r.csi[0].active = false;
  memset(&session, 0, sizeof(session));
  assert(raspi4b_unicam_bind(&session, &r, 0, &power, &clock,
                             &cprman) == -ENODEV);
  assert(memcmp(g_events, no_events, 0) == 0 && g_reads == 0 &&
         g_writes == 0);

  bind_ok(&session);
  assert(g_event_count == 0 && g_reads == 0 && g_writes == 0);
  assert(raspi4b_unicam_bind(&session, &r, 0, &power, &clock,
                             &cprman) == -EBUSY);
  memset(&session, 0, sizeof(session));
  assert(raspi4b_unicam_initialize(&session, 0) == -EINVAL);
  assert(session.ready == false);
  g_scenarios++;
}

static void test_success_order(void)
{
  static const unsigned int start_order[] =
    {
      EV_POWER_INIT, EV_VPU_INIT, EV_VPU_ACQUIRE, EV_POWER_SET,
      EV_VPU_SET, EV_VPU_MEASURE, EV_CAM_ACQUIRE
    };
  static const unsigned int stop_order[] =
    {
      EV_CAM_RELEASE, EV_VPU_RESTORE, EV_POWER_CLOSE
    };
  struct raspi4b_unicam_s session;
  struct bcm2835_unicam_capture_config_s c = config();
  struct bcm2835_unicam_frame_s frame;

  model_reset();
  bind_ok(&session);
  assert(raspi4b_unicam_start(&session, &c) == 0);
  check_order(start_order, sizeof(start_order) / sizeof(start_order[0]));
  assert(session.vpu_clock_hz == 250000000u &&
         session.csi_clock_hz == 100000000u &&
         session.vpu_acquired && session.csi_clock_acquired &&
         session.power_initialized);
  assert(g_invalidates == 1);
  assert(raspi4b_unicam_wait(&session, 4, &frame) == 0);
  assert(frame.frame_ready && g_invalidates == 2);
  g_event_count = 0;
  assert(raspi4b_unicam_stop(&session) == 0);
  check_order(stop_order, sizeof(stop_order) / sizeof(stop_order[0]));
  assert(!session.power_initialized && !session.vpu_initialized &&
         !session.vpu_acquired && !session.csi_clock_acquired);
  assert(raspi4b_unicam_close(&session) == 0 && session.identity == NULL);
  g_scenarios++;
}

static void test_prepare_failures(void)
{
  struct raspi4b_unicam_s session;
  struct bcm2835_unicam_capture_config_s c = config();
  int mode;

  for (mode = 0; mode < 4; mode++)
    {
      model_reset();
      bind_ok(&session);
      if (mode == 0) g_fail_power_init = true;
      if (mode == 1) g_fail_vpu_init = true;
      if (mode == 2) g_fail_vpu_acquire = true;
      if (mode == 3) g_fail_power_set = true;
      assert(raspi4b_unicam_start(&session, &c) == -EIO);
      assert(session.device.fault);
      assert(raspi4b_unicam_recover_close(&session) == 0);
      assert(session.identity == NULL);
      assert(g_event_count > 0 && g_event_count <= 10);
      g_scenarios++;
    }

  model_reset();
  bind_ok(&session);
  g_fail_vpu_set = true;
  assert(raspi4b_unicam_start(&session, &c) == -EIO);
  assert(raspi4b_unicam_recover_close(&session) == 0);
  assert(g_events[0] == EV_POWER_INIT &&
         g_events[g_event_count - 2] == EV_VPU_RECOVER &&
         g_events[g_event_count - 1] == EV_POWER_RECOVER);
  g_scenarios++;

  model_reset();
  bind_ok(&session);
  g_vpu_rate = 249999999u;
  assert(raspi4b_unicam_start(&session, &c) == -ERANGE);
  assert(session.device.fault);
  assert(raspi4b_unicam_recover_close(&session) == 0);
  assert(g_event_count == 8 && g_events[6] == EV_VPU_RECOVER &&
         g_events[7] == EV_POWER_RECOVER);
  g_scenarios++;

  model_reset();
  bind_ok(&session);
  g_fail_cam_acquire = true;
  assert(raspi4b_unicam_start(&session, &c) == -EIO);
  assert(raspi4b_unicam_recover_close(&session) == 0);
  assert(g_events[g_event_count - 2] == EV_VPU_RECOVER &&
         g_events[g_event_count - 1] == EV_POWER_RECOVER);
  g_scenarios++;

  model_reset();
  bind_ok(&session);
  g_fail_cam_acquire = true;
  g_cam_acquire_retains = true;
  assert(raspi4b_unicam_start(&session, &c) == -EIO);
  assert(session.csi_clock_acquired && session.device.fault);
  g_event_count = 0;
  assert(raspi4b_unicam_recover_close(&session) == 0);
  assert(g_event_count == 3 && g_events[0] == EV_CAM_RELEASE &&
         g_events[1] == EV_VPU_RECOVER &&
         g_events[2] == EV_POWER_RECOVER);
  g_scenarios++;
}

static void test_release_failure_recovery(void)
{
  struct raspi4b_unicam_s session;
  struct bcm2835_unicam_capture_config_s c = config();

  model_reset();
  bind_ok(&session);
  assert(raspi4b_unicam_start(&session, &c) == 0);
  g_fail_cam_release = true;
  assert(raspi4b_unicam_stop(&session) == -EIO);
  assert(session.device.fault && session.ready);
  g_fail_cam_release = false;
  g_event_count = 0;
  assert(raspi4b_unicam_recover_close(&session) == 0);
  assert(g_event_count == 3 && g_events[0] == EV_CAM_RELEASE &&
         g_events[1] == EV_VPU_RECOVER &&
         g_events[2] == EV_POWER_RECOVER);
  g_scenarios++;

  model_reset();
  bind_ok(&session);
  assert(raspi4b_unicam_start(&session, &c) == 0);
  g_fail_vpu_restore = true;
  assert(raspi4b_unicam_stop(&session) == -EIO);
  g_fail_vpu_restore = false;
  g_event_count = 0;
  assert(raspi4b_unicam_recover_close(&session) == 0);
  assert(g_event_count == 2 && g_events[0] == EV_VPU_RECOVER &&
         g_events[1] == EV_POWER_RECOVER);
  g_scenarios++;

  model_reset();
  bind_ok(&session);
  assert(raspi4b_unicam_start(&session, &c) == 0);
  g_fail_power_close = true;
  assert(raspi4b_unicam_stop(&session) == -EIO);
  g_fail_power_close = false;
  g_event_count = 0;
  assert(raspi4b_unicam_recover_close(&session) == 0);
  assert(g_event_count == 1 && g_events[0] == EV_POWER_RECOVER);
  g_scenarios++;
}

static void test_wait_and_irq(void)
{
  struct raspi4b_unicam_s session;
  struct bcm2835_unicam_capture_config_s c = config();
  struct bcm2835_unicam_frame_s frame;

  model_reset();
  bind_ok(&session);
  assert(raspi4b_unicam_start(&session, &c) == 0);
  g_fail_read = g_reads + 1;
  assert(raspi4b_unicam_wait(&session, 2, &frame) == -EIO);
  assert(session.device.fault && session.device.active);
  assert(raspi4b_unicam_recover_close(&session) == 0);
  g_scenarios++;

  model_reset();
  bind_ok(&session);
  g_irq = true;
  assert(raspi4b_unicam_start(&session, &c) == -EPERM);
  assert(g_event_count == 0);
  g_irq = false;
  assert(raspi4b_unicam_stop(&session) == -EINVAL);
  assert(raspi4b_unicam_close(&session) == 0);
  g_scenarios++;
}

int main(void)
{
  test_bind_and_real_init();
  test_success_order();
  test_prepare_failures();
  test_release_failure_recovery();
  test_wait_and_irq();

  printf("Raspberry Pi 4B Unicam controller tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
