/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_unicam_native.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_unicam_native.h"

#define UNICAM0_BASE       0x7e800000u
#define UNICAM1_BASE       0x7e801000u
#define UNICAM_CORE_SIZE   0x800u
#define UNICAM0_CONTROL    0x7e802000u
#define UNICAM1_CONTROL    0x7e802004u
#define UNICAM_CONTROL_SIZE 4u

static bool unicam_native_valid(const struct raspi4b_unicam_native_s *native)
{
  return native != NULL && native->identity == native && native->ready;
}

static bool unicam_native_offset(bool write, uint32_t offset)
{
  switch (offset)
    {
    case 0x000u: /* CTRL */
    case 0x004u: /* STA, W1C */
    case 0x008u: /* ANA */
    case 0x00cu: /* PRI */
    case 0x010u: /* CLK */
    case 0x014u: /* CLT */
    case 0x018u: /* DAT0 */
    case 0x01cu: /* DAT1 */
    case 0x020u: /* DAT2 */
    case 0x024u: /* DAT3 */
    case 0x028u: /* DLT */
    case 0x02cu: /* CMP0 */
    case 0x100u: /* ICTL */
    case 0x104u: /* ISTA, W1C */
    case 0x108u: /* IDI0 */
    case 0x10cu: /* IPIPE */
    case 0x110u: /* IBSA0 */
    case 0x114u: /* IBEA0 */
    case 0x118u: /* IBLS */
    case 0x120u: /* IHWIN */
    case 0x128u: /* IVWIN */
    case 0x400u: /* MISC */
      return true;

    case 0x11cu: /* IBWP is observation-only. */
      return !write;

    default:
      return false;
    }
}

static int native_read32(void *context, uintptr_t base, uint32_t offset,
                         uint32_t *value)
{
  struct raspi4b_unicam_native_s *native = context;
  uint32_t result;

  if (!unicam_native_valid(native) || value == NULL || (offset & 3u) != 0)
    {
      return -EINVAL;
    }
  if (base == native->control_base && offset == 0 &&
      native->control_size >= sizeof(uint32_t))
    {
      result = getreg32((unsigned long)base);
      if (result == UINT32_MAX)
        {
          return -EIO;
        }
      *value = result;
      return 0;
    }
  if (base != native->base || offset > native->size - sizeof(uint32_t) ||
      !unicam_native_offset(false, offset))
    {
      return -EINVAL;
    }
  result = getreg32((unsigned long)(base + offset));
  if (result == UINT32_MAX)
    {
      return -EIO;
    }
  *value = result;
  return 0;
}

static int native_write32(void *context, uintptr_t base, uint32_t offset,
                          uint32_t value)
{
  struct raspi4b_unicam_native_s *native = context;

  if (!unicam_native_valid(native) || (offset & 3u) != 0)
    {
      return -EINVAL;
    }
  if (base == native->control_base && offset == 0 &&
      native->control_size >= sizeof(uint32_t))
    {
      putreg32(value, (unsigned long)base);
      return 0;
    }
  if (base != native->base || offset > native->size - sizeof(uint32_t) ||
      !unicam_native_offset(true, offset))
    {
      return -EINVAL;
    }
  putreg32(value, (unsigned long)(base + offset));
  return 0;
}

static void native_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static void native_relax(void *context)
{
  (void)context;
  up_udelay(1);
}

static const struct bcm2835_unicam_ops_s g_native_core_ops =
{
  .read32 = native_read32,
  .write32 = native_write32,
  .barrier = native_barrier,
  .relax = native_relax
};

static int native_dma_window(uintptr_t cpu, uint32_t dma, size_t size)
{
  if (cpu == 0 || dma == 0 || size == 0 ||
      cpu > UINTPTR_MAX - size || (uint64_t)dma + size > UINT32_MAX)
    {
      return -EINVAL;
    }
  return 0;
}

int raspi4b_unicam_native_initialize(
  struct raspi4b_unicam_native_s *native,
  const struct raspi4b_csi_dsi_resources_s *resources, unsigned int index)
{
  const struct raspi4b_csi_resources_s *csi;
  struct raspi4b_unicam_native_s local;
  uintptr_t expected_base;
  uintptr_t expected_control;
  unsigned int expected_lanes;

  if (native == NULL || resources == NULL || index >= 2u)
    {
      return -EINVAL;
    }
  if (native->identity != NULL)
    {
      return -EBUSY;
    }
  csi = &resources->csi[index];
  expected_base = index == 0 ? UNICAM0_BASE : UNICAM1_BASE;
  expected_control = index == 0 ? UNICAM0_CONTROL : UNICAM1_CONTROL;
  expected_lanes = index == 1 ? 2u : 4u;
  if (!csi->present || !csi->active || csi->base != expected_base ||
      csi->size != UNICAM_CORE_SIZE ||
      csi->control_base != expected_control ||
      csi->control_size != UNICAM_CONTROL_SIZE ||
      csi->irq != (index == 0 ? 134u : 135u) ||
      csi->lane_count == 0 || csi->lane_count > expected_lanes)
    {
      return -ENODEV;
    }

  memset(&local, 0, sizeof(local));
  local.base = expected_base;
  local.size = UNICAM_CORE_SIZE;
  local.control_base = expected_control;
  local.control_size = UNICAM_CONTROL_SIZE;
  local.maximum_lanes = expected_lanes;
  local.identity = native;
  local.ready = true;
  *native = local;
  return 0;
}

const struct bcm2835_unicam_ops_s *raspi4b_unicam_native_core_ops(void)
{
  return &g_native_core_ops;
}

int raspi4b_unicam_native_before_dma(void *context, uintptr_t cpu,
                                     uint32_t dma, size_t size)
{
  struct raspi4b_unicam_native_s *native = context;
  int ret;

  if (!unicam_native_valid(native))
    {
      return -ENODEV;
    }
  ret = native_dma_window(cpu, dma, size);
  if (ret < 0)
    {
      return ret;
    }
  up_invalidate_dcache(cpu, cpu + size);
  ARM64_DSB();
  return 0;
}

int raspi4b_unicam_native_after_dma(void *context, uintptr_t cpu,
                                    uint32_t dma, size_t size)
{
  struct raspi4b_unicam_native_s *native = context;
  int ret;

  if (!unicam_native_valid(native))
    {
      return -ENODEV;
    }
  ret = native_dma_window(cpu, dma, size);
  if (ret < 0)
    {
      return ret;
    }
  up_invalidate_dcache(cpu, cpu + size);
  ARM64_DSB();
  return 0;
}
