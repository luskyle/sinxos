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
static unsigned int delay_count;
static unsigned int init_write_count;
static unsigned int init_write_reg[16];
static unsigned int init_write_val[16];
static unsigned int init_fail_index[2];
static int init_fail_error[2];
static unsigned int init_reset_pending;
static unsigned int init_reset_reads;
static unsigned int init_reset_clear_after;
static unsigned int init_restart_reads;
static unsigned int init_restart_clear_after;
static unsigned int init_corrupt_at;
static unsigned int init_corrupt_xor;
static unsigned int init_status_down_reads;
static int init_link_down;

void up_mdelay(unsigned int milliseconds)
{
  assert(milliseconds > 0);
  delay_count++;
}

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

static void clear_init_state(void)
{
  unsigned int i;

  delay_count = 0;
  init_write_count = 0;
  for (i = 0; i < 16; i++)
    {
      init_write_reg[i] = 0;
      init_write_val[i] = 0;
    }

  for (i = 0; i < 2; i++)
    {
      init_fail_index[i] = 0;
      init_fail_error[i] = 0;
    }

  init_reset_pending = 0;
  init_reset_reads = 0;
  init_reset_clear_after = 2;
  init_restart_reads = 0;
  init_restart_clear_after = 2;
  init_corrupt_at = 0;
  init_corrupt_xor = 0;
  init_status_down_reads = 0;
  init_link_down = 0;
}

static int init_read(const void *context, unsigned int reg,
                     unsigned int *value)
{
  assert(context == registers && reg < 32 && value != NULL);
  if ((int)reg == fail_register)
    {
      return -EIO;
    }

  if (reg == 0 && init_reset_pending != 0)
    {
      if (init_reset_reads != 0xffffffffu && init_reset_reads > 0)
        {
          init_reset_reads--;
          if (init_reset_reads == 0)
            {
              init_reset_pending = 0;
              registers[0] &= ~0x8000u;
              registers[4] = 0x01e1;
              registers[9] = 0x0300;
            }
        }

      *value = registers[0];
      return 0;
    }

  if (reg == 0 && init_restart_reads != 0)
    {
      if (init_restart_reads != 0xffffffffu && init_restart_reads > 0)
        {
          init_restart_reads--;
          if (init_restart_reads == 0)
            {
              registers[0] &= ~0x0200u;
            }
        }

      *value = registers[0];
      return 0;
    }

  if (reg == 1 && init_link_down != 0)
    {
      *value = registers[1] & ~0x0004u;
      return 0;
    }

  if (reg == 1 && init_status_down_reads > 0)
    {
      init_status_down_reads--;
      *value = registers[1] & ~0x0004u;
      return 0;
    }

  *value = registers[reg];
  return 0;
}

static int init_write(const void *context, unsigned int reg,
                      unsigned int value)
{
  unsigned int i;

  assert(context == registers && reg < 32);
  init_write_count++;
  if (init_write_count <= 16)
    {
      init_write_reg[init_write_count - 1] = reg;
      init_write_val[init_write_count - 1] = value;
    }

  for (i = 0; i < 2; i++)
    {
      if (init_fail_index[i] != 0 && init_fail_index[i] == init_write_count)
        {
          init_fail_index[i] = 0;
          return init_fail_error[i];
        }
    }

  registers[reg] = value;
  if (init_corrupt_at != 0 && init_corrupt_at == init_write_count)
    {
      registers[reg] ^= init_corrupt_xor;
    }

  if (reg == 0)
    {
      if ((value & 0x8000u) != 0)
        {
          init_reset_pending = 1;
          init_reset_reads = init_reset_clear_after;
        }
      else
        {
          init_reset_pending = 0;
          init_restart_reads = (value & 0x0200u) != 0 ?
                               init_restart_clear_after : 0;
        }
    }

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
  clear_init_state();
}

