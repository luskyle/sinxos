/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"

#include "raspi4b_dsi_native.h"

#define DSI0 0x7e209000u
#define DSI1 0x7e700000u

static uint32_t g_regs[0x90u / sizeof(uint32_t)];
static uintptr_t g_base;
static size_t g_size;
static unsigned int g_reads;
static unsigned int g_writes;
static unsigned int g_delays;
static bool g_all_ones;

uint32_t getreg32(unsigned long address)
{
  assert(address >= g_base &&
         (address < g_base + g_size ||
          (g_size == 0x8cu && address == g_base + g_size)) &&
         ((address - g_base) & 3u) == 0u);
  g_reads++;
  return g_all_ones ? UINT32_MAX : g_regs[(address - g_base) / 4u];
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(address >= g_base && address < g_base + g_size &&
         ((address - g_base) & 3u) == 0u);
  g_writes++;
  g_regs[(address - g_base) / 4u] = value;
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 1u || microseconds == 1000u);
  g_delays++;
}

static struct raspi4b_csi_dsi_resources_s resources(unsigned int index)
{
  struct raspi4b_csi_dsi_resources_s result;

  memset(&result, 0, sizeof(result));
  result.active_count = 1u;
  result.dsi[index].present = true;
  result.dsi[index].active = true;
  result.dsi[index].base = index == 0u ? DSI0 : DSI1;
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

int main(void)
{
  struct raspi4b_csi_dsi_resources_s r = resources(0u);
  struct raspi4b_dsi_native_s native = { 0 };

  memset(g_regs, 0, sizeof(g_regs));
  g_base = DSI0;
  g_size = 0x78u;
  g_reads = g_writes = g_delays = 0;
  g_all_ones = false;

  assert(raspi4b_dsi_native_initialize(
    NULL, &r, 0u, BCM2711_DSI_FORMAT_RGB888) == -EINVAL);
  assert(raspi4b_dsi_native_initialize(
    &native, NULL, 0u, BCM2711_DSI_FORMAT_RGB888) == -EINVAL);
  assert(raspi4b_dsi_native_initialize(
    &native, &r, 2u, BCM2711_DSI_FORMAT_RGB888) == -EINVAL);
  r = resources(0u);
  r.dsi[0].active = false;
  assert(raspi4b_dsi_native_initialize(
    &native, &r, 0u, BCM2711_DSI_FORMAT_RGB888) == -ENODEV);
  r = resources(0u);
  r.dsi[0].base++;
  assert(raspi4b_dsi_native_initialize(
    &native, &r, 0u, BCM2711_DSI_FORMAT_RGB888) == -ENODEV);
  r = resources(0u);
  r.dsi[0].irq = 140u;
  assert(raspi4b_dsi_native_initialize(
    &native, &r, 0u, BCM2711_DSI_FORMAT_RGB888) == -ENODEV);
  r = resources(0u);
  r.dsi[0].phy_clock = 35u;
  assert(raspi4b_dsi_native_initialize(
    &native, &r, 0u, BCM2711_DSI_FORMAT_RGB888) == -ENODEV);
  r = resources(0u);
  r.dsi[0].power_domain = 18u;
  assert(raspi4b_dsi_native_initialize(
    &native, &r, 0u, BCM2711_DSI_FORMAT_RGB888) == -ENODEV);
  assert(g_reads == 0u && g_writes == 0u && native.identity == NULL);

  r = resources(0u);
  assert(raspi4b_dsi_native_initialize(
    &native, &r, 0u, BCM2711_DSI_FORMAT_RGB888) == 0 &&
    native.identity == &native && native.ready &&
    native.controller.config.variant == BCM2711_DSI0 &&
    native.controller.config.lanes == 4u &&
    !native.controller.config.clock_noncontinuous &&
    g_reads == 0u && g_writes == 0u);
  assert(raspi4b_dsi_native_initialize(
    &native, &r, 0u, BCM2711_DSI_FORMAT_RGB888) == -EBUSY);

  g_regs[0x74u / 4u] = BCM2711_DSI_ID_VALUE;
  assert(bcm2711_dsi_identify(&native.controller) == 0 &&
         native.controller.identified && g_reads == 1u);
  struct bcm2711_dsi_ops_s ops = *raspi4b_dsi_native_ops();
  uint32_t value = 0;
  ops.context = &native;
  assert(ops.write32(&native, DSI0, 0x40u, 0x1234u) == 0 &&
         ops.read32(&native, DSI0, 0x40u, &value) == 0 &&
         value == 0x1234u);
  assert(ops.write32(&native, DSI0, 0x74u, 0u) == -EINVAL &&
         ops.write32(&native, DSI0, 0x70u, 0u) == -EINVAL &&
         ops.read32(&native, DSI1, 0x40u, &value) == -EINVAL &&
         ops.read32(&native, DSI0, 0x41u, &value) == -EINVAL &&
         ops.read32(&native, DSI0, 0x40u, NULL) == -EINVAL);
  assert(ops.delay_us(&native, 1u) == 0 && g_delays == 1u);
  assert(ops.delay_us(&native, 0u) == -EINVAL);
  g_all_ones = true;
  assert(ops.read32(&native, DSI0, 0x40u, &value) == -EIO);
  g_all_ones = false;

  g_regs[0x74u / 4u] = BCM2711_DSI_ID_VALUE;
  assert(bcm2711_dsi_start(&native.controller, 500000000u) == 0 &&
         native.controller.active && g_delays == 2u);
  assert(bcm2711_dsi_stop(&native.controller) == 0 &&
         !native.controller.active);
  assert(bcm2711_dsi_uninitialize(&native.controller) == 0);
  memset(&native, 0, sizeof(native));

  /* DSI1 exposes its distinct register map and noncontinuous clock flag. */
  g_base = DSI1;
  g_size = 0x8cu;
  memset(g_regs, 0, sizeof(g_regs));
  g_regs[0x8cu / 4u] = BCM2711_DSI_ID_VALUE;
  r = resources(1u);
  assert(raspi4b_dsi_native_initialize(
    &native, &r, 1u, BCM2711_DSI_FORMAT_RGB666) == 0 &&
    native.controller.config.variant == BCM2711_DSI1 &&
    native.controller.config.lanes == 3u &&
    native.controller.config.clock_noncontinuous &&
    native.lanes == 3u && native.irq == 140u &&
    native.power_domain == 18u);
  ops = *raspi4b_dsi_native_ops();
  ops.context = &native;
  assert(ops.write32(&native, DSI1, 0x70u, 0x77u) == 0);
  assert(ops.write32(&native, DSI1, 0x8cu, 0u) == -EINVAL);
  assert(ops.read32(&native, DSI1, 0x78u, &value) == -EINVAL);
  assert(ops.read32(&native, DSI1, 0x90u, &value) == -EINVAL);
  assert(bcm2711_dsi_identify(&native.controller) == 0);
  assert(bcm2711_dsi_uninitialize(&native.controller) == 0);

  /* A lane/format combination without an integral divider is rejected. */
  memset(&native, 0, sizeof(native));
  assert(raspi4b_dsi_native_initialize(
    &native, &r, 1u, BCM2711_DSI_FORMAT_RGB565) == -EINVAL &&
    native.identity == NULL);

  puts("Raspberry Pi 4B DSI native provider tests passed.");
  return 0;
}
