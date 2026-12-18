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

static int raspi4b_genet_link_write(const void *context, unsigned int reg,
                                    unsigned int value)
{
  return raspi4b_genet_phy_write(context, reg, value);
}

int raspi4b_genet_restart_autoneg(
  const struct raspi4b_genet_resources_s *resources)
{
  if (resources == NULL)
    {
      return -EINVAL;
    }

  return mii_restart_autoneg(raspi4b_genet_link_read,
                             raspi4b_genet_link_write, resources);
}

int raspi4b_genet_phy_id(const struct raspi4b_genet_resources_s *resources,
                         unsigned long *id)
{
  if (resources == NULL || id == NULL)
    {
      return -EINVAL;
    }

  return mii_phy_id(raspi4b_genet_link_read, resources, id);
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

int raspi4b_genet_phy_initialize(
  const struct raspi4b_genet_resources_s *resources,
  struct mii_phy_config_s *snapshot)
{
  if (resources == NULL)
    {
      return -EINVAL;
    }

  return mii_phy_initialize(raspi4b_genet_link_read,
                            raspi4b_genet_link_write, resources, snapshot);
}

int raspi4b_genet_limit_speed(
  const struct raspi4b_genet_resources_s *resources, unsigned int max_speed,
  struct mii_phy_config_s *snapshot)
{
  if (resources == NULL)
    {
      return -EINVAL;
    }

  return mii_phy_limit_speed(raspi4b_genet_link_read, raspi4b_genet_link_write,
                              resources, max_speed, snapshot);
}

int raspi4b_genet_phy_restore(
  const struct raspi4b_genet_resources_s *resources,
  const struct mii_phy_config_s *snapshot)
{
  if (resources == NULL)
    {
      return -EINVAL;
    }

  return mii_phy_restore(raspi4b_genet_link_read,
                         raspi4b_genet_link_write, resources, snapshot);
}

int raspi4b_genet_wait_link(
  const struct raspi4b_genet_resources_s *resources,
  unsigned int timeout_ms, struct raspi4b_genet_link_s *link)
{
  struct mii_link_s result;
  int ret;

  if (resources == NULL || link == NULL)
    {
      return -EINVAL;
    }

  ret = mii_phy_wait_link(raspi4b_genet_link_read, resources,
                          timeout_ms, &result);
  if (ret < 0)
    {
      return ret;
    }

  link->speed_mbps = result.speed_mbps;
  link->full_duplex = result.full_duplex;
  return 0;
}
