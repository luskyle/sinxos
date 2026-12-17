/*
 * Copyright (c) 2006-2020, RT-Thread Development Team
 * Copyright (c) 2026 Muhammad Waleed Badar
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Register layout and MAC setup adapted from Zephyr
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

static int bcmgenet_mac_configurable(uintptr_t base)
{
  int ret = bcmgenet_mac_stopped(base);

  if (ret < 0)
    {
      return ret;
    }

  return (getreg32(base + BCMGENET_MAC_CMD) & BCMGENET_MAC_SW_RESET) != 0 ?
         -EBUSY : 0;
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

static int bcmgenet_mac_command_write(uintptr_t base, uint32_t command)
{
  putreg32(command, base + BCMGENET_MAC_CMD);
  return getreg32(base + BCMGENET_MAC_CMD) == command ? 0 : -EIO;
}

int bcmgenet_mac_link_set(uintptr_t base, unsigned int speed_mbps,
                           unsigned int full_duplex,
                           struct bcmgenet_mac_link_snapshot_s *snapshot)
{
  uint32_t bits;
  uint32_t old;
  int ret;

  if (snapshot == NULL || full_duplex > 1)
    {
      return -EINVAL;
    }

  switch (speed_mbps)
    {
      case 10:
        bits = 0;
        break;

      case 100:
        bits = BCMGENET_MAC_SPEED_100;
        break;

      case 1000:
        if (!full_duplex)
          {
            return -ENOTSUP;
          }

        bits = BCMGENET_MAC_SPEED_1000;
        break;

      default:
        return -EINVAL;
    }

  if (!full_duplex)
    {
      bits |= BCMGENET_MAC_HALF_DUPLEX;
    }

  ret = bcmgenet_mac_configurable(base);
  if (ret < 0)
    {
      return ret;
    }

  old = getreg32(base + BCMGENET_MAC_CMD);
  ret = bcmgenet_mac_command_write(
    base, (old & ~(BCMGENET_MAC_SPEED_MASK | BCMGENET_MAC_HALF_DUPLEX)) | bits);
  if (ret < 0)
    {
      return bcmgenet_mac_command_write(base, old) < 0 ? -EUCLEAN : ret;
    }

  snapshot->command = old;
  return 0;
}

int bcmgenet_mac_link_restore(
  uintptr_t base, const struct bcmgenet_mac_link_snapshot_s *snapshot)
{
  int ret;

  if (snapshot == NULL ||
      (snapshot->command & (BCMGENET_MAC_RX_ENABLE | BCMGENET_MAC_TX_ENABLE |
                            BCMGENET_MAC_SW_RESET)) != 0)
    {
      return -EINVAL;
    }

  ret = bcmgenet_mac_configurable(base);
  if (ret < 0)
    {
      return ret;
    }

  return bcmgenet_mac_command_write(base, snapshot->command) < 0 ?
         -EUCLEAN : 0;
}

static int bcmgenet_rgmii_check(
  uintptr_t base, const struct bcmgenet_rgmii_snapshot_s *snapshot)
{
  if (getreg32(base + BCMGENET_PORT_CTRL) != snapshot->port ||
      getreg32(base + BCMGENET_RGMII_OOB_CTRL) != snapshot->oob)
    {
      return -EIO;
    }

  return 0;
}

static int bcmgenet_rgmii_restore_registers(
  uintptr_t base, const struct bcmgenet_rgmii_snapshot_s *snapshot)
{
  putreg32(snapshot->oob, base + BCMGENET_RGMII_OOB_CTRL);
  putreg32(snapshot->port, base + BCMGENET_PORT_CTRL);
  return bcmgenet_rgmii_check(base, snapshot) < 0 ? -EUCLEAN : 0;
}

int bcmgenet_rgmii_rxid_set(uintptr_t base,
                            struct bcmgenet_rgmii_snapshot_s *snapshot)
{
  struct bcmgenet_rgmii_snapshot_s old;
  struct bcmgenet_rgmii_snapshot_s configured;
  int ret;

  if (snapshot == NULL)
    {
      return -EINVAL;
    }

  ret = bcmgenet_mac_configurable(base);
  if (ret < 0)
    {
      return ret;
    }

  old.port = getreg32(base + BCMGENET_PORT_CTRL);
  old.oob = getreg32(base + BCMGENET_RGMII_OOB_CTRL);
  configured.port = BCMGENET_PORT_EXT_GPHY;

  /* U-Boot v2025.01/Linux RGMII-RXID sets RGMII_LINK, mode enable and
   * ID_MODE_DIS while clearing only OOB_DISABLE.
   */

  configured.oob = (old.oob & ~BCMGENET_OOB_DISABLE) |
                   BCMGENET_RGMII_LINK_ENABLE |
                   BCMGENET_RGMII_MODE_ENABLE |
                   BCMGENET_ID_MODE_DISABLE;
  putreg32(configured.port, base + BCMGENET_PORT_CTRL);
  putreg32(configured.oob, base + BCMGENET_RGMII_OOB_CTRL);
  ret = bcmgenet_rgmii_check(base, &configured);
  if (ret < 0)
    {
      return bcmgenet_rgmii_restore_registers(base, &old) < 0 ?
             -EUCLEAN : ret;
    }

  *snapshot = old;
  return 0;
}

