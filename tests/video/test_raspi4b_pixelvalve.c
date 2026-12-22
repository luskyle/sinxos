/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_pixelvalve.h"

#define PV0_BASE UINT32_C(0xfe206000)
#define PV1_BASE UINT32_C(0xfe207000)
#define PV2_BASE UINT32_C(0xfe20a000)
#define PV3_BASE UINT32_C(0xfec12000)
#define PV4_BASE UINT32_C(0xfe216000)
#define REGISTERS 0x100u
#define CONTROL 0x00u
#define V_CONTROL 0x04u

static uint32_t g_regs[REGISTERS / 4u];
static unsigned int g_writes;
static unsigned int g_delays;
static unsigned int g_skip_write;
static unsigned int g_fail_read;
static bool g_interrupt;
static bool g_all_ones;
static struct raspi4b_pixelvalve_resources_s g_resources;

uint32_t getreg32(unsigned long address)
{
  uintptr_t base = (uintptr_t)address & ~(uintptr_t)0xff;
  uint32_t offset = (uint32_t)(address - base);

  assert((base == PV0_BASE || base == PV1_BASE) && offset + 4u <= REGISTERS);
  if (g_fail_read != 0u)
    {
      g_fail_read = 0u;
      return UINT32_MAX;
    }
  if (g_all_ones)
    {
      return UINT32_MAX;
    }
  return g_regs[offset / 4u];
}

void putreg32(uint32_t value, unsigned long address)
{
  uintptr_t base = (uintptr_t)address & ~(uintptr_t)0xff;
  uint32_t offset = (uint32_t)(address - base);

  assert((base == PV0_BASE || base == PV1_BASE) && offset + 4u <= REGISTERS);
  g_writes++;
  if (g_skip_write != 0u && g_writes == g_skip_write)
    {
      return;
    }
  if (offset == CONTROL)
    {
      value &= ~(UINT32_C(1) << 1);
    }
  g_regs[offset / 4u] = value;
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 20000u);
  g_delays++;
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

int raspi4b_pixelvalve_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_pixelvalve_resources_s *resources)
{
  (void)fdt;
  (void)fdt_size;
  assert(resources != NULL);
  *resources = g_resources;
  return 0;
}

static void reset_model(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_writes = 0u;
  g_delays = 0u;
  g_skip_write = 0u;
  g_fail_read = 0u;
  g_interrupt = false;
  g_all_ones = false;
  memset(&g_resources, 0, sizeof(g_resources));
  g_resources.active_count = 5u;
  g_resources.port[0] = (struct raspi4b_pixelvalve_resource_s)
  {
    true, true, 11, PV0_BASE, 0x100u, 141u, 0u, 0x01u, 64u, 1u
  };
  g_resources.port[1] = (struct raspi4b_pixelvalve_resource_s)
  {
    true, true, 12, PV1_BASE, 0x100u, 142u, 3u, 0x07u, 64u, 1u
  };
  g_resources.port[2] = (struct raspi4b_pixelvalve_resource_s)
  {
    true, true, 13, PV2_BASE, 0x100u, 133u, 4u, 0x07u, 256u, 2u
  };
  g_resources.port[3] = (struct raspi4b_pixelvalve_resource_s)
  {
    true, true, 14, PV3_BASE, 0x100u, 138u, 1u, 0x02u, 64u, 1u
  };
  g_resources.port[4] = (struct raspi4b_pixelvalve_resource_s)
  {
    true, true, 15, PV4_BASE, 0x100u, 142u, 5u, 0x07u, 64u, 2u
  };
}

static struct bcm2711_pixelvalve_timing_s make_timing(void)
{
  struct bcm2711_pixelvalve_timing_s timing =
  {
    640u, 656u, 752u, 800u, 480u, 490u, 492u, 525u, false
  };

  return timing;
}

static void bind_ok(struct raspi4b_pixelvalve_s *session, unsigned int port)
{
  memset(session, 0, sizeof(*session));
  assert(raspi4b_pixelvalve_bind(session, &g_resources, port, false) == 0);
  assert(session->identity == session && session->ready &&
         session->port == port &&
         session->base == (port == 0u ? PV0_BASE : PV1_BASE) &&
         session->hvs_output == (port == 0u ? 0u : 3u) &&
         session->controller.config.variant ==
           (port == 0u ? BCM2711_PIXELVALVE_DSI0 :
                         BCM2711_PIXELVALVE_DSI1) &&
         g_writes == 0u && g_delays == 0u);
}

