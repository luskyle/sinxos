/*
 * Copyright (c) 2006-2020, RT-Thread Development Team
 * Copyright (c) 2026 Muhammad Waleed Badar
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * DMA and MAC enable register layout adapted from Zephyr
 * drivers/ethernet/eth_bcmgenet.c at
 * 9c14df822162046618a90ca6b3a65b45350bdf3f. The bounded status checks and
 * drain ordering were cross-checked against Linux GENET v6.12.
 */

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/stdint.h"

#include "bcmgenet_dma.h"
#include "bcmgenet_regs.h"

#define BCMGENET_POLL_US       10u
#define BCMGENET_TIMEOUT_US    5000u
#define BCMGENET_DRAIN_MS      10u

static int bcmgenet_clear_enable(uintptr_t address, uint32_t mask)
{
  uint32_t value = getreg32(address);

  if (value == UINT32_MAX)
    {
      return -EIO;
    }

  if ((value & mask) != 0)
    {
      putreg32(value & ~mask, address);
      value = getreg32(address);
      if (value == UINT32_MAX || (value & mask) != 0)
        {
          return -EIO;
        }
    }

  return 0;
}

static int bcmgenet_wait_disabled(uintptr_t address)
{
  unsigned int elapsed;

  for (elapsed = 0; elapsed < BCMGENET_TIMEOUT_US;
       elapsed += BCMGENET_POLL_US)
    {
      uint32_t status = getreg32(address);

      if (status == UINT32_MAX)
        {
          return -EIO;
        }

      if ((status & BCMGENET_DMA_DISABLED) != 0)
        {
          return 0;
        }

      up_udelay(BCMGENET_POLL_US);
    }

  return -ETIMEDOUT;
}

int bcmgenet_dma_stop(uintptr_t base)
{
  int ret;

  if (base == 0 || (base & 3u) != 0 ||
      base > UINTPTR_MAX - BCMGENET_TX_DMA_STATUS)
    {
      return -EINVAL;
    }

  ret = bcmgenet_clear_enable(base + BCMGENET_MAC_CMD,
                              BCMGENET_MAC_RX_ENABLE);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_clear_enable(base + BCMGENET_TX_DMA_CTRL,
                              BCMGENET_DMA_ENABLE);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_wait_disabled(base + BCMGENET_TX_DMA_STATUS);
  if (ret < 0)
    {
      return ret;
    }

  up_mdelay(BCMGENET_DRAIN_MS);
  ret = bcmgenet_clear_enable(base + BCMGENET_RX_DMA_CTRL,
                              BCMGENET_DMA_ENABLE);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_wait_disabled(base + BCMGENET_RX_DMA_STATUS);
  if (ret < 0)
    {
      return ret;
    }

  return bcmgenet_clear_enable(base + BCMGENET_MAC_CMD,
                               BCMGENET_MAC_TX_ENABLE);
}
