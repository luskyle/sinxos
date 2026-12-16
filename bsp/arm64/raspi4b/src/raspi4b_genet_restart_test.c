/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet_restart_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"

#include "raspi4b_genet.h"

int raspi4b_genet_restart_selftest(
  const struct raspi4b_genet_resources_s *resources)
{
  struct raspi4b_genet_link_s link;
  unsigned long id;
  unsigned int control;
  unsigned int first;
  unsigned int status;
  unsigned int attempt;
  int observed = 0;
  int ret;

  ret = raspi4b_genet_phy_id(resources, &id);
  if (ret < 0)
    {
      return ret;
    }

  ret = raspi4b_genet_negotiated_link(resources, &link);
  if (ret < 0)
    {
      return ret;
    }

  ret = raspi4b_genet_restart_autoneg(resources);
  if (ret < 0)
    {
      return ret;
    }

  for (attempt = 0; attempt < 100; attempt++)
    {
      ret = raspi4b_genet_phy_read(resources, 0, &control);
      if (ret < 0)
        {
          return ret;
        }

      ret = raspi4b_genet_phy_read(resources, 1, &first);
      if (ret < 0)
        {
          return ret;
        }

      ret = raspi4b_genet_phy_read(resources, 1, &status);
      if (ret < 0)
        {
          return ret;
        }

      if ((control & 0x0200u) != 0 || (first & 0x0004u) == 0)
        {
          observed = 1;
        }

      if (observed && (control & 0x0200u) == 0 &&
          (status & 0x0024u) == 0x0024u)
        {
          return raspi4b_genet_negotiated_link(resources, &link);
        }

      up_mdelay(100);
    }

  return -ETIMEDOUT;
}
