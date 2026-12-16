/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet_mdio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "drivers/net/mdio/bcmgenet_mdio.h"
#include "raspi4b_genet.h"

#define MDIO_OFFSET 0xe14u

int raspi4b_genet_phy_read(const struct raspi4b_genet_resources_s *resources,
                           unsigned int reg, unsigned int *value)
{
  if (resources == NULL || value == NULL || reg > 31 ||
      resources->phy_address > 31 ||
      resources->address != RASPI4B_GENET_MMIO_BASE ||
      resources->size != RASPI4B_GENET_MMIO_SIZE ||
      resources->mdio_address != RASPI4B_GENET_MMIO_BASE + MDIO_OFFSET ||
      resources->mdio_size < 8)
    {
      return -EINVAL;
    }

  return bcmgenet_mdio_read((uintptr_t)resources->mdio_address,
                           resources->phy_address, reg, value);
}
