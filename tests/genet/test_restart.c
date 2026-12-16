/****************************************************************************
 * tests/genet/test_restart.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdio.h>

#include "bsp/arm64/raspi4b/src/raspi4b_genet.h"

static int restart_error;
static int link_error;
static int read_error;
static unsigned int restarts;
static unsigned int reads;
static unsigned int waits;
static int observe_restart;

int raspi4b_genet_phy_id(const struct raspi4b_genet_resources_s *resources,
                         unsigned long *id)
{
  assert(resources != NULL && id != NULL);
  *id = 0x600d84a2;
  return 0;
}

int raspi4b_genet_negotiated_link(
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_link_s *link)
{
  assert(resources != NULL && link != NULL);
  return link_error;
}

int raspi4b_genet_restart_autoneg(
  const struct raspi4b_genet_resources_s *resources)
{
  assert(resources != NULL);
  restarts++;
  return restart_error;
}

int raspi4b_genet_phy_read(const struct raspi4b_genet_resources_s *resources,
                           unsigned int reg, unsigned int *value)
{
  assert(resources != NULL && value != NULL);
  if (read_error != 0)
    {
      return read_error;
    }

  if (reg == 0)
    {
      *value = observe_restart && reads == 0 ? 0x1200 : 0x1000;
    }
  else
    {
      assert(reg == 1);
      *value = 0x24;
    }

  reads++;
  return 0;
}

void up_mdelay(unsigned int milliseconds)
{
  assert(milliseconds == 100);
  waits++;
}

int raspi4b_genet_restart_selftest(
  const struct raspi4b_genet_resources_s *resources);

int main(void)
{
  struct raspi4b_genet_resources_s resources = { 0 };

  link_error = -EAGAIN;
  assert(raspi4b_genet_restart_selftest(&resources) == -EAGAIN);
  assert(restarts == 0);
  link_error = 0;
  restart_error = -ETIMEDOUT;
  assert(raspi4b_genet_restart_selftest(&resources) == -ETIMEDOUT);
  assert(restarts == 1 && reads == 0);
  restart_error = 0;
  read_error = -EIO;
  assert(raspi4b_genet_restart_selftest(&resources) == -EIO);
  assert(restarts == 2 && waits == 0);
  read_error = 0;
  observe_restart = 1;
  assert(raspi4b_genet_restart_selftest(&resources) == 0);
  assert(restarts == 3 && waits == 1);
  reads = waits = 0;
  observe_restart = 0;
  assert(raspi4b_genet_restart_selftest(&resources) == -ETIMEDOUT);
  assert(reads == 300 && waits == 100);
  puts("GENET PHY restart diagnostic tests passed.");
  return 0;
}
