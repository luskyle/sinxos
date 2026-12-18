/****************************************************************************
 * tests/watchdog/test_pm_wdt.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/watchdog/bcm2835_pm_wdt.h"

#define BASE 0x100000u
#define SIZE 0x114u

static uint32_t rstc;
static uint32_t rsts;
static uint32_t wdog;
static int fail_read;
static unsigned int dsb_count;

uint32_t getreg32(unsigned long address)
{
  if (fail_read)
    {
      return UINT32_MAX;
    }

  switch (address)
    {
    case BASE + 0x1c:
      return rstc;
    case BASE + 0x20:
      return rsts;
    case BASE + 0x24:
      return wdog;
    default:
      assert(0);
      return 0;
    }
}

void putreg32(uint32_t value, unsigned long address)
{
  switch (address)
    {
    case BASE + 0x1c:
      rstc = value;
      break;
    case BASE + 0x20:
      rsts = value;
      break;
    case BASE + 0x24:
      wdog = value;
      break;
    default:
      assert(0);
    }
}

void test_dsb(void)
{
  dsb_count++;
}

void up_mdelay(unsigned int milliseconds)
{
  (void)milliseconds;
}

int main(void)
{
  struct bcm2835_pm_wdt_s wdt;
  uint32_t saved_rstc;
  uint32_t saved_wdog;
  uint32_t timeleft;
  bool running;

  memset(&wdt, 0, sizeof(wdt));
  assert(bcm2835_pm_wdt_initialize(NULL, BASE, SIZE) == -EINVAL);
  assert(bcm2835_pm_wdt_initialize(&wdt, 0, SIZE) == -EINVAL);
  assert(bcm2835_pm_wdt_initialize(&wdt, BASE + 1, SIZE) == -EINVAL);
  assert(bcm2835_pm_wdt_initialize(&wdt, BASE, 0x27) == -EINVAL);
  assert(bcm2835_pm_wdt_initialize(&wdt, BASE, SIZE) == 0);

  rstc = 0x12340000u;
  rsts = 0x00000100u;
  wdog = 0x5a030000u;
  assert(bcm2835_pm_wdt_is_running(&wdt, NULL) == -EINVAL);
  assert(bcm2835_pm_wdt_is_running(NULL, &running) == -EINVAL);
  assert(bcm2835_pm_wdt_is_running(&wdt, &running) == 0 && !running);
  assert(bcm2835_pm_wdt_keepalive(&wdt) == -EINVAL);

  assert(bcm2835_pm_wdt_set_timeout(&wdt, 0) == -EINVAL);
  assert(bcm2835_pm_wdt_set_timeout(&wdt, 16) == -EINVAL);
  assert(bcm2835_pm_wdt_set_timeout(&wdt, 5) == 0);
  assert(wdog == (0x5a000000u | (5u << 16)));
  assert(bcm2835_pm_wdt_get_timeleft_ms(&wdt, &timeleft) == 0);
  assert(timeleft == 5000u);
  assert(bcm2835_pm_wdt_get_timeleft_ms(&wdt, NULL) == -EINVAL);

  assert(bcm2835_pm_wdt_start(&wdt, 15) == 0);
  assert(wdog == (0x5a000000u | (15u << 16)));
  assert(rstc == (0x5a000000u | 0x12340020u));
  assert(dsb_count == 1);

  assert(bcm2835_pm_wdt_is_running(&wdt, &running) == 0 && running);
  wdog = 1u << 16;
  assert(bcm2835_pm_wdt_keepalive(&wdt) == 0);
  assert(wdog == (0x5a000000u | (15u << 16)));
  wdog = 0;
  assert(bcm2835_pm_wdt_keepalive(&wdt) == 0);
  assert(wdog == (0x5a000000u | (15u << 16)));

  assert(bcm2835_pm_wdt_stop(&wdt) == 0);
  assert(rstc == (0x5a000000u | 0x102u));
  assert(bcm2835_pm_wdt_is_running(&wdt, &running) == 0 && !running);
  assert(bcm2835_pm_wdt_keepalive(&wdt) == -EINVAL);

  assert(bcm2835_pm_wdt_snapshot(&wdt, &saved_rstc, &saved_wdog) == 0);
  assert(saved_rstc == rstc && saved_wdog == wdog);
  assert(bcm2835_pm_wdt_set_timeout(&wdt, 7) == 0);
  assert(bcm2835_pm_wdt_restore_timeout(&wdt, saved_wdog) == 0);
  assert(wdog == saved_wdog);

  assert(bcm2835_pm_wdt_reset(&wdt, &saved_rstc, &saved_wdog) == 0);
  assert(wdog == (0x5a000000u | 10u));
  assert(rstc == 0x5a000122u);

  assert(bcm2835_pm_wdt_poweroff(&wdt) == 0);
  assert((rsts & 0x555u) == 0x555u);
  assert(wdog == (0x5a000000u | 10u));

  fail_read = 1;
  saved_wdog = wdog;
  assert(bcm2835_pm_wdt_start(&wdt, 5) == -EIO);
  assert(wdog == saved_wdog);
  assert(bcm2835_pm_wdt_is_running(&wdt, &running) == -EIO);
  assert(bcm2835_pm_wdt_get_timeleft_ms(&wdt, &timeleft) == -EIO);
  assert(bcm2835_pm_wdt_keepalive(&wdt) == -EIO);
  assert(bcm2835_pm_wdt_snapshot(&wdt, &saved_rstc, &saved_wdog) == -EIO);
  fail_read = 0;
  assert(bcm2835_pm_wdt_initialize(&wdt, BASE, SIZE) == 0);
  assert(bcm2835_pm_wdt_keepalive(&wdt) == -EINVAL);

  puts("BCM2835 PM watchdog driver tests passed.");
  return 0;
}
