/****************************************************************************
 * drivers/media/bcm2711_rpivid.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Register offsets and interrupt status fields cross-checked against
 * Linux rpi-6.6.y drivers/staging/media/rpivid/rpivid_hw.h and rpivid_hw.c
 * (GPL-2.0). This is an independent Apache-2.0 read-only implementation.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid.h"

#define RPIVID_ARG_IC_ICTRL        UINT32_C(0x0000)
#define RPIVID_RPI_VERSION         UINT32_C(0x003c)
#define RPIVID_ICTRL_ACTIVE1_STS   (UINT32_C(1) << 3)
#define RPIVID_ICTRL_ACTIVE2_STS   (UINT32_C(1) << 7)

static bool rpivid_windows_disjoint(uintptr_t first, uint32_t first_size,
                                    uintptr_t second, uint32_t second_size)
{
  if (first > UINTPTR_MAX - (first_size - 1u) ||
      second > UINTPTR_MAX - (second_size - 1u))
    {
      return false;
    }
  return first + first_size <= second ||
         second + second_size <= first;
}

int bcm2711_rpivid_read_identity(
  const struct bcm2711_rpivid_ops_s *ops, void *context,
  uintptr_t intc_base, uintptr_t hevc_base,
  struct bcm2711_rpivid_identity_s *identity)
{
  struct bcm2711_rpivid_identity_s local;
  int ret;

  if (ops == NULL || ops->read32 == NULL || identity == NULL ||
      intc_base == 0 || hevc_base == 0 || (intc_base & 3u) != 0 ||
      (hevc_base & 3u) != 0 ||
      !rpivid_windows_disjoint(intc_base, BCM2711_RPIVID_INTC_SIZE,
                               hevc_base, BCM2711_RPIVID_HEVC_SIZE))
    {
      return -EINVAL;
    }

  memset(&local, 0, sizeof(local));
  local.intc_base = intc_base;
  local.hevc_base = hevc_base;
  ret = ops->read32(context, intc_base, RPIVID_ARG_IC_ICTRL,
                    &local.ictrl);
  if (ret == 0)
    {
      ret = ops->read32(context, hevc_base, RPIVID_RPI_VERSION,
                        &local.version);
    }
  if (ret < 0)
    {
      return ret;
    }
  if (local.version == UINT32_MAX)
    {
      return -ENODEV;
    }

  local.active1_status =
    (local.ictrl & RPIVID_ICTRL_ACTIVE1_STS) != 0;
  local.active2_status =
    (local.ictrl & RPIVID_ICTRL_ACTIVE2_STS) != 0;
  *identity = local;
  return 0;
}
