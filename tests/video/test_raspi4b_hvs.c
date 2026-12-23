/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "raspi4b_hvs.h"

#define BASE UINT32_C(0xfe400000)
#define REGISTERS UINT32_C(0x8000)
#define DISPCTRL 0x0000u
#define DISPCTRL0 0x0040u
#define DISPSTAT0 0x0048u

#define CONTROL_ENABLE (UINT32_C(1) << 31)
#define CONTROL_RESET (UINT32_C(1) << 30)
#define STATUS_EMPTY (UINT32_C(1) << 28)
#define MODE_RUN UINT32_C(0x80000000)

static uint32_t g_regs[REGISTERS / 4u];
static unsigned int g_hvs_writes;
static unsigned int g_hvs_reads;
static unsigned int g_skip_write;
static unsigned int g_fail_read_once;
static unsigned int g_clock_init;
static unsigned int g_clock_acquire;
static unsigned int g_clock_set;
static unsigned int g_clock_restore;
static unsigned int g_clock_recover;
static bool g_fail_clock_init;
static bool g_fail_clock_acquire;
static bool g_fail_clock_set;
static bool g_fail_clock_restore_once;
static bool g_interrupt;
static unsigned int g_provider_calls;
static struct raspi4b_hvs_resources_s g_resource;

static bool channel_control(uint32_t offset)
{
  return offset >= DISPCTRL0 && offset <= 0x60u &&
         ((offset - DISPCTRL0) & 0x0fu) == 0u;
}

static void model_channel_quiesce(uint32_t offset)
{
  g_regs[offset / 4u] = 0u;
  g_regs[(offset + 8u) / 4u] = STATUS_EMPTY;
}

uint32_t getreg32(unsigned long address)
{
  uint32_t offset;

  assert(address >= BASE && address < BASE + REGISTERS &&
         ((address - BASE) & 3u) == 0u);
  g_hvs_reads++;
  if (g_fail_read_once != 0u && g_hvs_reads == g_fail_read_once)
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
  g_hvs_writes++;
  if (g_skip_write != 0u && g_hvs_writes == g_skip_write)
    {
      return;
    }
  offset = (uint32_t)(address - BASE);
  if (channel_control(offset) && (value & CONTROL_RESET) != 0u)
    {
      model_channel_quiesce(offset);
      return;
    }
  g_regs[offset / 4u] = value;
  if (channel_control(offset))
    {
      g_regs[(offset + 8u) / 4u] = (value & CONTROL_ENABLE) != 0u ?
                                     MODE_RUN : STATUS_EMPTY;
    }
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

int raspi4b_hvs_resources_parse(
  const void *fdt, unsigned int fdt_size,
  struct raspi4b_hvs_resources_s *resources)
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
  provider->mailbox_base = 0xfe00b880u;
  provider->mailbox_bus_address = 0xfe00b880u;
  return 0;
}


int firmware_clock_state_session_initialize(
  struct firmware_clock_state_session_s *session,
  const struct firmware_clock_s *clock, unsigned int clock_id)
{
  g_clock_init++;
  assert(session != NULL && clock != NULL);
  assert(clock_id == FIRMWARE_CLOCK_CORE);
  if (g_fail_clock_init)
    {
      return -EIO;
    }
  g_hvs_writes = 0u;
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
  g_clock_acquire++;
  assert(session != NULL && session->identity == session);
  if (g_fail_clock_acquire)
    {
      return -EIO;
    }
  session->acquired = true;
  return 0;
}

int firmware_clock_state_session_set(
  struct firmware_clock_state_session_s *session, bool enabled)
{
  g_clock_set++;
  assert(session != NULL && session->acquired);
  assert(enabled);
  assert(g_hvs_writes == 0u);
  if (g_fail_clock_set)
    {
      session->fault = true;
      return -EIO;
    }
  session->current_enabled = true;
  return 0;
}

static int clock_restore_common(void)
{
  assert((g_regs[DISPCTRL0 / 4u] & CONTROL_ENABLE) == 0u);
  if (g_fail_clock_restore_once)
    {
      g_fail_clock_restore_once = false;
      return -EIO;
    }
  return 0;
}

int firmware_clock_state_session_restore(
  struct firmware_clock_state_session_s *session)
{
  int ret;

  g_clock_restore++;
  assert(session != NULL && session->acquired);
  ret = clock_restore_common();
  if (ret == 0)
    {
      session->acquired = false;
    }
  else
    {
      session->fault = true;
    }
  return ret;
}

int firmware_clock_state_session_recover_close(
  struct firmware_clock_state_session_s *session)
{
  int ret;

