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
static uint32_t corrupt_command;
static unsigned long write_addresses[8];

int raspi4b_genet_mac_selftest(
  const struct raspi4b_genet_resources_s *resources,
  const unsigned char address[6]);
int raspi4b_genet_mac_link_selftest(
  const struct raspi4b_genet_resources_s *resources,
  const struct raspi4b_genet_link_s *link);
int raspi4b_genet_rgmii_selftest(
  const struct raspi4b_genet_resources_s *resources,
  uint32_t *original_port, uint32_t *original_oob);

uint32_t getreg32(unsigned long address)
{
  assert(address >= BASE && address - BASE < sizeof(registers));
  assert((address & 3u) == 0);
  return registers[(address - BASE) / 4];
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(address == BASE + 4 || address == BASE + 0x8c ||
         address == BASE + 0x808 ||
         address == BASE + 0x80c || address == BASE + 0x810);
  assert(writes < sizeof(write_addresses) / sizeof(write_addresses[0]));
  write_addresses[writes] = address;
  writes++;
  if ((drop & (1u << writes)) == 0)
    {
      registers[(address - BASE) / 4] = value;
      if (address == BASE + 0x808 && writes == 1)
        {
          registers[(address - BASE) / 4] ^= corrupt_command;
        }
    }
}

static void reset(void)
{
  registers[4 / 4] = 4;
  registers[0x8c / 4] = 0x80010031;
  registers[0x808 / 4] = 8;
  registers[0x80c / 4] = 0x10203040;
  registers[0x810 / 4] = 0xabcd5060;
  registers[0x3044 / 4] = 0;
  registers[0x5044 / 4] = 0;
  registers[0x3048 / 4] = 1;
  registers[0x5048 / 4] = 1;
  writes = 0;
  drop = 0;
  corrupt_command = 0;
}

static void test_rgmii(void)
{
  struct bcmgenet_rgmii_snapshot_s saved = {7, 9};
  struct raspi4b_genet_resources_s resources =
    {
      .address = BASE,
      .size = 0x10000
    };
  unsigned int i;
  uint32_t port = 0;
  uint32_t oob = 0;

  reset();
  assert(bcmgenet_rgmii_rxid_set(BASE, NULL) == -EINVAL);
  assert(bcmgenet_rgmii_rxid_set(0, &saved) == -EINVAL);
  assert(bcmgenet_rgmii_rxid_set(BASE + 1, &saved) == -EINVAL);
  assert(bcmgenet_rgmii_rxid_set(UINTPTR_MAX - 3, &saved) == -EINVAL);
  assert(bcmgenet_rgmii_restore(BASE, NULL) == -EINVAL);
  assert(writes == 0 && saved.port == 7 && saved.oob == 9);

  for (i = 0; i < 2; i++)
    {
      uint32_t old = 0x80010021u | (i << 4);
      reset();
      registers[0x8c / 4] = old;
      assert(bcmgenet_rgmii_rxid_set(BASE, &saved) == 0);
      assert(registers[4 / 4] == 3);
      assert(registers[0x8c / 4] == 0x80010051u);
      assert(saved.port == 4 && saved.oob == old);
      assert(registers[0x808 / 4] == 8);
      assert(write_addresses[0] == BASE + 4);
      assert(write_addresses[1] == BASE + 0x8c);
      assert(bcmgenet_rgmii_restore(BASE, &saved) == 0);
      assert(writes == 4 && registers[4 / 4] == 4);
      assert(registers[0x8c / 4] == old);
      assert(write_addresses[2] == BASE + 0x8c);
      assert(write_addresses[3] == BASE + 4);
    }

  for (i = 0; i < 7; i++)
    {
      reset();
      saved.port = 7;
      saved.oob = 9;
      if (i < 3)
        {
          registers[0x808 / 4] |= i == 2 ? 1u << 13 : 1u << i;
        }
      else if (i < 5)
        {
          registers[(i == 3 ? 0x3044 : 0x5044) / 4] = 1;
        }
      else
        {
          registers[(i == 5 ? 0x3048 : 0x5048) / 4] = 0;
        }

      assert(bcmgenet_rgmii_rxid_set(BASE, &saved) == -EBUSY);
      assert(bcmgenet_rgmii_restore(BASE, &saved) == -EBUSY);
      assert(writes == 0 && saved.port == 7 && saved.oob == 9);
    }

  for (i = 1; i <= 2; i++)
    {
      reset();
      drop = 1u << i;
      assert(bcmgenet_rgmii_rxid_set(BASE, &saved) == -EIO);
      assert(writes == 4 && registers[4 / 4] == 4);
      assert(registers[0x8c / 4] == 0x80010031);
      assert(saved.port == 7 && saved.oob == 9);

      reset();
      drop = (1u << i) | (1u << (i == 1 ? 3 : 4));
      assert(bcmgenet_rgmii_rxid_set(BASE, &saved) == -EUCLEAN);
      assert(writes == 4 && saved.port == 7 && saved.oob == 9);

      reset();
      assert(bcmgenet_rgmii_rxid_set(BASE, &saved) == 0);
      drop = 1u << (i + 2);
      assert(bcmgenet_rgmii_restore(BASE, &saved) == -EUCLEAN);
      assert(writes == 4);
      saved.port = 7;
      saved.oob = 9;
    }

  reset();
  assert(raspi4b_genet_rgmii_selftest(NULL, &port, &oob) == -EINVAL);
  assert(raspi4b_genet_rgmii_selftest(&resources, NULL, &oob) == -EINVAL);
  assert(raspi4b_genet_rgmii_selftest(&resources, &port, NULL) == -EINVAL);
  resources.address++;
  assert(raspi4b_genet_rgmii_selftest(&resources, &port, &oob) == -EINVAL);
  resources.address--;
  resources.size--;
  assert(raspi4b_genet_rgmii_selftest(&resources, &port, &oob) == -EINVAL);
  resources.size++;
  assert(writes == 0);
  assert(raspi4b_genet_rgmii_selftest(&resources, &port, &oob) == 0);
  assert(port == 4 && oob == 0x80010031);
  assert(writes == 4 && registers[4 / 4] == 4);
  assert(registers[0x8c / 4] == 0x80010031);
  reset();
  drop = 1u << 3;
  assert(raspi4b_genet_rgmii_selftest(&resources, &port, &oob) == -EUCLEAN);
}

