/*
 * Copyright (c) 2026 Muhammad Waleed Badar
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Adapted from Zephyr drivers/ethernet/mdio/mdio_bcmgenet.c at
 * 9c14df822162046618a90ca6b3a65b45350bdf3f. SinxOS uses its own locking
 * and mapped-register interface, and checks prior controller busy, read
 * failure, lock errors and a bounded timeout.
 */

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/stddef.h"

#include "bcmgenet_mdio.h"

#define BCMGENET_MDIO_START      (1u << 29)
#define BCMGENET_MDIO_READ_FAIL  (1u << 28)
#define BCMGENET_MDIO_READ       (1u << 27)
#define BCMGENET_MDIO_WRITE      (1u << 26)
#define BCMGENET_MDIO_PMD(x)     ((x) << 21)
#define BCMGENET_MDIO_REG(x)     ((x) << 16)
#define BCMGENET_MDIO_POLL_US    10u
#define BCMGENET_MDIO_TIMEOUT_US 100000u

static mutex_t g_mdio_lock = NXMUTEX_INITIALIZER;

static int bcmgenet_mdio_wait(uintptr_t address, uint32_t *value)
{
  unsigned int elapsed;

  for (elapsed = 0; elapsed < BCMGENET_MDIO_TIMEOUT_US;
       elapsed += BCMGENET_MDIO_POLL_US)
    {
      uint32_t current = getreg32(address);
      if ((current & BCMGENET_MDIO_START) == 0)
        {
          *value = current;
          return 0;
        }

      up_udelay(BCMGENET_MDIO_POLL_US);
    }

  return -ETIMEDOUT;
}

static int bcmgenet_mdio_transfer(uintptr_t address, uint32_t command,
                                  uint32_t *result)
{
  int ret;
  int unlock_ret;

  ret = nxmutex_lock(&g_mdio_lock);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_mdio_wait(address, result);
  if (ret == 0)
    {
      putreg32(command, address);
      putreg32(command | BCMGENET_MDIO_START, address);
      ret = bcmgenet_mdio_wait(address, result);
      if (ret == 0 && (command & BCMGENET_MDIO_READ) != 0 &&
          (*result & BCMGENET_MDIO_READ_FAIL) != 0)
        {
          ret = -EIO;
        }
    }

  unlock_ret = nxmutex_unlock(&g_mdio_lock);
  if (ret == 0 && unlock_ret < 0)
    {
      ret = unlock_ret;
    }

  return ret;
}

int bcmgenet_mdio_read(uintptr_t address, unsigned int phy, unsigned int reg,
                       unsigned int *value)
{
  uint32_t result;
  uint32_t command;
  int ret;

  if (address == 0 || (address & 3u) != 0 || phy > 31 || reg > 31 ||
      value == NULL)
    {
      return -EINVAL;
    }

  command = BCMGENET_MDIO_READ | BCMGENET_MDIO_PMD(phy) |
            BCMGENET_MDIO_REG(reg);
  ret = bcmgenet_mdio_transfer(address, command, &result);
  if (ret == 0)
    {
      *value = result & 0xffffu;
    }

  return ret;
}

int bcmgenet_mdio_write(uintptr_t address, unsigned int phy, unsigned int reg,
                        uint16_t value)
{
  uint32_t result;
  uint32_t command;

  if (address == 0 || (address & 3u) != 0 || phy > 31 || reg > 31)
    {
      return -EINVAL;
    }

  command = BCMGENET_MDIO_WRITE | BCMGENET_MDIO_PMD(phy) |
            BCMGENET_MDIO_REG(reg) | value;
  return bcmgenet_mdio_transfer(address, command, &result);
}