  g_clock_recover++;
  assert(session != NULL && session->identity == session);
  ret = clock_restore_common();
  if (ret == 0)
    {
      session->acquired = false;
      session->fault = false;
    }
  return ret;
}

static void reset_model(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_regs[(DISPSTAT0 + 0x00u) / 4u] = STATUS_EMPTY;
  g_regs[(DISPSTAT0 + 0x10u) / 4u] = STATUS_EMPTY;
  g_regs[(DISPSTAT0 + 0x20u) / 4u] = STATUS_EMPTY;
  g_hvs_writes = 0u;
  g_hvs_reads = 0u;
  g_skip_write = 0u;
  g_fail_read_once = 0u;
  g_clock_init = 0u;
  g_clock_acquire = 0u;
  g_clock_set = 0u;
  g_clock_restore = 0u;
  g_clock_recover = 0u;
  g_fail_clock_init = false;
  g_fail_clock_acquire = false;
  g_fail_clock_set = false;
  g_fail_clock_restore_once = false;
  g_interrupt = false;
  g_provider_calls = 0u;
  g_resource = (struct raspi4b_hvs_resources_s)
  {
    true, true, 17, BASE, REGISTERS, 129u, RASPI4B_HVS_CORE_CLOCK
  };
}

static struct firmware_clock_s make_clock(void)
{
  struct firmware_clock_s clock =
  {
    0xfe00b880u, 0xfe00b880u
  };

  return clock;
}

static struct bcm2711_hvs_framebuffer_s make_framebuffer(void)
{
  struct bcm2711_hvs_framebuffer_s framebuffer =
  {
    UINT32_C(0x100000), 640u, 480u, 2560u,
    BCM2711_HVS_FORMAT_ARGB8888
  };

  return framebuffer;
}

static void bind_ok(struct raspi4b_hvs_s *session)
{
  struct firmware_clock_s clock = make_clock();

  memset(session, 0, sizeof(*session));
  assert(raspi4b_hvs_bind(session, &g_resource, &clock,
                           BCM2711_HVS_OUTPUT_0, 0u, 32u) == 0);
  assert(session->identity == session && session->ready &&
         !session->clock_initialized && !session->clock_acquired &&
         !session->fault && g_hvs_reads == 0u && g_hvs_writes == 0u &&
         g_clock_init == 0u);
}

static void test_bind_initialize_and_window(void)
{
  struct raspi4b_hvs_resources_s bad;
  struct firmware_clock_s clock = make_clock();
  struct raspi4b_hvs_s session;
  struct bcm2711_hvs_ops_s ops;
  uint32_t value;

  reset_model();
  memset(&session, 0, sizeof(session));
  assert(raspi4b_hvs_bind(NULL, &g_resource, &clock,
                           BCM2711_HVS_OUTPUT_0, 0u, 32u) == -EINVAL);
  assert(raspi4b_hvs_bind(&session, NULL, &clock,
                           BCM2711_HVS_OUTPUT_0, 0u, 32u) == -EINVAL);
  assert(raspi4b_hvs_bind(&session, &g_resource, NULL,
                           BCM2711_HVS_OUTPUT_0, 0u, 32u) ==
         -EINVAL);
  bad = g_resource;
  bad.active = false;
  assert(raspi4b_hvs_bind(&session, &bad, &clock,
                           BCM2711_HVS_OUTPUT_0, 0u, 32u) == -ENODEV);
  bad = g_resource;
  bad.base++;
  assert(raspi4b_hvs_bind(&session, &bad, &clock,
                           BCM2711_HVS_OUTPUT_0, 0u, 32u) == -ENODEV);
  assert(raspi4b_hvs_bind(&session, &g_resource, &clock,
                           BCM2711_HVS_OUTPUT_0, 3u, 32u) ==
         -EINVAL);
  assert(raspi4b_hvs_bind(&session, &g_resource, &clock,
                           BCM2711_HVS_OUTPUT_0, 0u, 31u) ==
         -EINVAL);
  bind_ok(&session);
  assert(raspi4b_hvs_bind(&session, &g_resource, &clock,
                           BCM2711_HVS_OUTPUT_0, 0u, 32u) ==
         -EBUSY);

  ops = session.controller.ops;
  assert(ops.read32(ops.context, BASE, 0x00u, &value) == 0);
  assert(ops.read32(ops.context, BASE, 0x08u, &value) == -EINVAL);
  assert(ops.read32(ops.context, BASE + 4u, 0x00u, &value) == -EINVAL);
  assert(ops.read32(ops.context, BASE, 0x02u, &value) == -EINVAL);
  assert(ops.read32(ops.context, BASE, 0x8000u, &value) == -EINVAL);
  assert(ops.read32(ops.context, BASE, 0x30u, &value) == 0);
  assert(ops.read32(ops.context, BASE, 0x34u, &value) == 0);
  assert(ops.read32(ops.context, BASE, 0x38u, &value) == 0);
  assert(ops.read32(ops.context, BASE, 0x4000u, &value) == 0);
  assert(ops.write32(ops.context, BASE, 0x0300u, 0u) == -EINVAL);
  assert(ops.write32(ops.context, BASE, 0x6cu, 0u) == 0);
  g_fail_read_once = g_hvs_reads + 1u;
  assert(ops.read32(ops.context, BASE, 0x00u, &value) == -EIO);
  assert(raspi4b_hvs_close(&session) == 0 && session.identity == NULL);

  reset_model();
  memset(&session, 0, sizeof(session));
  g_resource.active = false;
  assert(raspi4b_hvs_initialize(&session, BCM2711_HVS_OUTPUT_0,
                                 0u, 32u) == -ENODEV);
  assert(g_provider_calls == 0u && g_hvs_reads == 0u &&
         g_hvs_writes == 0u);
  g_resource.active = true;
  assert(raspi4b_hvs_initialize(&session, BCM2711_HVS_OUTPUT_0,
                                 0u, 32u) == 0);
  assert(g_provider_calls == 1u && session.ready && g_hvs_reads == 0u &&
         g_hvs_writes == 0u);
  assert(raspi4b_hvs_close(&session) == 0);
}

