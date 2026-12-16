/****************************************************************************
 * tests/watchdog/test_bcm_pm_reset.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>

#include "drivers/watchdog/bcm_pm_reset.h"

static unsigned int step;

uint32_t getreg32(unsigned long address)
{
  assert(step++ == 0 && address == 0x101cu);
  return 0xab12343fu;
}

void putreg32(uint32_t value, unsigned long address)
{
  switch (step++)
    {
      case 1:
        assert(address == 0x1024u && value == (0x5a000000u | 6554u));
        break;
      case 2:
        assert(address == 0x101cu && value == 0x5a12342fu);
        break;
      case 5:
        assert(address == 0x101cu && value == 0x5a000102u);
        break;
      default:
        assert(0);
    }
}

void test_dsb(void)
{
  assert(step == 3 || step == 6);
  step++;
}

void up_mdelay(unsigned int milliseconds)
{
  assert(step++ == 4 && milliseconds == 500);
}

int main(void)
{
  assert(bcm_pm_reset(0, 0x28) == -EINVAL);
  assert(bcm_pm_reset(0x1001, 0x28) == -EINVAL);
  assert(bcm_pm_reset(0x1000, 0x27) == -EINVAL);
  assert(bcm_pm_reset(UINTPTR_MAX - 0x23, 0x28) == -EINVAL);
  assert(step == 0);
  assert(bcm_pm_reset(0x1000, 0x28) == -EIO);
  assert(step == 7);
  puts("BCM PM reset driver tests passed.");
  return 0;
}
