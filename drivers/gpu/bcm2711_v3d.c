/****************************************************************************
 * drivers/gpu/bcm2711_v3d.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"

#include "bcm2711_v3d.h"

/* Hub/core identification offsets published by the V3D 4.x register
 * interface. This driver only consumes the read-only identification words;
 * reset, MMU and command-stream ownership remain outside this layer. */

#define V3D_HUB_IDENT0_OFFSET  0x00008u
#define V3D_HUB_IDENT1_OFFSET  0x0000cu
#define V3D_HUB_IDENT2_OFFSET  0x00010u
#define V3D_HUB_IDENT3_OFFSET  0x00014u
#define V3D_CORE_IDENT0_OFFSET 0x00000u
#define V3D_CORE_IDENT1_OFFSET 0x00004u
#define V3D_CORE_IDENT2_OFFSET 0x00008u

#define V3D_HUB_IDENT1_TVER_SHIFT  0u
#define V3D_HUB_IDENT1_REV_SHIFT   4u
#define V3D_HUB_IDENT1_CORE_SHIFT  8u
#define V3D_HUB_IDENT1_HOST_SHIFT  12u
#define V3D_HUB_IDENT1_FIELD_MASK  0x0fu
#define V3D_HUB_IDENT1_WITH_MSO    (1u << 19)
#define V3D_HUB_IDENT1_WITH_TSY    (1u << 18)
#define V3D_HUB_IDENT1_WITH_TFU    (1u << 17)
#define V3D_HUB_IDENT1_WITH_L3C    (1u << 16)
#define V3D_HUB_IDENT2_WITH_MMU    (1u << 8)

static uint32_t v3d_field(uint32_t value, unsigned int shift)
{
  return (value >> shift) & V3D_HUB_IDENT1_FIELD_MASK;
}

int bcm2711_v3d_read_identity(const struct bcm2711_v3d_ops_s *ops,
                              void *context, uintptr_t hub_base,
                              uintptr_t core_base,
                              struct bcm2711_v3d_identity_s *identity)
{
  struct bcm2711_v3d_identity_s result;
  int ret;

  if (ops == NULL || ops->read32 == NULL || identity == NULL ||
      hub_base == 0 || core_base == 0 || (hub_base & 3u) != 0 ||
      (core_base & 3u) != 0 || hub_base == core_base)
    {
      return -EINVAL;
    }

  result = (struct bcm2711_v3d_identity_s)
    {
      .hub_base = hub_base,
      .core_base = core_base
    };

  ret = ops->read32(context, hub_base, V3D_HUB_IDENT0_OFFSET,
                    &result.hub_ident0);
  if (ret == 0)
    {
      ret = ops->read32(context, hub_base, V3D_HUB_IDENT1_OFFSET,
                        &result.hub_ident1);
    }
  if (ret == 0)
    {
      ret = ops->read32(context, hub_base, V3D_HUB_IDENT2_OFFSET,
                        &result.hub_ident2);
    }
  if (ret == 0)
    {
      ret = ops->read32(context, hub_base, V3D_HUB_IDENT3_OFFSET,
                        &result.hub_ident3);
    }
  if (ret == 0)
    {
      ret = ops->read32(context, core_base, V3D_CORE_IDENT0_OFFSET,
                        &result.core_ident0);
    }
  if (ret == 0)
    {
      ret = ops->read32(context, core_base, V3D_CORE_IDENT1_OFFSET,
                        &result.core_ident1);
    }
  if (ret == 0)
    {
      ret = ops->read32(context, core_base, V3D_CORE_IDENT2_OFFSET,
                        &result.core_ident2);
    }
  if (ret < 0)
    {
      return ret;
    }

  result.technology_version = (uint8_t)(
    v3d_field(result.hub_ident1, V3D_HUB_IDENT1_TVER_SHIFT) * 10u +
    v3d_field(result.hub_ident1, V3D_HUB_IDENT1_REV_SHIFT));
  result.revision = (uint8_t)v3d_field(result.hub_ident1,
                                       V3D_HUB_IDENT1_REV_SHIFT);
  result.cores = (uint8_t)v3d_field(result.hub_ident1,
                                    V3D_HUB_IDENT1_CORE_SHIFT);
  result.hosts = (uint8_t)v3d_field(result.hub_ident1,
                                    V3D_HUB_IDENT1_HOST_SHIFT);
  result.has_mmu = (result.hub_ident2 & V3D_HUB_IDENT2_WITH_MMU) != 0;
  result.has_l3_cache = (result.hub_ident1 &
                         V3D_HUB_IDENT1_WITH_L3C) != 0;
  result.has_tfu = (result.hub_ident1 & V3D_HUB_IDENT1_WITH_TFU) != 0;
  result.has_tsy = (result.hub_ident1 & V3D_HUB_IDENT1_WITH_TSY) != 0;
  result.has_mso = (result.hub_ident1 & V3D_HUB_IDENT1_WITH_MSO) != 0;

  if (result.technology_version != BCM2711_V3D_TECH_VERSION)
    {
      return -ENODEV;
    }

  if (result.cores != 1 || !result.has_mmu ||
      result.core_ident0 == UINT32_MAX ||
      result.core_ident1 == UINT32_MAX ||
      result.core_ident2 == UINT32_MAX)
    {
      return -ENOTSUP;
    }

  *identity = result;
  return 0;
}
