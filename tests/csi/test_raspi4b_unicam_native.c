// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"

#include "raspi4b_unicam_native.h"

#define BASE 0x7e800000u
#define CONTROL 0x7e802000u
#define GATE_PASSWORD 0x5a000000u

static uint32_t g_regs[0x800u / 4u];
static uint32_t g_gate;
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_delays;
static unsigned int g_invalidates;
static unsigned int g_scenarios;
static uintptr_t g_cache_start;
static uintptr_t g_cache_end;
static bool g_all_ones;

uint32_t getreg32(unsigned long address)
{
  g_reads++;
  if (address == CONTROL)
    {
      return g_all_ones ? UINT32_MAX : g_gate;
    }
  assert(address >= BASE && address < BASE + 0x800u &&
         ((address - BASE) & 3u) == 0);
  return g_all_ones ? UINT32_MAX : g_regs[(address - BASE) / 4u];
}

void putreg32(uint32_t value, unsigned long address)
{
  g_writes++;
  if (address == CONTROL)
    {
      assert((value & 0xff000000u) == GATE_PASSWORD);
      g_gate = value & 0xffffu;
      return;
    }
  assert(address >= BASE && address < BASE + 0x800u &&
         ((address - BASE) & 3u) == 0);
  g_regs[(address - BASE) / 4u] = value;
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 1u);
  g_delays++;
}

void up_invalidate_dcache(uintptr_t start, uintptr_t end)
{
  g_invalidates++;
  g_cache_start = start;
  g_cache_end = end;
}

static void model_reset(void)
{
  memset(g_regs, 0, sizeof(g_regs));
  g_gate = 0;
  g_reads = 0;
  g_writes = 0;
  g_delays = 0;
  g_invalidates = 0;
  g_cache_start = 0;
  g_cache_end = 0;
  g_all_ones = false;
}

static struct raspi4b_csi_dsi_resources_s resources(unsigned int index)
{
  struct raspi4b_csi_dsi_resources_s r;

  memset(&r, 0, sizeof(r));
  r.active_count = 1;
  r.csi[index].present = true;
  r.csi[index].active = true;
  r.csi[index].base = index == 0 ? 0x7e800000u : 0x7e801000u;
  r.csi[index].size = 0x800u;
  r.csi[index].control_base = index == 0 ? 0x7e802000u : 0x7e802004u;
  r.csi[index].control_size = 4u;
  r.csi[index].irq = index == 0 ? 134u : 135u;
  r.csi[index].lane_count = index == 0 ? 4u : 2u;
  return r;
}

static void initialize_ok(struct raspi4b_unicam_native_s *native)
{
  struct raspi4b_csi_dsi_resources_s r = resources(0);

  memset(native, 0, sizeof(*native));
  assert(raspi4b_unicam_native_initialize(native, &r, 0) == 0);
  assert(native->ready && native->base == BASE && native->size == 0x800u);
  assert(g_reads == 0 && g_writes == 0);
}

static void test_initialize(void)
{
  struct raspi4b_unicam_native_s native;
  struct raspi4b_unicam_native_s sentinel;
  struct raspi4b_csi_dsi_resources_s r;

  model_reset();
  assert(raspi4b_unicam_native_initialize(NULL, NULL, 0) == -EINVAL);
  r = resources(0);
  assert(raspi4b_unicam_native_initialize(&native, &r, 2) == -EINVAL);
  r.csi[0].active = false;
  assert(raspi4b_unicam_native_initialize(&native, &r, 0) == -ENODEV);
  r = resources(0); r.csi[0].base++;
  assert(raspi4b_unicam_native_initialize(&native, &r, 0) == -ENODEV);
  r = resources(0); r.csi[0].size = 0x7ff;
  assert(raspi4b_unicam_native_initialize(&native, &r, 0) == -ENODEV);
  r = resources(0); r.csi[0].control_base++;
  assert(raspi4b_unicam_native_initialize(&native, &r, 0) == -ENODEV);
  r = resources(0); r.csi[0].irq++;
  assert(raspi4b_unicam_native_initialize(&native, &r, 0) == -ENODEV);
  r = resources(0); r.csi[0].lane_count = 0;
  assert(raspi4b_unicam_native_initialize(&native, &r, 0) == -ENODEV);

  r = resources(1);
  memset(&native, 0, sizeof(native));
  assert(raspi4b_unicam_native_initialize(&native, &r, 1) == 0);
  assert(native.base == 0x7e801000u && native.control_base == 0x7e802004u &&
         native.maximum_lanes == 2u);
  r = resources(1);
  assert(raspi4b_unicam_native_initialize(&native, &r, 1) == -EBUSY);

  r = resources(0); r.csi[0].active = false;
  memset(&sentinel, 0x6d, sizeof(sentinel));
  sentinel.identity = NULL;
  native = sentinel;
  assert(raspi4b_unicam_native_initialize(&native, &r, 0) == -ENODEV);
  assert(memcmp(&native, &sentinel, sizeof(native)) == 0);
  g_scenarios++;
}

