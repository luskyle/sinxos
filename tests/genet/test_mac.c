/****************************************************************************
 * tests/genet/test_mac.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>

#include "drivers/net/bcmgenet/bcmgenet_mac.h"
#include "bsp/arm64/raspi4b/src/raspi4b_genet.h"

#define BASE 0xfd580000u

static uint32_t registers[0x504cu / 4];
static unsigned int writes;
static unsigned int drop;

int raspi4b_genet_mac_selftest(
  const struct raspi4b_genet_resources_s *resources,
  const unsigned char address[6]);

uint32_t getreg32(unsigned long address)
{
  assert(address >= BASE && address - BASE < sizeof(registers));
  assert((address & 3u) == 0);
  return registers[(address - BASE) / 4];
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(address == BASE + 0x80c || address == BASE + 0x810);
  writes++;
  if ((drop & (1u << writes)) == 0)
    {
      registers[(address - BASE) / 4] = value;
    }
}

static void reset(void)
{
  registers[0x808 / 4] = 8;
  registers[0x80c / 4] = 0x10203040;
  registers[0x810 / 4] = 0xabcd5060;
  registers[0x3044 / 4] = 0;
  registers[0x5044 / 4] = 0;
  registers[0x3048 / 4] = 1;
  registers[0x5048 / 4] = 1;
  writes = 0;
  drop = 0;
}

int main(void)
{
  static const unsigned char valid[6] = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
  static const unsigned char multicast[6] = { 0x01, 0, 0, 0, 0, 1 };
  static const unsigned char zero[6] = { 0 };
  struct bcmgenet_mac_snapshot_s saved = { 7, 9 };
  struct raspi4b_genet_resources_s resources =
    {
      .address = BASE,
      .size = 0x10000
    };

  reset();
  assert(bcmgenet_mac_set(BASE, NULL, &saved) == -EINVAL);
  assert(bcmgenet_mac_set(BASE, valid, NULL) == -EINVAL);
  assert(bcmgenet_mac_set(BASE, multicast, &saved) == -EINVAL);
  assert(bcmgenet_mac_set(BASE, zero, &saved) == -EINVAL);
  assert(bcmgenet_mac_set(0, valid, &saved) == -EINVAL);
  assert(bcmgenet_mac_set(BASE + 1, valid, &saved) == -EINVAL);
  assert(bcmgenet_mac_set(UINTPTR_MAX - 3, valid, &saved) == -EINVAL);
  assert(writes == 0 && saved.first == 7 && saved.last == 9);

  registers[0x808 / 4] |= 1;
  assert(bcmgenet_mac_set(BASE, valid, &saved) == -EBUSY);
  registers[0x808 / 4] &= ~1u;
  registers[0x3044 / 4] = 1;
  assert(bcmgenet_mac_set(BASE, valid, &saved) == -EBUSY);
  registers[0x3044 / 4] = 0;
  registers[0x5048 / 4] = 0;
  assert(bcmgenet_mac_set(BASE, valid, &saved) == -EBUSY);
  assert(writes == 0);

  reset();
  assert(bcmgenet_mac_set(BASE, valid, &saved) == 0);
  assert(registers[0x80c / 4] == 0x02112233);
  assert(registers[0x810 / 4] == 0x4455);
  assert(saved.first == 0x10203040 && saved.last == 0xabcd5060);
  assert(bcmgenet_mac_restore(BASE, NULL) == -EINVAL);
  registers[0x5044 / 4] = 1;
  assert(bcmgenet_mac_restore(BASE, &saved) == -EBUSY);
  assert(writes == 2 && registers[0x80c / 4] == 0x02112233);
  registers[0x5044 / 4] = 0;
  assert(bcmgenet_mac_restore(BASE, &saved) == 0);
  assert(registers[0x80c / 4] == saved.first);
  assert(registers[0x810 / 4] == saved.last);

  reset();
  assert(raspi4b_genet_mac_selftest(NULL, valid) == -EINVAL);
  assert(raspi4b_genet_mac_selftest(&resources, NULL) == -EINVAL);
  assert(raspi4b_genet_mac_selftest(&resources, multicast) == -EINVAL);
  assert(raspi4b_genet_mac_selftest(&resources, zero) == -EINVAL);
  resources.address++;
  assert(raspi4b_genet_mac_selftest(&resources, valid) == -EINVAL);
  resources.address--;
  resources.size--;
  assert(raspi4b_genet_mac_selftest(&resources, valid) == -EINVAL);
  resources.size++;
  assert(writes == 0);
  assert(raspi4b_genet_mac_selftest(&resources, valid) == 0);
  assert(writes == 4 && registers[0x80c / 4] == 0x10203040 &&
         registers[0x810 / 4] == 0xabcd5060);

  reset();
  registers[0x80c / 4] = 0x02112233;
  registers[0x810 / 4] = 0x4454;
  assert(raspi4b_genet_mac_selftest(&resources, valid) == -EALREADY);
  assert(registers[0x80c / 4] == 0x02112233 &&
         registers[0x810 / 4] == 0x4454);

  reset();
  drop = 1u << 3;
  assert(raspi4b_genet_mac_selftest(&resources, valid) == -EUCLEAN);

  reset();
  saved.first = 7;
  saved.last = 9;
  drop = 1u << 2;
  assert(bcmgenet_mac_set(BASE, valid, &saved) == -EIO);
  assert(registers[0x80c / 4] == 0x10203040);
  assert(registers[0x810 / 4] == 0xabcd5060);
  assert(saved.first == 7 && saved.last == 9);

  reset();
  drop = (1u << 2) | (1u << 3);
  assert(bcmgenet_mac_set(BASE, valid, &saved) == -EUCLEAN);
  assert(saved.first == 7 && saved.last == 9);
  puts("GENET MAC configuration tests passed.");
  return 0;
}