static void test_loopback(void)
{
  struct bcmgenet_mac_loopback_snapshot_s snapshot = { 0 };
  struct bcmgenet_mac_loopback_snapshot_s invalid;

  reset();
  assert(bcmgenet_mac_loopback_start(BASE, NULL) == -EINVAL);
  assert(bcmgenet_mac_loopback_start(0, &snapshot) == -EINVAL);
  assert(bcmgenet_mac_loopback_start(BASE + 1, &snapshot) == -EINVAL);
  assert(bcmgenet_mac_loopback_start(UINTPTR_MAX - 3, &snapshot) == -EINVAL);
  assert(bcmgenet_mac_loopback_stop(BASE, NULL) == -EINVAL);
  assert(bcmgenet_mac_loopback_stop(0, &snapshot) == -EINVAL);
  assert(writes == 0);

  reset();
  registers[0x808 / 4] |= 1;
  assert(bcmgenet_mac_loopback_start(BASE, &snapshot) == -EBUSY);
  registers[0x808 / 4] = 0x9;
  registers[0x808 / 4] = 0xa;
  assert(bcmgenet_mac_loopback_start(BASE, &snapshot) == -EBUSY);
  registers[0x808 / 4] = 0x8;
  registers[0x3044 / 4] = 1;
  assert(bcmgenet_mac_loopback_start(BASE, &snapshot) == -EBUSY);
  registers[0x3044 / 4] = 0;
  registers[0x5048 / 4] = 0;
  assert(bcmgenet_mac_loopback_start(BASE, &snapshot) == -EBUSY);
  assert(writes == 0);

  reset();
  registers[0x808 / 4] = 0x2008;
  assert(bcmgenet_mac_loopback_start(BASE, &snapshot) == -EBUSY);
  reset();
  registers[0x808 / 4] = 0x8008;
  assert(bcmgenet_mac_loopback_start(BASE, &snapshot) == -EBUSY);
  assert(writes == 0);

  reset();
  assert(bcmgenet_mac_loopback_start(BASE, &snapshot) == 0);
  assert(writes == 1 && registers[0x808 / 4] == 0x800b);
  assert(snapshot.command == 8);
  invalid = snapshot;
  invalid.command |= 1;
  assert(bcmgenet_mac_loopback_stop(BASE, &invalid) == -EINVAL);
  invalid.command = 2;
  assert(bcmgenet_mac_loopback_stop(BASE, &invalid) == -EINVAL);
  invalid.command = 0x2000;
  assert(bcmgenet_mac_loopback_stop(BASE, &invalid) == -EINVAL);
  invalid.command = 0x8000;
  assert(bcmgenet_mac_loopback_stop(BASE, &invalid) == -EINVAL);
  invalid.command = 0x8008;
  assert(bcmgenet_mac_loopback_stop(BASE, &invalid) == -EINVAL);
  assert(writes == 1);
  registers[0x3044 / 4] = 1;
  assert(bcmgenet_mac_loopback_stop(BASE, &snapshot) == -EBUSY);
  assert(writes == 1 && registers[0x808 / 4] == 0x800b);
  registers[0x3044 / 4] = 0;
  assert(bcmgenet_mac_loopback_stop(BASE, &snapshot) == 0);
  assert(writes == 2 && registers[0x808 / 4] == 8);

  reset();
  drop = 1u << 1;
  assert(bcmgenet_mac_loopback_start(BASE, &snapshot) == -EIO);
  assert(writes == 2 && registers[0x808 / 4] == 8);

  reset();
  assert(bcmgenet_mac_loopback_start(BASE, &snapshot) == 0);
  drop = 1u << 2;
  assert(bcmgenet_mac_loopback_stop(BASE, &snapshot) == -EUCLEAN);
  assert(writes == 2 && registers[0x808 / 4] == 0x800b);
}