static void test_allowlist_and_mmio(void)
{
  static const uint32_t offsets[] =
    {
      0x000u, 0x004u, 0x008u, 0x00cu, 0x010u, 0x014u, 0x018u,
      0x01cu, 0x020u, 0x024u, 0x028u, 0x02cu, 0x100u, 0x104u,
      0x108u, 0x10cu, 0x110u, 0x114u, 0x118u, 0x120u, 0x128u,
      0x400u
    };
  struct raspi4b_unicam_native_s native;
  const struct bcm2835_unicam_ops_s *ops = raspi4b_unicam_native_core_ops();
  uint32_t value;
  unsigned int index;

  model_reset();
  initialize_ok(&native);
  for (index = 0; index < sizeof(offsets) / sizeof(offsets[0]); index++)
    {
      uint32_t offset = offsets[index];

      g_regs[offset / 4u] = 0x10203040u + offset;
      assert(ops->read32(&native, BASE, offset, &value) == 0);
      assert(value == 0x10203040u + offset);
      assert(ops->write32(&native, BASE, offset,
                          0x50607080u + offset) == 0);
      assert(g_regs[offset / 4u] == 0x50607080u + offset);
      g_scenarios++;
    }

  g_regs[0x11cu / 4u] = 0x12345678u;
  assert(ops->read32(&native, BASE, 0x11cu, &value) == 0 &&
         value == 0x12345678u);
  assert(ops->write32(&native, BASE, 0x11cu, 1) == -EINVAL);
  assert(ops->read32(&native, BASE, 0x030u, &value) == -EINVAL);
  assert(ops->write32(&native, BASE, 0x030u, 1) == -EINVAL);
  assert(ops->read32(&native, BASE, 0x401u, &value) == -EINVAL);
  assert(ops->read32(&native, BASE + 4u, 0, &value) == -EINVAL);
  assert(ops->read32(&native, BASE, 0, NULL) == -EINVAL);
  assert(ops->read32(NULL, BASE, 0, &value) == -EINVAL);

  g_gate = 0x0055u;
  assert(ops->read32(&native, CONTROL, 0, &value) == 0 && value == 0x55u);
  assert(ops->write32(&native, CONTROL, 0,
                      GATE_PASSWORD | 0x15u) == 0 && g_gate == 0x15u);
  assert(ops->write32(&native, CONTROL, 4u,
                      GATE_PASSWORD | 0x15u) == -EINVAL);

  g_all_ones = true;
  assert(ops->read32(&native, BASE, 0, &value) == -EIO);
  assert(ops->read32(&native, CONTROL, 0, &value) == -EIO);
  assert(ops->read32(&native, BASE, 0x030u, &value) == -EINVAL);
  g_all_ones = false;
  ops->barrier(&native);
  ops->relax(&native);
  ops->relax(&native);
  assert(g_delays == 2);
  g_scenarios++;
}

static void test_cache_windows(void)
{
  struct raspi4b_unicam_native_s native;
  int (*before)(void *, uintptr_t, uint32_t, size_t) =
    raspi4b_unicam_native_before_dma;
  int (*after)(void *, uintptr_t, uint32_t, size_t) =
    raspi4b_unicam_native_after_dma;

  model_reset();
  initialize_ok(&native);
  assert(before(&native, 0x90000000u, 0x10000000u, 1024u) == 0);
  assert(g_invalidates == 1 && g_cache_start == 0x90000000u &&
         g_cache_end == 0x90000400u);
  assert(after(&native, 0x90000000u, 0x10000000u, 1024u) == 0);
  assert(g_invalidates == 2);
  assert(before(&native, 0, 0x1000, 256) == -EINVAL);
  assert(before(&native, 0x90000000u, 0, 256) == -EINVAL);
  assert(before(&native, 0x90000000u, 0x1000, 0) == -EINVAL);
  assert(after(&native, UINTPTR_MAX - 3u, 0x1000, 4) == -EINVAL);
  assert(after(&native, 0x90000000u, 0xffffff00u, 0x100) == -EINVAL);
  assert(after(NULL, 0x90000000u, 0x1000, 256) == -ENODEV);
  g_scenarios++;
}

int main(void)
{
  test_initialize();
  test_allowlist_and_mmio();
  test_cache_windows();

  printf("Raspberry Pi 4B Unicam native tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