static void test_start_stop_and_invalid_input(void)
{
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();
  struct bcm2711_hvs_framebuffer_s bad;
  struct raspi4b_hvs_s session;

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hvs_start(&session, NULL) == -EINVAL);
  bad = framebuffer;
  bad.width = 0u;
  assert(raspi4b_hvs_start(&session, &bad) == -EINVAL);
  assert(g_clock_init == 0u && g_clock_acquire == 0u && g_clock_set == 0u &&
         g_hvs_writes == 0u);

  assert(raspi4b_hvs_start(&session, &framebuffer) == 0);
  assert(session.controller.active && !session.controller.fault &&
         session.clock_session.acquired && session.clock_initialized &&
         session.clock_acquired && !session.fault &&
         g_clock_init == 1u && g_clock_acquire == 1u && g_clock_set == 1u &&
         g_hvs_writes > 20u);
  assert((g_regs[DISPCTRL0 / 4u] & CONTROL_ENABLE) != 0u);
  assert(raspi4b_hvs_start(&session, &framebuffer) == -EBUSY);
  assert(raspi4b_hvs_stop(&session) == 0);
  assert(!session.controller.active && !session.clock_session.acquired &&
         !session.clock_initialized && !session.clock_acquired &&
         !session.fault && g_clock_restore == 1u &&
         (g_regs[DISPCTRL0 / 4u] & CONTROL_ENABLE) == 0u);
  assert(raspi4b_hvs_close(&session) == 0 && session.identity == NULL);
}

static void test_clock_failures(void)
{
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();
  struct raspi4b_hvs_s session;

  reset_model();
  bind_ok(&session);
  g_fail_clock_init = true;
  assert(raspi4b_hvs_start(&session, &framebuffer) == -EIO);
  assert(session.fault && !session.clock_initialized &&
         !session.clock_acquired && g_hvs_writes == 0u);
  g_fail_clock_init = false;
  assert(raspi4b_hvs_recover_close(&session) == 0 && !session.fault);
  assert(g_clock_recover == 0u);
  assert(raspi4b_hvs_start(&session, &framebuffer) == 0);
  assert(raspi4b_hvs_stop(&session) == 0);

  reset_model();
  bind_ok(&session);
  g_fail_clock_acquire = true;
  assert(raspi4b_hvs_start(&session, &framebuffer) == -EIO);
  assert(session.fault && session.clock_initialized &&
         !session.clock_acquired && g_hvs_writes == 0u);
  g_fail_clock_acquire = false;
  assert(raspi4b_hvs_recover_close(&session) == 0 && !session.fault);
  assert(g_clock_recover == 0u);

  reset_model();
  bind_ok(&session);
  g_fail_clock_set = true;
  assert(raspi4b_hvs_start(&session, &framebuffer) == -EIO);
  assert(session.fault && session.clock_acquired && g_hvs_writes == 0u);
  g_fail_clock_set = false;
  assert(raspi4b_hvs_recover_close(&session) == 0 && !session.fault);
  assert(g_clock_recover == 1u && !session.clock_acquired);
}

