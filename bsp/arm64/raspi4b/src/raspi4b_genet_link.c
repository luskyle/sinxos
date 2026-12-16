/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet_link.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"

#include "drivers/net/phy/mii_link.h"
#include "raspi4b_genet.h"

static int raspi4b_genet_link_read(const void *context, unsigned int reg,
                                   unsigned int *value)
{
  return raspi4b_genet_phy_read(context, reg, value);
}

int raspi4b_genet_negotiated_link(
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_link_s *link)
{
  struct mii_link_s result;
  int ret;

  if (resources == NULL || link == NULL)
    {
      return -EINVAL;
    }

  ret = mii_negotiated_link(raspi4b_genet_link_read, resources, &result);
  if (ret < 0)
    {
      return ret;
    }

  link->speed_mbps = result.speed_mbps;
  link->full_duplex = result.full_duplex;
  return 0;
}
