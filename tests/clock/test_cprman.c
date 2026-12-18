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

void up_udelay(unsigned int us)
{
  (void)us;
  assert(0 && "read-only tests must not wait on a physical gate");
}

static uint32_t regs[BCM2711_CPRMAN_MIN_SIZE / sizeof(uint32_t)];

static void vpu_and_pll_boundaries(struct bcm2711_cprman_s *cprman)
{
  static const struct
  {
    uint32_t source;
    uint32_t channel;
  } paths[] =
  {
    {4, 0x1400}, /* PLLA core. */
    {5, 0x1620}, /* PLLC core0. */
    {6, 0x1440}, /* PLLD core. */
    {8, 0x1420}, /* PLLC core1. */
    {9, 0x1320}  /* PLLC core2. */
  };
  static const uint32_t channels[] = {1, 255, 0};
  struct bcm2711_cprman_clock_info_s info;
  uint32_t original[sizeof(regs) / sizeof(regs[0])];
  unsigned int i;
  unsigned int j;
  unsigned int bit;
  unsigned int cases = 0;

  for (i = 0; i < sizeof(paths) / sizeof(paths[0]); i++)
    {
      for (j = 0; j < sizeof(channels) / sizeof(channels[0]); j++)
        {
          for (bit = 0; bit < 2; bit++)
            {
              uint32_t channel = channels[j] == 0 ? 256 : channels[j];
              memset(regs, 0, sizeof(regs));
              /* Same independent 1.08 GHz parent for all three PLLs. */
              regs[0x1100 / 4] = (1u << 12) | 20u;
              regs[0x1120 / 4] = (1u << 12) | 20u;
              regs[0x1140 / 4] = (1u << 12) | 20u;
              regs[paths[i].channel / 4] = channels[j];
              regs[0x008 / 4] = paths[i].source | (bit << 4);
              regs[0x00c / 4] = 0x2000; /* Divide VPU parent by two. */
              memcpy(original, regs, sizeof(regs));
              assert(bcm2711_cprman_get_clock(cprman,
                        BCM2711_CPRMAN_CLOCK_VPU, &info) == 0);
              assert(info.enabled && info.source == paths[i].source);
              assert(info.parent_hz == 1080000000u / channel);
              assert(info.rate_hz == info.parent_hz / 2);
              assert(bcm2711_cprman_enable_clock(cprman,
                        BCM2711_CPRMAN_CLOCK_VPU, 100000000u) == -EPERM);
              assert(memcmp(original, regs, sizeof(regs)) == 0);
              cases++;
            }
        }
    }

  memset(regs, 0, sizeof(regs));
  regs[0x008 / 4] = 1; /* Oscillator, without any ENABLE bit. */
  regs[0x00c / 4] = 0x1000;
  assert(bcm2711_cprman_get_clock(cprman, BCM2711_CPRMAN_CLOCK_VPU,
                                &info) == 0);
  assert(info.enabled && info.rate_hz == OSC_HZ);
  regs[0x00c / 4] = 0; /* CM zero still means unknown, not divide by 256. */
  assert(bcm2711_cprman_get_clock(cprman, BCM2711_CPRMAN_CLOCK_VPU,
                                &info) == 0);
  assert(info.enabled && info.parent_hz == OSC_HZ && info.rate_hz == 0);
  regs[0x008 / 4] = 2; /* Unsupported test source is never invented. */
  assert(bcm2711_cprman_get_clock(cprman, BCM2711_CPRMAN_CLOCK_VPU,
                                &info) == 0);
  assert(info.enabled && info.parent_hz == 0 && info.rate_hz == 0);

  /* Peripheral clocks still have an ENABLE bit; zero PLL channel works
   * on that path too, without making the consumer clock look ungated.
   */
  regs[0x1140 / 4] = (1u << 12) | 20u;
  regs[0x1540 / 4] = 0;
  regs[0x0f0 / 4] = 6;
  regs[0x0f4 / 4] = 0x1000;
  assert(bcm2711_cprman_get_clock(cprman, BCM2711_CPRMAN_CLOCK_UART,
                                &info) == 0);
  assert(!info.enabled && info.parent_hz == 4218750u &&
         info.rate_hz == 4218750u);
  printf("CPRMAN VPU/PLL: %u mux/divider/gate cases and zero/unknown "
         "source boundaries passed; VPU writes rejected.\n", cases);
}

static void clear_regs(void)
{
  memset(regs, 0, sizeof(regs));
}

int main(void)
{
  struct bcm2711_cprman_clock_info_s info;
  struct bcm2711_cprman_s cprman = { 0 };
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
  /* Passworded writes, BUSY behavior and rollback use the behavioral
   * device model in test_cprman_gate.c, not a plain register array.
   */

  vpu_and_pll_boundaries(&cprman);
  puts("CPRMAN clock tests passed.");
  return 0;
}