static void test_flip_lifecycle(void)
{
  struct bcm2711_hvs_framebuffer_s first = make_framebuffer();
  struct bcm2711_hvs_framebuffer_s second = first;
  struct raspi4b_hvs_s session;

  second.dma_address = UINT32_C(0x200000);
  reset_model();
  bind_ok(&session);
  assert(raspi4b_hvs_prepare_flip(&session, &first, 64u) == -EBUSY);
  assert(raspi4b_hvs_commit_flip(&session) == -EBUSY);
  assert(raspi4b_hvs_complete_flip(&session) == -EBUSY);
  assert(raspi4b_hvs_abort_flip(&session) == -EBUSY);
  assert(raspi4b_hvs_start(&session, &first) == 0);
  assert(raspi4b_hvs_prepare_flip(&session, &second, 64u) == 0);
  assert(session.controller.flip_to_dlist_dword == 64u);
  assert(raspi4b_hvs_commit_flip(&session) == 0);
  g_regs[0x30u / 4u] = 64u;
  assert(session.controller.flip_committed);
  assert(raspi4b_hvs_abort_flip(&session) == -EBUSY &&
         session.controller.flip_pending);
  assert(raspi4b_hvs_complete_flip(&session) == 0 &&
         session.controller.flip_sequence == 1u);
  assert(raspi4b_hvs_prepare_flip(&session, &first, 32u) == 0);
  assert(raspi4b_hvs_abort_flip(&session) == 0);

  g_interrupt = true;
  assert(raspi4b_hvs_prepare_flip(&session, &first, 32u) == -EPERM);
  assert(raspi4b_hvs_commit_flip(&session) == -EPERM);
  assert(raspi4b_hvs_complete_flip(&session) == -EPERM);
  assert(raspi4b_hvs_abort_flip(&session) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hvs_stop(&session) == 0);
  assert(raspi4b_hvs_close(&session) == 0);
}

static void test_hvs_and_stop_recovery(void)
{
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();
  struct raspi4b_hvs_s session;

  reset_model();
  bind_ok(&session);
  g_skip_write = 11u;
  assert(raspi4b_hvs_start(&session, &framebuffer) == -EUCLEAN);
  assert(session.fault && session.controller.active &&
         session.controller.fault && session.clock_acquired);
  g_skip_write = 0u;
  assert(raspi4b_hvs_recover_close(&session) == 0);
  assert(!session.fault && !session.controller.fault &&
         !session.controller.active && !session.clock_acquired &&
         g_clock_recover == 1u &&
         (g_regs[DISPCTRL0 / 4u] & CONTROL_ENABLE) == 0u);
  assert(raspi4b_hvs_start(&session, &framebuffer) == 0);
  assert(raspi4b_hvs_stop(&session) == 0);

  reset_model();
  bind_ok(&session);
  assert(raspi4b_hvs_start(&session, &framebuffer) == 0);
  g_fail_clock_restore_once = true;
  assert(raspi4b_hvs_stop(&session) == -EIO);
  assert(session.fault && !session.controller.active &&
         !session.controller.fault && session.clock_acquired);
  {
    unsigned int writes = g_hvs_writes;

    assert(raspi4b_hvs_recover_close(&session) == 0);
    assert(g_hvs_writes == writes);
  }
  assert(!session.fault && !session.clock_acquired &&
         g_clock_recover == 1u);
}

static void test_interrupt_rejection(void)
{
  struct bcm2711_hvs_framebuffer_s framebuffer = make_framebuffer();
  struct raspi4b_hvs_s session;

  reset_model();
  bind_ok(&session);
  g_interrupt = true;
  assert(raspi4b_hvs_start(&session, &framebuffer) == -EPERM);
  assert(g_clock_init == 0u && g_hvs_writes == 0u);
  g_interrupt = false;
  assert(raspi4b_hvs_start(&session, &framebuffer) == 0);
  g_interrupt = true;
  assert(raspi4b_hvs_stop(&session) == -EPERM);
  assert(raspi4b_hvs_recover_close(&session) == -EPERM);
  assert(raspi4b_hvs_close(&session) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_hvs_stop(&session) == 0);
}

int main(void)
{
  reset_model();
  test_bind_initialize_and_window();
  test_start_stop_and_invalid_input();
  test_clock_failures();
  test_flip_lifecycle();
  test_hvs_and_stop_recovery();
  test_interrupt_rejection();
  puts("Pi 4B HVS clock/MMIO session tests passed.");
  return 0;
}
