/****************************************************************************
 * tests/clock/test_firmware_clock.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/clock/firmware_clock.h"
#include "drivers/mailbox/bcm2835_mailbox.h"
#include "drivers/reset/firmware_reset.h"

static uint32_t last_tag;
static uint32_t last_value[4];
static uint32_t response_result;
static unsigned int response_words;
static int property_ret;
static int calls;

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words_out)
{
  assert(base == 0xfe00b880u && bus_address == 0xc0100000u);
  assert(value_words <= 4);
  last_tag = tag;
  memcpy(last_value, value, value_words * sizeof(uint32_t));
  calls++;
  if (property_ret < 0)
    {
      return property_ret;
    }

  if (tag == 0x00030058u)
    {
      assert(value_words == 1);
      *response_words_out = response_words;
      return 0;
    }

  assert(value_words == 2);
  value[1] = response_result;
  *response_words_out = response_words;
  return 0;
}

int main(void)
{
  struct firmware_reset_s reset;
  struct firmware_clock_s clock;
  uint32_t rate = 0;
  bool enabled = false;

  assert(firmware_clock_initialize(&clock, 0, 0xc0100000u) == -EINVAL);
  assert(firmware_clock_initialize(&clock, 0xfe00b880u, 0) == -EINVAL);
  assert(firmware_clock_initialize(NULL, 0xfe00b880u,
                                   0xc0100000u) == -EINVAL);
  assert(firmware_clock_initialize(&clock, 0xfe00b880u,
                                   0xc0100000u) == 0);
  assert(firmware_clock_get_rate(&clock, 0, &rate) == -EINVAL);
  assert(firmware_clock_get_rate(&clock, FIRMWARE_CLOCK_COUNT,
                                 &rate) == -EINVAL);
  assert(firmware_clock_get_rate(&clock, FIRMWARE_CLOCK_UART,
                                 NULL) == -EINVAL);
  assert(firmware_clock_get_state(&clock, FIRMWARE_CLOCK_UART,
                                  NULL) == -EINVAL);

  property_ret = 0;
  response_words = 2;
  response_result = 48000000u;
  assert(firmware_clock_get_rate(&clock, FIRMWARE_CLOCK_UART,
                                 &rate) == 0);
  assert(rate == 48000000u && last_tag == 0x00030002u);
  assert(last_value[0] == FIRMWARE_CLOCK_UART);

  response_result = 100000000u;
  assert(firmware_clock_get_max_rate(&clock, FIRMWARE_CLOCK_EMMC2,
                                     &rate) == 0);
  assert(rate == 100000000u && last_tag == 0x00030004u);
  response_result = 50000000u;
  assert(firmware_clock_get_min_rate(&clock, FIRMWARE_CLOCK_EMMC2,
                                     &rate) == 0);
  assert(rate == 50000000u && last_tag == 0x00030007u);

  response_result = 1;
  assert(firmware_clock_get_state(&clock, FIRMWARE_CLOCK_UART,
                                  &enabled) == 0);
  assert(enabled && last_tag == 0x00030001u);
  response_result = 0;
  assert(firmware_clock_get_state(&clock, FIRMWARE_CLOCK_UART,
                                  &enabled) == 0);
  assert(!enabled);

  response_result = 0;
  rate = 0xdeadbeef;
  assert(firmware_clock_get_rate(&clock, FIRMWARE_CLOCK_UART,
                                 &rate) == -ENODEV);
  assert(rate == 0xdeadbeef);
  response_result = 48000000u;
  response_words = 1;
  assert(firmware_clock_get_rate(&clock, FIRMWARE_CLOCK_UART,
                                 &rate) == -EIO);
  response_words = 2;
  property_ret = -ETIMEDOUT;
  assert(firmware_clock_get_rate(&clock, FIRMWARE_CLOCK_UART,
                                 &rate) == -ETIMEDOUT);

  assert(firmware_reset_initialize(&reset, 0, 0xc0100000u) == -EINVAL);
  assert(firmware_reset_initialize(&reset, 0xfe00b880u,
                                   0xc0100000u) == 0);
  assert(firmware_reset_assert(&reset, FIRMWARE_RESET_COUNT) == -EINVAL);
  property_ret = 0;
  response_words = 0;
  assert(firmware_reset_assert(&reset, FIRMWARE_RESET_ID_USB) == 0);
  assert(last_tag == 0x00030058u && last_value[0] == 0x00100000u);
  response_words = 1;
  assert(firmware_reset_assert(&reset, FIRMWARE_RESET_ID_USB) == 0);
  response_words = 2;
  assert(firmware_reset_assert(&reset, FIRMWARE_RESET_ID_USB) == -EIO);
  assert(firmware_reset_assert(NULL, FIRMWARE_RESET_ID_USB) == -EINVAL);
  assert(calls > 0);

  puts("Firmware clock/reset tests passed.");
  return 0;
}
