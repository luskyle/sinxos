/****************************************************************************
 * tests/genet/test_link.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_genet.h"
#include "drivers/net/phy/mii_link.h"

static unsigned int registers[32];
static int fail_register;
static int status_reads;
static int drop_after_sample;
static unsigned int write_count;
static unsigned int write_register;
static unsigned int write_value;
static int write_error;

int raspi4b_genet_phy_read(const struct raspi4b_genet_resources_s *resources,
                           unsigned int reg, unsigned int *value)
{
  assert(resources != NULL && reg < 32 && value != NULL);
  if ((int)reg == fail_register)
    {
      return -EIO;
    }

  if (reg == 1 && ++status_reads == 3 && drop_after_sample)
    {
      *value = 0;
      return 0;
    }

  *value = registers[reg];
  return 0;
}

int raspi4b_genet_phy_write(const struct raspi4b_genet_resources_s *resources,
                            unsigned int reg, unsigned int value)
{
  assert(resources != NULL && reg < 32);
  write_count++;
  write_register = reg;
  write_value = value;
  return write_error;
}

static int generic_read(const void *context, unsigned int reg,
                        unsigned int *value)
{
  assert(context == registers && reg < 32 && value != NULL);
  if ((int)reg == fail_register)
    {
      return -EIO;
    }

  *value = registers[reg];
  return 0;
}

static void reset(void)
{
  memset(registers, 0, sizeof(registers));
  registers[0] = 0x1000;
  registers[1] = 0x0124;
  registers[4] = 0x01e1;
  registers[5] = 0x41e1;
  registers[9] = 0x0300;
  registers[10] = 0x0c00;
  registers[15] = 0x3000;
  fail_register = -1;
  status_reads = 0;
  drop_after_sample = 0;
  write_count = write_register = write_value = 0;
  write_error = 0;
}

int main(void)
{
  struct raspi4b_genet_resources_s resources = { 0 };
  struct raspi4b_genet_link_s link = { 42, 42 };
  struct mii_link_s generic = { 42, 42 };
  unsigned long id = 0x12345678;

  reset();
  assert(mii_phy_id(NULL, registers, &id) == -EINVAL);
  assert(mii_phy_id(generic_read, registers, NULL) == -EINVAL);
  assert(raspi4b_genet_phy_id(NULL, &id) == -EINVAL);
  assert(raspi4b_genet_phy_id(&resources, NULL) == -EINVAL);
  assert(mii_phy_id(generic_read, registers, &id) == -ENODEV);
  assert(id == 0x12345678);
  registers[2] = registers[3] = 0xffff;
  assert(mii_phy_id(generic_read, registers, &id) == -ENODEV);
  registers[2] = 0x600d;
  registers[3] = 0x84a2;
  fail_register = 2;
  assert(mii_phy_id(generic_read, registers, &id) == -EIO);
  assert(id == 0x12345678);
  fail_register = 3;
  assert(mii_phy_id(generic_read, registers, &id) == -EIO);
  assert(id == 0x12345678);
  fail_register = -1;
  registers[2] = 0x10000;
  assert(mii_phy_id(generic_read, registers, &id) == -EIO);
  registers[2] = 0x600d;
  registers[3] = 0x10000;
  assert(mii_phy_id(generic_read, registers, &id) == -EIO);
  assert(id == 0x12345678);
  registers[3] = 0x84a2;
  assert(raspi4b_genet_phy_id(&resources, &id) == 0 && id == 0x600d84a2);
  reset();
  assert(mii_restart_autoneg(NULL, NULL, registers) == -EINVAL);
  assert(raspi4b_genet_restart_autoneg(NULL) == -EINVAL);
  fail_register = 0;
  assert(raspi4b_genet_restart_autoneg(&resources) == -EIO);
  assert(write_count == 0);
  fail_register = -1;
  registers[0] = 0x11000;
  assert(raspi4b_genet_restart_autoneg(&resources) == -EIO);
  registers[0] = 0;
  assert(raspi4b_genet_restart_autoneg(&resources) == -ENOTSUP);
  registers[0] = 0x1200;
  assert(raspi4b_genet_restart_autoneg(&resources) == -EBUSY);
  assert(write_count == 0);
  registers[0] = 0x1140;
  write_error = -ETIMEDOUT;
  assert(raspi4b_genet_restart_autoneg(&resources) == -ETIMEDOUT);
  assert(write_count == 1 && write_register == 0 && write_value == 0x1340);
  write_error = 0;
  assert(raspi4b_genet_restart_autoneg(&resources) == 0);
  assert(write_count == 2 && write_value == 0x1340);
  reset();
  assert(mii_negotiated_link(NULL, registers, &generic) == -EINVAL);
  assert(mii_negotiated_link(generic_read, registers, NULL) == -EINVAL);
  assert(generic.speed_mbps == 42 && generic.full_duplex == 42);
  assert(mii_negotiated_link(generic_read, registers, &generic) == 0);
  assert(generic.speed_mbps == 1000 && generic.full_duplex == 1);
  registers[0] = 0x11000;
  assert(mii_negotiated_link(generic_read, registers, &generic) == -EIO);
  assert(generic.speed_mbps == 1000 && generic.full_duplex == 1);
  reset();
  assert(raspi4b_genet_negotiated_link(NULL, &link) == -EINVAL);
  assert(raspi4b_genet_negotiated_link(&resources, NULL) == -EINVAL);
  assert(raspi4b_genet_negotiated_link(&resources, &link) == 0);
  assert(link.speed_mbps == 1000 && link.full_duplex == 1);
  reset();
  registers[10] = 0x0400;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == 0);
  assert(link.speed_mbps == 1000 && link.full_duplex == 0);
  reset();
  registers[10] = 0;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == 0);
  assert(link.speed_mbps == 100 && link.full_duplex == 1);
  reset();
  registers[1] &= ~0x0100u;
  registers[5] = 0x40a1;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == 0);
  assert(link.speed_mbps == 100 && link.full_duplex == 0);
  reset();
  registers[10] = 0;
  registers[5] = 0x4061;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == 0);
  assert(link.speed_mbps == 10 && link.full_duplex == 1);
  reset();
  registers[10] = 0;
  registers[5] = 0x4021;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == 0);
  assert(link.speed_mbps == 10 && link.full_duplex == 0);

  link.speed_mbps = link.full_duplex = 42;
  reset();
  registers[0] = 0;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == -ENOTSUP);
  reset();
  registers[1] = 0x0100;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == -EAGAIN);
  reset();
  registers[0] |= 0x0800;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == -EAGAIN);
  reset();
  registers[0] |= 0x4000;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == -EAGAIN);
  reset();
  registers[5] &= ~0x4000u;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == -EAGAIN);
  reset();
  registers[5] = 0x4002;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == -ENOTSUP);
  reset();
  registers[10] |= 0x8000;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == -EIO);
  reset();
  registers[10] = 0;
  registers[4] = registers[5] = 0x4201;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == -ENOTSUP);
  reset();
  fail_register = 9;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == -EIO);
  reset();
  drop_after_sample = 1;
  assert(raspi4b_genet_negotiated_link(&resources, &link) == -EAGAIN);
  assert(link.speed_mbps == 42 && link.full_duplex == 42);
  puts("GENET PHY negotiation tests passed.");
  return 0;
}