static void test_traffic(void)
{
  struct bcmgenet_mac_traffic_snapshot_s snapshot = { 0 };
  struct bcmgenet_mac_traffic_snapshot_s invalid;

  reset();
  assert(bcmgenet_mac_traffic_start(BASE, NULL) == -EINVAL);
  assert(bcmgenet_mac_traffic_start(0, &snapshot) == -EINVAL);
  assert(bcmgenet_mac_traffic_start(BASE + 1, &snapshot) == -EINVAL);
  assert(bcmgenet_mac_traffic_start(UINTPTR_MAX - 3, &snapshot) == -EINVAL);
  assert(bcmgenet_mac_traffic_stop(BASE, NULL) == -EINVAL);
  assert(writes == 0);

  reset();
  registers[0x808 / 4] |= 1;
  assert(bcmgenet_mac_traffic_start(BASE, &snapshot) == -EBUSY);
  registers[0x808 / 4] = 0x2008;
  assert(bcmgenet_mac_traffic_start(BASE, &snapshot) == -EBUSY);
  registers[0x808 / 4] = 0x8008;
  assert(bcmgenet_mac_traffic_start(BASE, &snapshot) == -EBUSY);
  assert(writes == 0);

  reset();
  assert(bcmgenet_mac_traffic_start(BASE, &snapshot) == 0);
  assert(writes == 1 && registers[0x808 / 4] == 0xb);
  assert(snapshot.command == 8);
  invalid = snapshot;
  invalid.command |= 1;
  assert(bcmgenet_mac_traffic_stop(BASE, &invalid) == -EINVAL);
  invalid.command = 0x2008;
  assert(bcmgenet_mac_traffic_stop(BASE, &invalid) == -EINVAL);
  registers[0x3044 / 4] = 1;
  assert(bcmgenet_mac_traffic_stop(BASE, &snapshot) == -EBUSY);
  registers[0x3044 / 4] = 0;
  assert(bcmgenet_mac_traffic_stop(BASE, &snapshot) == 0);
  assert(writes == 2 && registers[0x808 / 4] == 8);

  reset();
  drop = 1u << 1;
  assert(bcmgenet_mac_traffic_start(BASE, &snapshot) == -EIO);
  assert(writes == 2 && registers[0x808 / 4] == 8);

  reset();
  assert(bcmgenet_mac_traffic_start(BASE, &snapshot) == 0);
  drop = 1u << 2;
  assert(bcmgenet_mac_traffic_stop(BASE, &snapshot) == -EUCLEAN);
  assert(writes == 2 && registers[0x808 / 4] == 0xb);
}