static void init_setup(void)
{
  reset();
  registers[0] = 0x1140;
  registers[1] = 0x796d;
  registers[2] = 0x600d;
  registers[3] = 0x84a2;
  registers[4] = 0x0de1;
  registers[5] = 0x41e1;
  registers[9] = 0x0300;
  registers[10] = 0x0c00;
  registers[15] = 0x3000;
}

static void test_initialize(void)
{
  struct mii_phy_config_s snapshot = { 0x1111, 0x2222, 0x3333, 7 };
  struct mii_phy_config_s saved = { 0 };
  struct mii_link_s link = { 42, 42 };
  struct raspi4b_genet_resources_s resources = { 0 };
  struct raspi4b_genet_link_s board_link = { 42, 42 };

  reset();
  assert(mii_phy_initialize(NULL, init_write, registers, &saved) == -EINVAL);
  assert(mii_phy_initialize(init_read, NULL, registers, &saved) == -EINVAL);
  assert(mii_phy_initialize(init_read, init_write, registers, NULL) == -EINVAL);
  assert(mii_phy_restore(NULL, init_write, registers, &saved) == -EINVAL);
  assert(mii_phy_restore(init_read, NULL, registers, &saved) == -EINVAL);
  assert(mii_phy_restore(init_read, init_write, registers, NULL) == -EINVAL);
  assert(mii_phy_restore(init_read, init_write, registers, &snapshot) == -EINVAL);
  assert(mii_phy_wait_link(NULL, registers, 100, &link) == -EINVAL);
  assert(mii_phy_wait_link(init_read, registers, 0, &link) == -EINVAL);
  assert(mii_phy_wait_link(init_read, registers, 10001, &link) == -EINVAL);
  assert(mii_phy_wait_link(init_read, registers, 100, NULL) == -EINVAL);
  assert(raspi4b_genet_phy_initialize(NULL, &saved) == -EINVAL);
  assert(raspi4b_genet_phy_restore(NULL, &saved) == -EINVAL);
  assert(raspi4b_genet_wait_link(NULL, 100, &board_link) == -EINVAL);
  assert(raspi4b_genet_wait_link(&resources, 100, NULL) == -EINVAL);

  init_setup();
  registers[2] = registers[3] = 0;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) ==
         -ENODEV);
  assert(init_write_count == 0);

  init_setup();
  registers[0] = 0x8000;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) ==
         -EBUSY);
  registers[0] = 0x1200;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) ==
         -EBUSY);
  assert(init_write_count == 0);

  init_setup();
  registers[1] &= ~0x0008u;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) ==
         -ENOTSUP);
  registers[1] = 0x0020;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) ==
         -ENOTSUP);
  assert(init_write_count == 0);

  init_setup();
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) == 0);
  assert(saved.control == 0x1140 && saved.advertise == 0x0de1 &&
         saved.gig_control == 0x0300 && saved.has_gig_control == 1);
  assert(init_write_count == 4);
  assert(init_write_reg[0] == 0 && init_write_val[0] == 0x8000);
  assert(init_write_reg[1] == 4 && init_write_val[1] == 0x01e1);
  assert(init_write_reg[2] == 9 && init_write_val[2] == 0x0200);
  assert(init_write_reg[3] == 0 && init_write_val[3] == 0x1200);
  assert(registers[0] == 0x1000 && registers[4] == 0x01e1 &&
         registers[9] == 0x0200);

  clear_init_state();
  assert(mii_phy_restore(init_read, init_write, registers, &saved) == 0);
  assert(init_write_count == 3);
  assert(init_write_reg[0] == 4 && init_write_val[0] == 0x0de1);
  assert(init_write_reg[1] == 9 && init_write_val[1] == 0x0300);
  assert(init_write_reg[2] == 0 && init_write_val[2] == 0x1340);
  assert((registers[0] & ~0x0200u) == 0x1140);

  saved = (struct mii_phy_config_s){0};
  init_setup();
  registers[1] &= ~0x0100u;
  registers[15] = 0;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) == 0);
  assert(saved.has_gig_control == 0 && saved.gig_control == 0);
  assert(init_write_count == 3 && init_write_reg[1] == 4);
  clear_init_state();
  assert(mii_phy_restore(init_read, init_write, registers, &saved) == 0);
  assert(init_write_count == 2 && init_write_reg[0] == 4 &&
         init_write_reg[1] == 0);

  saved = (struct mii_phy_config_s){0};
  init_setup();
  registers[15] = 0x1000;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) == 0);
  assert(init_write_reg[2] == 9 && init_write_val[2] == 0);

  saved = (struct mii_phy_config_s){0x1111, 0x2222, 0x3333, 7};
  init_setup();
  init_fail_index[0] = 2;
  init_fail_error[0] = -EIO;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) == -EIO);
  assert(saved.control == 0x1111 && saved.advertise == 0x2222 &&
         saved.gig_control == 0x3333 && saved.has_gig_control == 7);
  assert(registers[4] == 0x0de1 && registers[9] == 0x0300 &&
         (registers[0] & ~0x0200u) == 0x1140);

  saved = (struct mii_phy_config_s){0x1111, 0x2222, 0x3333, 7};
  init_setup();
  init_fail_index[0] = 2;
  init_fail_error[0] = -EIO;
  init_fail_index[1] = 3;
  init_fail_error[1] = -EIO;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) ==
         -EUCLEAN);
  assert(saved.control == 0x1111 && saved.has_gig_control == 7);

  init_setup();
  fail_register = 4;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) == -EIO);
  assert(init_write_count == 0);
  fail_register = -1;

  init_setup();
  init_reset_clear_after = 0xffffffffu;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) ==
         -ETIMEDOUT);
  assert(delay_count == 60 && init_write_count == 4);

  init_setup();
  init_restart_clear_after = 0xffffffffu;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) ==
         -ETIMEDOUT);
  assert(delay_count == 101);

  init_setup();
  init_corrupt_at = 2;
  init_corrupt_xor = 1;
  assert(mii_phy_initialize(init_read, init_write, registers, &saved) == -EIO);
  assert(init_write_count == 5);

  saved = (struct mii_phy_config_s){0x1140, 0x0de1, 0x0300, 1};
  clear_init_state();
  init_fail_index[0] = 1;
  init_fail_error[0] = -EIO;
  assert(mii_phy_restore(init_read, init_write, registers, &saved) ==
         -EUCLEAN);
  saved.has_gig_control = 0;
  clear_init_state();
  assert(mii_phy_restore(init_read, init_write, registers, &saved) == 0);
  assert(init_write_count == 2);
  saved = (struct mii_phy_config_s){0x0100, 0x0de1, 0x0300, 1};
  clear_init_state();
  assert(mii_phy_restore(init_read, init_write, registers, &saved) == 0);
  assert(init_write_val[2] == 0x0100);
  saved = (struct mii_phy_config_s){0x1840, 0x0de1, 0x0300, 1};
  clear_init_state();
  assert(mii_phy_restore(init_read, init_write, registers, &saved) == 0);
  assert(init_write_val[2] == 0x1840);

  reset();
  delay_count = 0;
  assert(mii_phy_wait_link(init_read, registers, 100, &link) == 0);
  assert(link.speed_mbps == 1000 && link.full_duplex == 1);
  assert(delay_count == 0);

  reset();
  init_status_down_reads = 2;
  assert(mii_phy_wait_link(init_read, registers, 100, &link) == 0);
  assert(delay_count == 1);

  reset();
  init_link_down = 1;
  link.speed_mbps = link.full_duplex = 42;
  assert(mii_phy_wait_link(init_read, registers, 250, &link) == -ETIMEDOUT);
  assert(link.speed_mbps == 42 && link.full_duplex == 42);
  assert(delay_count == 3);

  reset();
  fail_register = 4;
  assert(mii_phy_wait_link(init_read, registers, 100, &link) == -EIO);
  fail_register = -1;

  reset();
  assert(raspi4b_genet_wait_link(&resources, 100, &board_link) == 0);
  assert(board_link.speed_mbps == 1000 && board_link.full_duplex == 1);
  reset();
  registers[1] &= ~0x0004u;
  assert(raspi4b_genet_wait_link(&resources, 200, &board_link) == -ETIMEDOUT);
  assert(board_link.speed_mbps == 1000 && board_link.full_duplex == 1);
}

