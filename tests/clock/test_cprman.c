/****************************************************************************
 * tests/clock/test_cprman.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/clock/bcm2711_cprman.h"

#define OSC_HZ 54000000u

static uint32_t regs[BCM2711_CPRMAN_MIN_SIZE / sizeof(uint32_t)];

static void clear_regs(void)
{
  memset(regs, 0, sizeof(regs));
}

int main(void)
{
  struct bcm2711_cprman_clock_info_s info;
  struct bcm2711_cprman_s cprman;
  uint32_t plld = (2u << 12) | 30u;

  assert(bcm2711_cprman_initialize(NULL, regs, sizeof(regs),
                                    OSC_HZ) == -EINVAL);
  assert(bcm2711_cprman_initialize(&cprman, NULL, sizeof(regs),
                                    OSC_HZ) == -EINVAL);
  assert(bcm2711_cprman_initialize(&cprman,
                                    (volatile uint32_t *)((uintptr_t)regs + 1),
                                    sizeof(regs), OSC_HZ) == -EINVAL);
  assert(bcm2711_cprman_initialize(&cprman, regs, sizeof(regs) - 4,
                                    OSC_HZ) == -EINVAL);
  assert(bcm2711_cprman_initialize(&cprman, regs, sizeof(regs),
                                    0) == -EINVAL);
  assert(bcm2711_cprman_initialize(&cprman, regs, sizeof(regs),
                                    OSC_HZ) == 0);
  assert(bcm2711_cprman_get_clock(NULL, BCM2711_CPRMAN_CLOCK_UART,
                                  &info) == -EINVAL);
  assert(bcm2711_cprman_get_clock(&cprman, BCM2711_CPRMAN_CLOCK_UART,
                                  NULL) == -EINVAL);
  assert(bcm2711_cprman_get_clock(&cprman, 18, &info) == -ENODEV);

  clear_regs();
  regs[0x1100 / 4] = plld;
  regs[0x1140 / 4] = plld;
  regs[0x1240 / 4] = 0;
  regs[0x1540 / 4] = 10;
  regs[0x0f0 / 4] = 0x10u | 6u;
  regs[0x0f4 / 4] = 6912u;
  assert(bcm2711_cprman_get_clock(&cprman, BCM2711_CPRMAN_CLOCK_UART,
                                  &info) == 0);
  assert(info.enabled && info.source == 6);
  assert(info.parent_hz == 81000000u);
  assert(info.rate_hz == 48000000u);
  assert(info.ctl == (0x10u | 6u) && info.div == 6912u);

  regs[0x1d0 / 4] = 0x10u | 6u;
  regs[0x1d4 / 4] = 3318u;
  assert(bcm2711_cprman_get_clock(&cprman, BCM2711_CPRMAN_CLOCK_EMMC2,
                                  &info) == 0);
  assert(info.enabled && info.source == 6);
  assert(info.parent_hz == 81000000u);
  assert(info.rate_hz == (((uint64_t)81000000u << 8) / 207u));
  assert(info.rate_hz > 100000000u && info.rate_hz < 101000000u);

  regs[0x0f0 / 4] = 1u;
  regs[0x0f4 / 4] = 4096u;
  assert(bcm2711_cprman_get_clock(&cprman, BCM2711_CPRMAN_CLOCK_UART,
                                  &info) == 0);
  assert(!info.enabled && info.source == 1);
  assert(info.parent_hz == OSC_HZ && info.rate_hz == OSC_HZ);

  regs[0x1120 / 4] = (2u << 12) | 20u;
  regs[0x1520 / 4] = 5;
  regs[0x0f0 / 4] = 0x10u | 5u;
  regs[0x0f4 / 4] = 4096u;
  assert(bcm2711_cprman_get_clock(&cprman, BCM2711_CPRMAN_CLOCK_UART,
                                  &info) == 0);
  assert(info.parent_hz == 108000000u && info.rate_hz == 108000000u);

  regs[0x0f0 / 4] = 0x10u | 2u;
  assert(bcm2711_cprman_get_clock(&cprman, BCM2711_CPRMAN_CLOCK_UART,
                                  &info) == 0);
  assert(info.source == 2 && info.parent_hz == 0 && info.rate_hz == 0);

  regs[0x0f0 / 4] = 0x10u | 6u;
  regs[0x0f4 / 4] = 0;
  assert(bcm2711_cprman_get_clock(&cprman, BCM2711_CPRMAN_CLOCK_UART,
                                  &info) == 0);
  assert(info.parent_hz == 81000000u && info.rate_hz == 0);

  clear_regs();
  regs[0x1100 / 4] = (1u << 12) | 30u;
  regs[0x1400 / 4] = 2;
  regs[0x008 / 4] = 0x10u | 4u;
  regs[0x00c / 4] = 0x1000u;
  assert(bcm2711_cprman_get_clock(&cprman, BCM2711_CPRMAN_CLOCK_VPU,
                                  &info) == 0);
  assert(info.parent_hz == 810000000u);
  assert(info.rate_hz == 810000000u);

  clear_regs();
  regs[0x1140 / 4] = (2u << 12) | 30u;
  regs[0x1540 / 4] = 5;
  regs[0x1c0 / 4] = 0;
  regs[0x1c4 / 4] = 0;
  assert(bcm2711_cprman_enable_clock(&cprman,
                                     BCM2711_CPRMAN_CLOCK_EMMC, 0) == -EINVAL);
  assert(bcm2711_cprman_enable_clock(NULL,
                                     BCM2711_CPRMAN_CLOCK_EMMC,
                                     100000000u) == -EINVAL);
  assert(bcm2711_cprman_enable_clock(&cprman, 18,
                                     100000000u) == -ENODEV);
  assert(bcm2711_cprman_enable_clock(&cprman,
                                     BCM2711_CPRMAN_CLOCK_EMMC,
                                     100000000u) == 0);
  assert((regs[0x1c0 / 4] & 0x1fu) == (0x10u | 6u));
  assert(regs[0x1c4 / 4] != 0);
  assert(bcm2711_cprman_get_clock(&cprman, BCM2711_CPRMAN_CLOCK_EMMC,
                                  &info) == 0);
  assert(info.enabled && info.source == 6);
  assert(info.rate_hz <= 100000000u && info.rate_hz > 99000000u);
  regs[0x1c0 / 4] = 0x10u | 1u;
  regs[0x1c4 / 4] = 0x1000u;
  assert(bcm2711_cprman_enable_clock(&cprman,
                                     BCM2711_CPRMAN_CLOCK_EMMC,
                                     100000000u) == 0);
  assert(regs[0x1c0 / 4] == (0x10u | 1u));
  assert(regs[0x1c4 / 4] == 0x1000u);

  puts("CPRMAN clock tests passed.");
  return 0;
}
