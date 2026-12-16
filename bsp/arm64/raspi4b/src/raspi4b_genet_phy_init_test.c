/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet_phy_init_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"

#include "drivers/net/phy/mii_link.h"
#include "raspi4b_genet.h"

#define PHY_INIT_LINK_TIMEOUT_MS 5000u

int raspi4b_genet_phy_init_selftest(
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_phy_init_result_s *result)
{
  struct mii_phy_config_s snapshot;
  struct raspi4b_genet_link_s before;
  struct raspi4b_genet_link_s after;
  struct raspi4b_genet_link_s restored;
  int link_ret;
  int restore_ret;
  int wait_ret;
  int ret;

  if (resources == NULL || result == NULL)
    {
      return -EINVAL;
    }

  ret = raspi4b_genet_negotiated_link(resources, &before);
  if (ret < 0)
    {
      return ret;
    }

  ret = raspi4b_genet_phy_initialize(resources, &snapshot);
  if (ret < 0)
    {
      return ret;
    }

  result->original_control = snapshot.control;
  result->original_advertise = snapshot.advertise;
  result->original_gig_control = snapshot.gig_control;
  result->speed_mbps = 0;
  result->full_duplex = 0;

  link_ret = raspi4b_genet_wait_link(resources, PHY_INIT_LINK_TIMEOUT_MS,
                                      &after);
  restore_ret = raspi4b_genet_phy_restore(resources, &snapshot);
  wait_ret = -EUCLEAN;
  if (restore_ret == 0)
    {
      wait_ret = raspi4b_genet_wait_link(resources,
                                          PHY_INIT_LINK_TIMEOUT_MS,
                                          &restored);
      if (wait_ret == 0)
        {
          if (restored.speed_mbps != before.speed_mbps ||
              restored.full_duplex != before.full_duplex)
            {
              wait_ret = -EIO;
            }
          else
            {
              result->speed_mbps = restored.speed_mbps;
              result->full_duplex = restored.full_duplex;
            }
        }
    }

  if (link_ret < 0)
    {
      return link_ret;
    }

  return restore_ret < 0 ? restore_ret : wait_ret;
}