int bcmgenet_rgmii_restore(uintptr_t base,
                           const struct bcmgenet_rgmii_snapshot_s *snapshot)
{
  int ret;

  if (snapshot == NULL)
    {
      return -EINVAL;
    }

  ret = bcmgenet_mac_configurable(base);
  if (ret < 0)
    {
      return ret;
    }

  return bcmgenet_rgmii_restore_registers(base, snapshot);
}

static int bcmgenet_dma_off(uintptr_t base)
{
  if ((getreg32(base + BCMGENET_RX_DMA_CTRL) & BCMGENET_DMA_ENABLE) != 0 ||
      (getreg32(base + BCMGENET_TX_DMA_CTRL) & BCMGENET_DMA_ENABLE) != 0 ||
      (getreg32(base + BCMGENET_RX_DMA_STATUS) & BCMGENET_DMA_DISABLED) == 0 ||
      (getreg32(base + BCMGENET_TX_DMA_STATUS) & BCMGENET_DMA_DISABLED) == 0)
    {
      return -EBUSY;
    }

  return 0;
}

int bcmgenet_mac_loopback_start(
  uintptr_t base, struct bcmgenet_mac_loopback_snapshot_s *snapshot)
{
  uint32_t old;
  uint32_t target;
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

  old = getreg32(base + BCMGENET_MAC_CMD);
  if ((old & (BCMGENET_MAC_SW_RESET | BCMGENET_MAC_LOCAL_LOOP)) != 0)
    {
      return -EBUSY;
    }

  target = old | BCMGENET_MAC_TX_ENABLE | BCMGENET_MAC_RX_ENABLE |
           BCMGENET_MAC_LOCAL_LOOP;
  putreg32(target, base + BCMGENET_MAC_CMD);
  if (getreg32(base + BCMGENET_MAC_CMD) != target)
    {
      putreg32(old, base + BCMGENET_MAC_CMD);
      return getreg32(base + BCMGENET_MAC_CMD) == old ? -EIO : -EUCLEAN;
    }

  snapshot->command = old;
  return 0;
}

int bcmgenet_mac_loopback_stop(
  uintptr_t base, const struct bcmgenet_mac_loopback_snapshot_s *snapshot)
{
  int ret;

  if (snapshot == NULL ||
      (snapshot->command &
       (BCMGENET_MAC_TX_ENABLE | BCMGENET_MAC_RX_ENABLE |
        BCMGENET_MAC_SW_RESET | BCMGENET_MAC_LOCAL_LOOP)) != 0 ||
      base == 0 || (base & 3u) != 0 ||
      base > UINTPTR_MAX - BCMGENET_TX_DMA_STATUS)
    {
      return -EINVAL;
    }

  ret = bcmgenet_dma_off(base);
  if (ret < 0)
    {
      return ret;
    }

  putreg32(snapshot->command, base + BCMGENET_MAC_CMD);
  return getreg32(base + BCMGENET_MAC_CMD) == snapshot->command ?
         0 : -EUCLEAN;
}

int bcmgenet_mac_traffic_start(
  uintptr_t base, struct bcmgenet_mac_traffic_snapshot_s *snapshot)
{
  uint32_t old;
  uint32_t target;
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

  old = getreg32(base + BCMGENET_MAC_CMD);
  if ((old & (BCMGENET_MAC_SW_RESET | BCMGENET_MAC_LOCAL_LOOP)) != 0)
    {
      return -EBUSY;
    }

  target = old | BCMGENET_MAC_TX_ENABLE | BCMGENET_MAC_RX_ENABLE;
  putreg32(target, base + BCMGENET_MAC_CMD);
  if (getreg32(base + BCMGENET_MAC_CMD) != target)
    {
      putreg32(old, base + BCMGENET_MAC_CMD);
      return getreg32(base + BCMGENET_MAC_CMD) == old ? -EIO : -EUCLEAN;
    }

  snapshot->command = old;
  return 0;
}

int bcmgenet_mac_traffic_stop(
  uintptr_t base, const struct bcmgenet_mac_traffic_snapshot_s *snapshot)
{
  int ret;

  if (snapshot == NULL ||
      (snapshot->command &
       (BCMGENET_MAC_TX_ENABLE | BCMGENET_MAC_RX_ENABLE |
        BCMGENET_MAC_SW_RESET | BCMGENET_MAC_LOCAL_LOOP)) != 0 ||
      base == 0 || (base & 3u) != 0 ||
      base > UINTPTR_MAX - BCMGENET_TX_DMA_STATUS)
    {
      return -EINVAL;
    }

  ret = bcmgenet_dma_off(base);
  if (ret < 0)
    {
      return ret;
    }

  putreg32(snapshot->command, base + BCMGENET_MAC_CMD);
  return getreg32(base + BCMGENET_MAC_CMD) == snapshot->command ?
         0 : -EUCLEAN;
}
