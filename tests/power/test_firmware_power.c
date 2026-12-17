/****************************************************************************
 * tests/power/test_firmware_power.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "drivers/power/raspi_firmware_power.h"

static uint32_t request[2];
static uint32_t response[2];
static uint32_t tag_seen;
static unsigned int words_seen;
static unsigned int response_words;
static int property_ret;
static unsigned int calls;
static uint32_t set_request[2];

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words_out)
{
  assert(base == 0xfe00b880u && bus_address == 0xc0100000u);
  assert(value_words == 2);
  tag_seen = tag;
  words_seen = value_words;
  memcpy(request, value, sizeof(request));
  if (tag == 0x00038030u)
    {
      memcpy(set_request, value, sizeof(set_request));
    }

  calls++;
  if (property_ret < 0)
    {
      return property_ret;
    }

  memcpy(value, response, sizeof(response));
  *response_words_out = response_words;
  return 0;
}

int main(void)
{
  struct raspi_firmware_power_s power;
  bool on = true;
  bool exists = true;

  assert(raspi_firmware_power_initialize(NULL, 0xfe00b880u,
                                          0xc0100000u) == -EINVAL);
  assert(raspi_firmware_power_initialize(&power, 0,
                                          0xc0100000u) == -EINVAL);
  assert(raspi_firmware_power_initialize(&power, 0xfe00b880u, 0) == -EINVAL);
  assert(raspi_firmware_power_initialize(&power, 0xfe00b880u,
                                          0xc0100000u) == 0);

  assert(raspi_firmware_power_get_state(&power, 23, &on, &exists) == -EINVAL);
  assert(raspi_firmware_power_get_state(&power, 0, NULL, &exists) == -EINVAL);
  assert(raspi_firmware_power_get_state(&power, 0, &on, NULL) == -EINVAL);
  assert(raspi_firmware_power_set_state(&power, 0, true, NULL,
                                        &exists) == -EINVAL);

  property_ret = 0;
  response_words = 2;
  response[0] = 6;
  response[1] = 1;
  assert(raspi_firmware_power_get_state(&power, 5, &on, &exists) == 0);
  assert(on && exists);
  assert(tag_seen == 0x00030030u && words_seen == 2);
  assert(request[0] == 6 && request[1] == UINT32_MAX);
  assert(calls == 1);

  response[1] = 0;
  assert(raspi_firmware_power_get_state(&power, 5, &on, &exists) == 0);
  assert(!on && exists);

  response[1] = UINT32_MAX;
  on = true;
  exists = true;
  assert(raspi_firmware_power_get_state(&power, 5, &on, &exists) == 0);
  assert(!on && !exists);

  response_words = 1;
  assert(raspi_firmware_power_get_state(&power, 5, &on, &exists) == -EIO);
  response_words = 2;
  response[0] = 7;
  assert(raspi_firmware_power_get_state(&power, 5, &on, &exists) == -EIO);
  response[0] = 6;
  property_ret = -ETIMEDOUT;
  assert(raspi_firmware_power_get_state(&power, 5, &on, &exists) ==
         -ETIMEDOUT);

  property_ret = 0;
  response[1] = 1;
  assert(raspi_firmware_power_set_state(&power, 5, true, &on,
                                        &exists) == 0);
  assert(tag_seen == 0x00030030u && request[0] == 6 &&
         request[1] == UINT32_MAX);
  assert(set_request[0] == 6 && set_request[1] == 1);
  assert(calls == 8);
  assert(on && exists);

  puts("Raspberry Pi firmware power tests passed.");
  return 0;
}