static void test_bind_initialize_and_window(void)
{
  struct raspi4b_pixelvalve_resources_s bad;
  struct raspi4b_pixelvalve_s session;
  struct bcm2711_pixelvalve_ops_s ops;
  uint32_t value;

  reset_model();
  memset(&session, 0, sizeof(session));
  assert(raspi4b_pixelvalve_bind(NULL, &g_resources, 0u, false) == -EINVAL);
  assert(raspi4b_pixelvalve_bind(&session, NULL, 0u, false) == -EINVAL);
  assert(raspi4b_pixelvalve_bind(&session, &g_resources, 5u, false) ==
         -EINVAL);
  bad = g_resources;
  bad.port[0].active = false;
  assert(raspi4b_pixelvalve_bind(&session, &bad, 0u, false) == -ENODEV);
  bad = g_resources;
  bad.port[1].hvs_channels = 0x03u;
  assert(raspi4b_pixelvalve_bind(&session, &bad, 1u, false) == -ENODEV);
  bad = g_resources;
  bad.port[0].fifo_depth = 256u;
  assert(raspi4b_pixelvalve_bind(&session, &bad, 0u, false) == -ENODEV);
  bind_ok(&session, 0u);
  assert(raspi4b_pixelvalve_bind(&session, &g_resources, 0u, false) ==
         -EBUSY);
  ops = session.controller.ops;
  assert(ops.read32(ops.context, PV0_BASE, CONTROL, &value) == 0);
  assert(ops.read32(ops.context, PV0_BASE, 0x2cu, &value) == -EINVAL);
  assert(ops.read32(ops.context, PV0_BASE + 4u, CONTROL, &value) ==
         -EINVAL);
  assert(ops.read32(ops.context, PV0_BASE, 0x100u, &value) == -EINVAL);
  assert(ops.write32(ops.context, PV0_BASE, 0x2cu, 0u) == -EINVAL);
  g_fail_read = 1u;
  assert(ops.read32(ops.context, PV0_BASE, CONTROL, &value) == -EIO);
  assert(raspi4b_pixelvalve_close(&session) == 0 &&
         session.identity == NULL);

  reset_model();
  g_resources.port[0].active = false;
  memset(&session, 0, sizeof(session));
  assert(raspi4b_pixelvalve_initialize(&session, 0u, false) == -ENODEV);
  g_resources.port[0].active = true;
  assert(raspi4b_pixelvalve_initialize(&session, 0u, true) == 0);
  assert(session.controller.config.double_clock && g_writes == 0u);
  assert(raspi4b_pixelvalve_close(&session) == 0);

  memset(&session, 0, sizeof(session));
  assert(raspi4b_pixelvalve_bind(&session, &g_resources, 2u, false) == 0);
  assert(session.controller.config.variant == BCM2711_PIXELVALVE_HDMI0 &&
         session.base == PV2_BASE);
  assert(raspi4b_pixelvalve_close(&session) == 0);
  memset(&session, 0, sizeof(session));
  assert(raspi4b_pixelvalve_bind(&session, &g_resources, 3u, true) == 0);
  assert(session.controller.config.variant == BCM2711_PIXELVALVE_VEC &&
         session.base == PV3_BASE);
  assert(raspi4b_pixelvalve_close(&session) == 0);
  memset(&session, 0, sizeof(session));
  assert(raspi4b_pixelvalve_bind(&session, &g_resources, 4u, false) == 0);
  assert(session.controller.config.variant == BCM2711_PIXELVALVE_HDMI1 &&
         session.base == PV4_BASE);
  assert(raspi4b_pixelvalve_close(&session) == 0);
  memset(&session, 0, sizeof(session));
  assert(raspi4b_pixelvalve_bind(&session, &g_resources, 2u, true) ==
         -EINVAL);
}

static void test_start_stop_recovery_and_interrupt(void)
{
  struct bcm2711_pixelvalve_timing_s timing = make_timing();
  struct raspi4b_pixelvalve_s session;

  reset_model();
  g_regs[CONTROL / 4u] = UINT32_C(0x12345678);
  bind_ok(&session, 0u);
  assert(raspi4b_pixelvalve_start(&session, &timing) == 0);
  assert(session.controller.active && !session.controller.fault &&
         (g_regs[CONTROL / 4u] & 1u) != 0u);
  assert(raspi4b_pixelvalve_stop(&session) == 0);
  assert(!session.controller.active && g_delays == 1u &&
         g_regs[CONTROL / 4u] == UINT32_C(0x12345678));

  reset_model();
  bind_ok(&session, 1u);
  g_skip_write = 5u;
  assert(raspi4b_pixelvalve_start(&session, &timing) == -EUCLEAN);
  assert(session.controller.active && session.controller.fault);
  g_skip_write = 0u;
  assert(raspi4b_pixelvalve_recover_close(&session) == 0);
  assert(!session.controller.active && !session.controller.fault &&
         g_delays == 1u);

  reset_model();
  bind_ok(&session, 0u);
  g_interrupt = true;
  assert(raspi4b_pixelvalve_start(&session, &timing) == -EPERM);
  assert(g_writes == 0u);
  g_interrupt = false;
  assert(raspi4b_pixelvalve_start(&session, &timing) == 0);
  g_interrupt = true;
  assert(raspi4b_pixelvalve_stop(&session) == -EPERM);
  assert(raspi4b_pixelvalve_recover_close(&session) == -EPERM);
  assert(raspi4b_pixelvalve_close(&session) == -EPERM);
  g_interrupt = false;
  {
    unsigned int delays = g_delays;

    assert(raspi4b_pixelvalve_close(&session) == 0);
    assert(g_delays == delays + 1u);
  }
}

int main(void)
{
  reset_model();
  test_bind_initialize_and_window();
  test_start_stop_recovery_and_interrupt();
  puts("Pi 4B PixelValve direct MMIO session tests passed.");
  return 0;
}