static void test_limit_speed(void)
{
  struct mii_phy_config_s snapshot;
  unsigned int failure;

  init_setup();
  registers[9] |= 0x1800;
  assert(mii_phy_limit_speed(init_read, init_write, registers,
                              100, &snapshot) == 0);
  assert(snapshot.control == 0x1140 && snapshot.advertise == 0x0de1);
  assert(snapshot.gig_control == 0x1b00 && snapshot.has_gig_control == 1);
  assert(registers[4] == 0x0de1 && registers[9] == 0x1800);
  assert((registers[0] & ~0x0200u) == 0x1140);
  assert(init_write_count == 3 && init_reset_pending == 0);
  assert(mii_phy_restore(init_read, init_write, registers, &snapshot) == 0);
  assert(registers[4] == 0x0de1 && registers[9] == 0x1b00);

  init_setup();
  assert(mii_phy_limit_speed(init_read, init_write, registers,
                              10, &snapshot) == 0);
  assert(registers[4] == 0x0c61 && registers[9] == 0);
  init_setup();
  registers[1] &= ~0x0100u;
  assert(mii_phy_limit_speed(init_read, init_write, registers,
                              100, &snapshot) == 0);
  assert(snapshot.has_gig_control == 0 && init_write_count == 2);

  init_setup();
  assert(mii_phy_limit_speed(NULL, init_write, registers, 100,
                              &snapshot) == -EINVAL);
  assert(mii_phy_limit_speed(init_read, NULL, registers, 100,
                              &snapshot) == -EINVAL);
  assert(mii_phy_limit_speed(init_read, init_write, registers, 100,
                              NULL) == -EINVAL);
  assert(mii_phy_limit_speed(init_read, init_write, registers, 1000,
                              &snapshot) == -EINVAL);
  registers[0] |= 0x0800;
  assert(mii_phy_limit_speed(init_read, init_write, registers, 100,
                              &snapshot) == -EBUSY);
  assert(init_write_count == 0);
  init_setup();
  registers[4] = 0x0101;
  assert(mii_phy_limit_speed(init_read, init_write, registers, 10,
                              &snapshot) == -ENOTSUP);
  assert(init_write_count == 0);

  for (failure = 1; failure <= 3; failure++)
    {
      init_setup();
      memset(&snapshot, 0x5a, sizeof(snapshot));
      init_fail_index[0] = failure;
      init_fail_error[0] = -EIO;
      assert(mii_phy_limit_speed(init_read, init_write, registers, 10,
                                  &snapshot) == -EIO);
      assert(snapshot.control == 0x5a5a5a5a);
      assert(registers[4] == 0x0de1 && registers[9] == 0x0300);
    }

  init_setup();
  init_fail_index[0] = 2;
  init_fail_error[0] = -EIO;
  init_fail_index[1] = 3;
  init_fail_error[1] = -EIO;
  assert(mii_phy_limit_speed(init_read, init_write, registers, 100,
                              &snapshot) == -EUCLEAN);
}

int main(void)
{
  struct raspi4b_genet_resources_s resources = { 0 };
  struct raspi4b_genet_link_s link = { 42, 42 };
  struct mii_link_s generic = { 42, 42 };
  unsigned long id = 0x12345678;

  test_limit_speed();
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
  test_initialize();
  puts("GENET PHY negotiation tests passed.");
  return 0;
}
