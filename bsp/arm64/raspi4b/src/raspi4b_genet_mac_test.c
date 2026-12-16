/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet_mac_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "drivers/net/bcmgenet/bcmgenet_mac.h"
#include "raspi4b_genet.h"

int raspi4b_genet_mac_selftest(
  const struct raspi4b_genet_resources_s *resources,
  const unsigned char address[6])
{
  struct bcmgenet_mac_snapshot_s snapshot;
  unsigned char temporary[6];
  uint32_t first;
  uint32_t last;
  int ret;

  if (resources == NULL || !bcmgenet_mac_valid(address) ||
      resources->address != RASPI4B_GENET_MMIO_BASE ||
      resources->size != RASPI4B_GENET_MMIO_SIZE)
    {
      return -EINVAL;
    }

  memcpy(temporary, address, sizeof(temporary));
  temporary[0] = (temporary[0] | 2u) & ~1u;
  temporary[5] ^= 1u;
  first = ((uint32_t)temporary[0] << 24) |
          ((uint32_t)temporary[1] << 16) |
          ((uint32_t)temporary[2] << 8) | temporary[3];
  last = ((uint32_t)temporary[4] << 8) | temporary[5];
  ret = bcmgenet_mac_set((uintptr_t)resources->address, temporary, &snapshot);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_mac_restore((uintptr_t)resources->address, &snapshot);
  if (ret < 0)
    {
      return ret;
    }

  return snapshot.first == first && (snapshot.last & 0xffffu) == last ?
         -EALREADY : 0;
}

int raspi4b_genet_mac_link_selftest(
  const struct raspi4b_genet_resources_s *resources,
  const struct raspi4b_genet_link_s *link)
{
  struct bcmgenet_mac_link_snapshot_s snapshot;
  unsigned int speed;
  unsigned int i;
  int ret;

  if (resources == NULL || link == NULL ||
      resources->address != RASPI4B_GENET_MMIO_BASE ||
      resources->size != RASPI4B_GENET_MMIO_SIZE)
    {
      return -EINVAL;
    }

  for (i = 0; i < 2; i++)
    {
      /* Exercise a different encoding as well as the negotiated mode. */

      speed = i == 0 ? link->speed_mbps :
                       (link->speed_mbps == 10 ? 100 : 10);
      ret = bcmgenet_mac_link_set((uintptr_t)resources->address,
                                   speed, link->full_duplex, &snapshot);
      if (ret < 0)
        {
          return ret;
        }

      ret = bcmgenet_mac_link_restore((uintptr_t)resources->address, &snapshot);
      if (ret < 0)
        {
          return ret;
        }
    }

  return 0;
}

int raspi4b_genet_rgmii_selftest(
  const struct raspi4b_genet_resources_s *resources,
  uint32_t *original_port, uint32_t *original_oob)
{
  struct bcmgenet_rgmii_snapshot_s snapshot;
  int ret;

  if (resources == NULL || original_port == NULL || original_oob == NULL ||
      resources->address != RASPI4B_GENET_MMIO_BASE ||
      resources->size != RASPI4B_GENET_MMIO_SIZE)
    {
      return -EINVAL;
    }

  /* Discovery accepts only the board's rgmii-rxid mode. */

  ret = bcmgenet_rgmii_rxid_set((uintptr_t)resources->address, &snapshot);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_rgmii_restore((uintptr_t)resources->address, &snapshot);
  if (ret < 0)
    {
      return ret;
    }

  *original_port = snapshot.port;
  *original_oob = snapshot.oob;
  return 0;
}