static void test_link(void)
{
  static const unsigned int speeds[] = {10, 100, 1000};
  struct bcmgenet_mac_link_snapshot_s saved = {0xabcdef00};
  struct raspi4b_genet_resources_s resources =
    {
      .address = BASE,
      .size = 0x10000
    };
  struct raspi4b_genet_link_s link = {1000, 1};
  unsigned int i;
  unsigned int full;

  reset();
  assert(bcmgenet_mac_link_set(BASE, 100, 1, NULL) == -EINVAL);
  assert(bcmgenet_mac_link_set(BASE, 0, 1, &saved) == -EINVAL);
  assert(bcmgenet_mac_link_set(BASE, 2500, 1, &saved) == -EINVAL);
  assert(bcmgenet_mac_link_set(BASE, 100, 2, &saved) == -EINVAL);
  assert(bcmgenet_mac_link_set(BASE, 1000, 0, &saved) == -ENOTSUP);
  assert(bcmgenet_mac_link_set(0, 100, 1, &saved) == -EINVAL);
  assert(bcmgenet_mac_link_set(BASE + 1, 100, 1, &saved) == -EINVAL);
  assert(bcmgenet_mac_link_set(UINTPTR_MAX - 3, 100, 1, &saved) == -EINVAL);
  assert(saved.command == 0xabcdef00 && writes == 0);
  assert(bcmgenet_mac_link_restore(BASE, NULL) == -EINVAL);

  for (i = 0; i < 3; i++)
    {
      for (full = 0; full <= 1; full++)
        {
          uint32_t old = 0x00410408u;
          uint32_t expected = 0x00410000u | (i << 2) |
                              (full ? 0 : 1u << 10);
          if (i == 2 && !full)
            {
              continue;
            }

          reset();
          registers[0x808 / 4] = old;
          assert(bcmgenet_mac_link_set(BASE, speeds[i], full, &saved) == 0);
          assert(saved.command == old && writes == 1);
          assert(registers[0x808 / 4] == expected);
          assert(bcmgenet_mac_link_restore(BASE, &saved) == 0);
          assert(registers[0x808 / 4] == old && writes == 2);
        }
    }

  for (i = 0; i < 7; i++)
    {
      reset();
      saved.command = 0xabcdef00;
      if (i < 3)
        {
          registers[0x808 / 4] |= i == 2 ? 1u << 13 : 1u << i;
        }
      else if (i < 5)
        {
          registers[(i == 3 ? 0x3044 : 0x5044) / 4] = 1;
        }
      else
        {
          registers[(i == 5 ? 0x3048 : 0x5048) / 4] = 0;
        }

      assert(bcmgenet_mac_link_set(BASE, 100, 1, &saved) == -EBUSY);
      assert(saved.command == 0xabcdef00 && writes == 0);
      saved.command = 8;
      assert(bcmgenet_mac_link_restore(BASE, &saved) == -EBUSY);
      assert(writes == 0);
    }

  reset();
  saved.command = 1;
  assert(bcmgenet_mac_link_restore(BASE, &saved) == -EINVAL);
  saved.command = 2;
  assert(bcmgenet_mac_link_restore(BASE, &saved) == -EINVAL);
  saved.command = 1u << 13;
  assert(bcmgenet_mac_link_restore(BASE, &saved) == -EINVAL);
  assert(writes == 0);

  reset();
  saved.command = 0xabcdef00;
  corrupt_command = 1u << 2;
  assert(bcmgenet_mac_link_set(BASE, 10, 1, &saved) == -EIO);
  assert(saved.command == 0xabcdef00 && registers[0x808 / 4] == 8);
  assert(writes == 2);

  reset();
  corrupt_command = 1u << 2;
  drop = 1u << 2;
  assert(bcmgenet_mac_link_set(BASE, 10, 1, &saved) == -EUCLEAN);
  assert(saved.command == 0xabcdef00 && writes == 2);
  assert(registers[0x808 / 4] == 4);

  reset();
  assert(bcmgenet_mac_link_set(BASE, 10, 1, &saved) == 0);
  drop = 1u << 2;
  assert(bcmgenet_mac_link_restore(BASE, &saved) == -EUCLEAN);

  reset();
  assert(raspi4b_genet_mac_link_selftest(NULL, &link) == -EINVAL);
  assert(raspi4b_genet_mac_link_selftest(&resources, NULL) == -EINVAL);
  resources.address++;
  assert(raspi4b_genet_mac_link_selftest(&resources, &link) == -EINVAL);
  resources.address--;
  resources.size--;
  assert(raspi4b_genet_mac_link_selftest(&resources, &link) == -EINVAL);
  resources.size++;
  assert(writes == 0);
  link.speed_mbps = 100;
  assert(raspi4b_genet_mac_link_selftest(&resources, &link) == 0);
  assert(registers[0x808 / 4] == 8 && writes == 4);
  reset();
  drop = 1u << 2;
  assert(raspi4b_genet_mac_link_selftest(&resources, &link) == -EUCLEAN);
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
  test_link();
  test_rgmii();
  test_loopback();
  test_traffic();
  puts("GENET MAC configuration tests passed.");
  return 0;
}
