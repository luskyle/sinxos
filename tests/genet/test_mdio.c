/****************************************************************************
 * tests/genet/test_mdio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>

#include "bsp/arm64/raspi4b/src/raspi4b_genet.h"
#include "drivers/net/mdio/bcmgenet_mdio.h"
#include "sinxos/libs/mutex.h"

#define MDIO_ADDRESS 0xfd580e14u
#define BUSY (1u << 29)
#define FAIL (1u << 28)

static unsigned int writes;
static unsigned int reads;
static unsigned int waits;
static int lock_error;
static int unlock_error;
static int stuck_before;
static int stuck_after;
static uint32_t reply;
static uint32_t commands[2];
static unsigned int state_reads;

uint32_t getreg32(unsigned long address)
{
  if (address != MDIO_ADDRESS)
    {
      state_reads++;
      switch (address)
        {
          case 0xfd580000u: return 0x06000000;
          case 0xfd580808u: return 0x12345678;
          case 0xfd583044u: return 0x11223344;
          case 0xfd585044u: return 0x55667788;
          case 0xfd583048u: return 0xaabbccdd;
          case 0xfd585048u: return 0xeeff0011;
          default: assert(0);
        }
    }

  assert(address == MDIO_ADDRESS);
  reads++;
  if ((writes == 0 && stuck_before) || (writes == 2 && stuck_after))
    {
      return BUSY;
    }

  if (writes == 2 && waits < 2)
    {
      return BUSY;
    }

  return writes == 2 ? reply : 0;
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(address == MDIO_ADDRESS && writes < 2);
  commands[writes++] = value;
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 10);
  waits++;
}

int nxmutex_lock(mutex_t *mutex)
{
  (void)mutex;
  return lock_error;
}

int nxmutex_unlock(mutex_t *mutex)
{
  (void)mutex;
  return unlock_error;
}

static void reset(void)
{
  writes = reads = waits = 0;
  state_reads = 0;
  lock_error = unlock_error = stuck_before = stuck_after = 0;
  reply = 0x1234;
  commands[0] = commands[1] = 0;
}

int main(void)
{
  struct raspi4b_genet_resources_s resources =
    {
      .address = 0xfd580000,
      .size = 0x10000,
      .mdio_address = MDIO_ADDRESS,
      .mdio_size = 8,
      .phy_address = 1
    };
  unsigned int value = 0xaaaa;
  struct raspi4b_genet_state_s state = { 0 };

  reset();
  assert(raspi4b_genet_phy_read(&resources, 2, &value) == 0);
  assert(value == 0x1234 && writes == 2 && waits == 2);
  assert(commands[0] == 0x08220000 && commands[1] == (0x08220000 | BUSY));

  reset();
  value = 0xaaaa;
  assert(raspi4b_genet_phy_read(NULL, 2, &value) == -EINVAL);
  assert(raspi4b_genet_phy_read(&resources, 32, &value) == -EINVAL);
  assert(raspi4b_genet_phy_read(&resources, 2, NULL) == -EINVAL);
  resources.mdio_address++;
  assert(raspi4b_genet_phy_read(&resources, 2, &value) == -EINVAL);
  resources.mdio_address--;
  resources.phy_address = 32;
  assert(raspi4b_genet_phy_read(&resources, 2, &value) == -EINVAL);
  resources.phy_address = 1;
  resources.mdio_size = 7;
  assert(raspi4b_genet_phy_read(&resources, 2, &value) == -EINVAL);
  resources.mdio_size = 8;
  assert(reads == 0 && writes == 0 && value == 0xaaaa);
  assert(bcmgenet_mdio_read(0, 1, 2, &value) == -EINVAL);
  assert(bcmgenet_mdio_read(MDIO_ADDRESS + 1, 1, 2, &value) == -EINVAL);
  assert(bcmgenet_mdio_read(MDIO_ADDRESS, 32, 2, &value) == -EINVAL);
  assert(bcmgenet_mdio_read(MDIO_ADDRESS, 1, 32, &value) == -EINVAL);
  assert(bcmgenet_mdio_read(MDIO_ADDRESS, 1, 2, NULL) == -EINVAL);
  assert(reads == 0 && writes == 0 && value == 0xaaaa);

  reset();
  lock_error = -EINTR;
  assert(raspi4b_genet_phy_read(&resources, 2, &value) == -EINTR);
  assert(reads == 0 && writes == 0 && value == 0xaaaa);

  reset();
  stuck_before = 1;
  assert(raspi4b_genet_phy_read(&resources, 2, &value) == -ETIMEDOUT);
  assert(writes == 0 && value == 0xaaaa);

  reset();
  stuck_after = 1;
  assert(raspi4b_genet_phy_read(&resources, 2, &value) == -ETIMEDOUT);
  assert(writes == 2 && value == 0xaaaa);

  reset();
  reply = FAIL;
  assert(raspi4b_genet_phy_read(&resources, 2, &value) == -EIO);
  assert(value == 0xaaaa);

  reset();
  reply = FAIL;
  unlock_error = -EINTR;
  assert(raspi4b_genet_phy_read(&resources, 2, &value) == -EIO);
  assert(value == 0xaaaa);

  reset();
  unlock_error = -EIO;
  assert(raspi4b_genet_phy_read(&resources, 2, &value) == -EIO);
  assert(value == 0xaaaa);

  reset();
  assert(bcmgenet_mdio_write(MDIO_ADDRESS, 1, 4, 0x1234) == 0);
  assert(writes == 2 && waits == 2);
  assert(commands[0] == 0x04241234 && commands[1] == (0x04241234 | BUSY));

  reset();
  reply = FAIL;
  assert(bcmgenet_mdio_write(MDIO_ADDRESS, 1, 4, 0) == 0);

  reset();
  assert(bcmgenet_mdio_write(0, 1, 4, 0) == -EINVAL);
  assert(bcmgenet_mdio_write(MDIO_ADDRESS + 1, 1, 4, 0) == -EINVAL);
  assert(bcmgenet_mdio_write(MDIO_ADDRESS, 32, 4, 0) == -EINVAL);
  assert(bcmgenet_mdio_write(MDIO_ADDRESS, 1, 32, 0) == -EINVAL);
  assert(reads == 0 && writes == 0);
  assert(raspi4b_genet_phy_write(NULL, 4, 0) == -EINVAL);
  assert(raspi4b_genet_phy_write(&resources, 4, 0x10000) == -EINVAL);
  resources.mdio_address++;
  assert(raspi4b_genet_phy_write(&resources, 4, 0) == -EINVAL);
  resources.mdio_address--;
  assert(reads == 0 && writes == 0);
  assert(raspi4b_genet_phy_write(&resources, 4, 0x1234) == 0);
  assert(commands[0] == 0x04241234 && commands[1] == (0x04241234 | BUSY));

  reset();
  lock_error = -EINTR;
  assert(bcmgenet_mdio_write(MDIO_ADDRESS, 1, 4, 0) == -EINTR);
  assert(reads == 0 && writes == 0);
  reset();
  stuck_before = 1;
  assert(bcmgenet_mdio_write(MDIO_ADDRESS, 1, 4, 0) == -ETIMEDOUT);
  assert(writes == 0);
  reset();
  stuck_after = 1;
  assert(bcmgenet_mdio_write(MDIO_ADDRESS, 1, 4, 0) == -ETIMEDOUT);
  assert(writes == 2);
  reset();
  unlock_error = -EIO;
  assert(bcmgenet_mdio_write(MDIO_ADDRESS, 1, 4, 0) == -EIO);

  reset();
  assert(raspi4b_genet_read_state(NULL, &state) == -EINVAL);
  assert(raspi4b_genet_read_state(&resources, NULL) == -EINVAL);
  resources.address++;
  assert(raspi4b_genet_read_state(&resources, &state) == -EINVAL);
  resources.address--;
  resources.size--;
  assert(raspi4b_genet_read_state(&resources, &state) == -EINVAL);
  resources.size++;
  assert(state_reads == 0 && state.revision == 0);
  assert(raspi4b_genet_read_state(&resources, &state) == 0);
  assert(state_reads == 6 && writes == 0);
  assert(state.revision == 0x06000000 && state.mac_command == 0x12345678);
  assert(state.rx_dma_control == 0x11223344);
  assert(state.tx_dma_control == 0x55667788);
  assert(state.rx_dma_status == 0xaabbccdd);
  assert(state.tx_dma_status == 0xeeff0011);
  puts("GENET MDIO and register snapshot tests passed.");
  return 0;
}
