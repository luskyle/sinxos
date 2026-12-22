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
#include "sinxos/arch/irq.h"

static uint32_t last_tag;
static uint32_t last_value[4];
static uint32_t response_result;
static unsigned int response_words;
static int property_ret;
static int calls;
static bool limits_mode;
static unsigned int limits_call;
static unsigned int limits_fail;
static unsigned int limits_bad_length;
static unsigned int limits_bad_id;
static uint32_t limits_values[5];
static unsigned int limits_cases;
static bool set_mode;
static unsigned int set_call;
static unsigned int set_fail;
static unsigned int set_bad_length;
static unsigned int set_bad_id;
static uint32_t set_values[7];
static uint32_t set_requested;
static unsigned int set_cases;

bool up_interrupt_context(void) { return false; }

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words_out)
{
  assert(base == 0xfe00b880u && bus_address == 0xc0100000u);
  assert(value_words <= 4);
  if (set_mode)
    {
      static const uint32_t tags[] =
        {0x30004, 0x30007, 0x30002, 0x30007, 0x30004,
         0x38002, 0x30002};
      unsigned int n = set_call++;
      assert(n < 7 && tag == tags[n] && value_words == 2 &&
             value[0] == FIRMWARE_CLOCK_ARM);
      *response_words_out = set_bad_length == n + 1 ? 1 : 2;
      value[0] = set_bad_id == n + 1 ? FIRMWARE_CLOCK_CORE :
                 FIRMWARE_CLOCK_ARM;
      if (n == 5u)
        {
          set_requested = value[1];
        }
      value[1] = set_values[n];
      if (set_fail == n + 1)
        {
          return -ETIMEDOUT;
        }
      return 0;
    }
  if (limits_mode)
    {
      static const uint32_t tags[] =
        {0x30004, 0x30007, 0x30002, 0x30007, 0x30004};
      unsigned int n = limits_call++;
      assert(n < 5 && tag == tags[n] && value_words == 2 &&
             value[0] == FIRMWARE_CLOCK_CORE);
      if (limits_fail == n + 1)
        {
          return -ETIMEDOUT;
        }
      *response_words_out = limits_bad_length == n + 1 ? 1 : 2;
      value[0] = limits_bad_id == n + 1 ? 3 : FIRMWARE_CLOCK_CORE;
      value[1] = limits_values[n];
      return 0;
    }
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

static void reset_limits(void)
{
  limits_call = limits_fail = limits_bad_length = limits_bad_id = 0;
  limits_values[0] = limits_values[4] = 500000000;
  limits_values[1] = limits_values[3] = 200000000;
  limits_values[2] = 300000000;
}

static void check_limits(struct firmware_clock_s *clock, int expected)
{
  struct firmware_clock_limits_s result;
  struct firmware_clock_limits_s before;
  memset(&result, 0xaa, sizeof(result));
  before = result;
  assert(firmware_clock_get_limits(clock, FIRMWARE_CLOCK_CORE,
                                   &result) == expected);
  if (expected < 0)
    {
      assert(memcmp(&result, &before, sizeof(result)) == 0);
    }
  else
    {
      assert(limits_call == 5 && result.maximum_hz == limits_values[0] &&
             result.minimum_hz == limits_values[1] &&
             result.configured_hz == limits_values[2]);
    }
  limits_cases++;
}

static void limits_tests(struct firmware_clock_s *clock)
{
  unsigned int i;
  struct firmware_clock_limits_s result;
  limits_mode = true;
  reset_limits();
  assert(firmware_clock_get_limits(NULL, 4, &result) == -EINVAL);
  assert(firmware_clock_get_limits(clock, 0, &result) == -EINVAL);
  assert(firmware_clock_get_limits(clock, 4, NULL) == -EINVAL);
  assert(limits_call == 0);
  check_limits(clock, 0);
  for (i = 1; i <= 5; i++)
    {
      reset_limits();
      limits_fail = i;
      check_limits(clock, -ETIMEDOUT);
      assert(limits_call == i);
      reset_limits();
      limits_bad_length = i;
      check_limits(clock, -EIO);
      reset_limits();
      limits_bad_id = i;
      check_limits(clock, -EIO);
      reset_limits();
      limits_values[i - 1] = 0;
      check_limits(clock, -ENODEV);
    }
  reset_limits();
  limits_values[4]++;
  check_limits(clock, -EAGAIN);
  reset_limits();
  limits_values[3]--;
  check_limits(clock, -EAGAIN);
  reset_limits();
  limits_values[1] = limits_values[3] = 600000000;
  check_limits(clock, -ERANGE);
  reset_limits();
  limits_values[2] = 100000000;
  check_limits(clock, -ERANGE);
  reset_limits();
  limits_values[2] = 600000000;
  check_limits(clock, -ERANGE);
  reset_limits();
  limits_values[2] = limits_values[1];
  check_limits(clock, 0);
  reset_limits();
  limits_values[2] = limits_values[0];
  check_limits(clock, 0);
  reset_limits();
  for (i = 0; i < 5; i++)
    {
      limits_values[i] = 300000000;
    }
  check_limits(clock, 0);
  limits_mode = false;
  printf("Firmware clock limits: %u bounded-query cases and unchanged "
         "failed outputs passed; no lease granted.\n", limits_cases);
}

static void reset_set(void)
{
  set_call = set_fail = set_bad_length = set_bad_id = 0;
  set_requested = 0;
  set_values[0] = set_values[4] = 800000000u;
  set_values[1] = set_values[3] = 200000000u;
  set_values[2] = 600000000u;
  set_values[5] = set_values[6] = 700000000u;
}

static void check_set(struct firmware_clock_s *clock, uint32_t requested,
                      int expected, uint32_t expected_actual)
{
  uint32_t actual = 0xdeadbeefu;
  assert(firmware_clock_set_rate(clock, FIRMWARE_CLOCK_ARM,
                                 requested, &actual) == expected);
  if (expected < 0)
    {
      assert(actual == 0xdeadbeefu);
    }
  else
    {
      assert(actual == expected_actual && set_requested == requested);
    }
  set_cases++;
}

static void set_tests(struct firmware_clock_s *clock)
{
  uint32_t actual = 0xdeadbeefu;
  unsigned int i;
  set_mode = true;
  reset_set();
  assert(firmware_clock_set_rate(NULL, FIRMWARE_CLOCK_ARM, 700000000u,
                                 &actual) == -EINVAL);
  assert(firmware_clock_set_rate(clock, 0, 700000000u,
                                 &actual) == -EINVAL);
  assert(firmware_clock_set_rate(clock, FIRMWARE_CLOCK_COUNT,
                                 700000000u, &actual) == -EINVAL);
  assert(firmware_clock_set_rate(clock, FIRMWARE_CLOCK_ARM, 0,
                                 &actual) == -EINVAL);
  assert(firmware_clock_set_rate(clock, FIRMWARE_CLOCK_ARM,
                                 700000000u, NULL) == -EINVAL);
  assert(set_call == 0);

  reset_set();
  check_set(clock, 700000000u, 0, 700000000u);
  assert(set_call == 7);
  reset_set();
  set_values[5] = set_values[6] = 600000000u;
  check_set(clock, 750000000u, 0, 600000000u);
  assert(set_call == 7);

  reset_set();
  check_set(clock, 199999999u, -ERANGE, 0);
  assert(set_call == 5);
  reset_set();
  check_set(clock, 800000001u, -ERANGE, 0);
  assert(set_call == 5);

  for (i = 1; i <= 7; i++)
    {
      reset_set();
      set_fail = i;
      check_set(clock, 700000000u, i <= 6 ? -ETIMEDOUT : -EUCLEAN, 0);
      assert(set_call == i);
      reset_set();
      set_bad_length = i;
      check_set(clock, 700000000u, i <= 5 ? -EIO : -EUCLEAN, 0);
      assert(set_call == i);
      reset_set();
      set_bad_id = i;
      check_set(clock, 700000000u, i <= 5 ? -EIO : -EUCLEAN, 0);
      assert(set_call == i);
      reset_set();
      set_values[i - 1] = 0;
      check_set(clock, 700000000u,
                i <= 5 ? -ENODEV : -EUCLEAN, 0);
      assert(set_call == i);
    }

  reset_set();
  set_values[5] = 700000000u;
  set_values[6] = 650000000u;
  check_set(clock, 700000000u, -EAGAIN, 0);
  assert(set_call == 7);
  reset_set();
  set_values[5] = set_values[6] = 900000000u;
  check_set(clock, 700000000u, -ERANGE, 0);
  assert(set_call == 7);

  set_mode = false;
  printf("Firmware clock set: %u bounded/confirmed cases passed; no lease "
         "or automatic rollback.\n", set_cases);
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
  assert(firmware_clock_get_measured_rate(&clock, 0, &rate) == -EINVAL);
  assert(firmware_clock_get_measured_rate(&clock, FIRMWARE_CLOCK_COUNT,
                                          &rate) == -EINVAL);
  assert(firmware_clock_get_measured_rate(&clock, FIRMWARE_CLOCK_ARM,
                                          NULL) == -EINVAL);

  property_ret = 0;
  response_words = 2;
  response_result = 48000000u;
  assert(firmware_clock_get_rate(&clock, FIRMWARE_CLOCK_UART,
                                 &rate) == 0);
  assert(rate == 48000000u && last_tag == 0x00030002u);
  assert(last_value[0] == FIRMWARE_CLOCK_UART);
  response_result = 748000000u;
  assert(firmware_clock_get_measured_rate(&clock, FIRMWARE_CLOCK_ARM,
                                          &rate) == 0);
  assert(rate == 748000000u && last_tag == 0x00030047u &&
         last_value[0] == FIRMWARE_CLOCK_ARM);
  response_result = 0;
  rate = 0xdeadbeefu;
  assert(firmware_clock_get_measured_rate(&clock, FIRMWARE_CLOCK_ARM,
                                          &rate) == -ENODEV);
  assert(rate == 0xdeadbeefu);
  response_result = 748000000u;
  response_words = 1;
  assert(firmware_clock_get_measured_rate(&clock, FIRMWARE_CLOCK_ARM,
                                          &rate) == -EIO);
  response_words = 2;
  property_ret = -ETIMEDOUT;
  assert(firmware_clock_get_measured_rate(&clock, FIRMWARE_CLOCK_ARM,
                                          &rate) == -ETIMEDOUT);
  property_ret = 0;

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

  limits_tests(&clock);
  set_tests(&clock);
  puts("Firmware clock/reset tests passed.");
  return 0;
}
