/****************************************************************************
 * drivers/net/bcmgenet/bcmgenet_address.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

static inline int bcmgenet_mac_valid(const unsigned char address[6])
{
  unsigned int nonzero = 0;
  unsigned int i;

  if (address == 0 || (address[0] & 1u) != 0)
    {
      return 0;
    }

  for (i = 0; i < 6; i++)
    {
      nonzero |= address[i];
    }

  return nonzero != 0;
}
