/*
 * Copyright (c) 2006-2020, RT-Thread Development Team
 * Copyright (c) 2026 Muhammad Waleed Badar
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Register layout and address packing adapted from Zephyr
 * drivers/ethernet/eth_bcmgenet.c at
 * 9c14df822162046618a90ca6b3a65b45350bdf3f.
 */

#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcmgenet_mac.h"
#include "bcmgenet_regs.h"

static int bcmgenet_mac_stopped(uintptr_t base)
{
  if (base == 0 || (base & 3u) != 0 ||
      base > UINTPTR_MAX - BCMGENET_TX_DMA_STATUS)
    {
      return -EINVAL;
    }

  if ((getreg32(base + BCMGENET_MAC_CMD) &
       (BCMGENET_MAC_RX_ENABLE | BCMGENET_MAC_TX_ENABLE)) != 0 ||
      (getreg32(base + BCMGENET_RX_DMA_CTRL) & BCMGENET_DMA_ENABLE) != 0 ||
      (getreg32(base + BCMGENET_TX_DMA_CTRL) & BCMGENET_DMA_ENABLE) != 0 ||
      (getreg32(base + BCMGENET_RX_DMA_STATUS) & BCMGENET_DMA_DISABLED) == 0 ||
      (getreg32(base + BCMGENET_TX_DMA_STATUS) & BCMGENET_DMA_DISABLED) == 0)
    {
      return -EBUSY;
    }

  return 0;
}

static int bcmgenet_mac_write(uintptr_t base, uint32_t first, uint32_t last)
{
  putreg32(first, base + BCMGENET_MAC_ADDR_FIRST);
  putreg32(last, base + BCMGENET_MAC_ADDR_LAST);
  if (getreg32(base + BCMGENET_MAC_ADDR_FIRST) != first ||
      getreg32(base + BCMGENET_MAC_ADDR_LAST) != last)
    {
      return -EIO;
    }

  return 0;
}

int bcmgenet_mac_set(uintptr_t base, const unsigned char address[6],
                      struct bcmgenet_mac_snapshot_s *snapshot)
{
  struct bcmgenet_mac_snapshot_s old;
  uint32_t first;
  uint32_t last;
  int ret;

  if (snapshot == NULL || !bcmgenet_mac_valid(address))
    {
      return -EINVAL;
    }

  ret = bcmgenet_mac_stopped(base);
  if (ret < 0)
    {
      return ret;
    }

  old.first = getreg32(base + BCMGENET_MAC_ADDR_FIRST);
  old.last = getreg32(base + BCMGENET_MAC_ADDR_LAST);
  first = ((uint32_t)address[0] << 24) | ((uint32_t)address[1] << 16) |
          ((uint32_t)address[2] << 8) | address[3];
  last = ((uint32_t)address[4] << 8) | address[5];
  ret = bcmgenet_mac_write(base, first, last);
  if (ret < 0)
    {
      return bcmgenet_mac_write(base, old.first, old.last) < 0 ?
             -EUCLEAN : ret;
    }

  *snapshot = old;
  return 0;
}

int bcmgenet_mac_restore(uintptr_t base,
                          const struct bcmgenet_mac_snapshot_s *snapshot)
{
  int ret;

  if (snapshot == NULL)
    {
      return -EINVAL;
    }

  ret = bcmgenet_mac_stopped(base);
  if (ret < 0)
    {
      return ret;
    }

  return bcmgenet_mac_write(base, snapshot->first, snapshot->last) < 0 ?
         -EUCLEAN : 0;
}
