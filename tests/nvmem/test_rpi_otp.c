/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "drivers/nvmem/rpi_otp.h"

static unsigned int g_calls;
static unsigned int g_fail_call;
static int g_property_error;
static unsigned int g_response_words;
static bool g_forced_response;
static uint32_t g_last_tag;
static unsigned int g_last_words;
static uint32_t g_last_value[32];
static bool g_fail_allocation;

static uint32_t pattern(uint32_t block, uint32_t index)
{
  return 0xa5000000u ^ (block << 16) ^ index;
}

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words)
{
  assert(base == 0xfe00b880u && bus_address == 0xc0100000u &&
         value != NULL && value_words <= 26 && response_words != NULL);
  g_calls++;
  g_last_tag = tag;
  g_last_words = value_words;
  memcpy(g_last_value, value, value_words * sizeof(uint32_t));
  if (g_property_error < 0)
    {
      return g_property_error;
    }
  if (g_fail_call != 0 && g_calls == g_fail_call)
    {
      return -ETIMEDOUT;
    }
  uint32_t block = value[0];
  uint32_t index = value[1];
  uint32_t words = value[2];
  assert(words <= RPI_OTP_CHUNK_WORDS);
  for (uint32_t i = 0; i < words; i++)
    {
      value[3 + i] = pattern(block, index + i);
    }
  *response_words = g_forced_response ? g_response_words : 3u + words;
  return 0;
}

void *kmm_zalloc(size_t size)
{
  if (g_fail_allocation)
    {
      g_fail_allocation = false;
      return NULL;
    }
  return calloc(1, size);
}

void kmm_free(void *pointer)
{
  free(pointer);
}

static void reset(void)
{
  g_calls = 0;
  g_fail_call = 0;
  g_property_error = 0;
  g_response_words = 0;
  g_forced_response = false;
  g_last_tag = 0;
  g_last_words = 0;
  memset(g_last_value, 0, sizeof(g_last_value));
  g_fail_allocation = false;
}

int main(void)
{
  struct rpi_otp_s otp;
  uint32_t output[40];
  uint32_t expected[40];
  memset(&otp, 0, sizeof(otp));
  reset();

  assert(rpi_otp_initialize(NULL, 0xfe00b880u, 0xc0100000u, 0, 1) ==
         -EINVAL);
  assert(rpi_otp_initialize(&otp, 0, 0xc0100000u, 0, 1) == -EINVAL);
  assert(rpi_otp_initialize(&otp, 0xfe00b881u, 0xc0100000u, 0, 1) ==
         -EINVAL);
  assert(rpi_otp_initialize(&otp, 0xfe00b880u, 0xc0100001u, 0, 1) ==
         -EINVAL);
  assert(rpi_otp_initialize(&otp, 0xfe00b880u, 0xc0100000u, 0, 0) ==
         -EINVAL);
  assert(rpi_otp_initialize(&otp, 0xfe00b880u, 0xc0100000u, 0,
                            RPI_OTP_MAX_WORDS + 1) == -EINVAL);
  assert(rpi_otp_uninitialize(&otp) == -ENODEV);
  assert(rpi_otp_read(&otp, 0, output, 4) == -ENODEV);

  assert(rpi_otp_initialize(&otp, 0xfe00b880u, 0xc0100000u, 3, 40) == 0);
  assert(otp.identity == &otp && g_calls == 0);
  assert(rpi_otp_initialize(&otp, 0xfe00b880u, 0xc0100000u, 3, 40) ==
         -EBUSY);
  assert(rpi_otp_read(&otp, 0, NULL, 0) == 0 && g_calls == 0);
  assert(rpi_otp_read(&otp, 1, output, 4) == -EINVAL);
  assert(rpi_otp_read(&otp, 0, output, 2) == -EINVAL);
  assert(rpi_otp_read(&otp, 0, NULL, 4) == -EINVAL);
  assert(rpi_otp_read(&otp, 40 * 4, output, 4) == -ERANGE);
  assert(rpi_otp_read(&otp, 0, output, 41 * 4) == -ERANGE);
  assert(g_calls == 0);

  assert(rpi_otp_read(&otp, 4, output, 4) == 0);
  assert(g_calls == 1 && g_last_tag == 0x00030024u && g_last_words == 26u);
  assert(g_last_value[0] == 3u && g_last_value[1] == 1u &&
         g_last_value[2] == 1u);
  assert(output[0] == pattern(3, 1));

  memset(output, 0xee, sizeof(output));
  assert(rpi_otp_read(&otp, 0, output, 24 * 4) == 0);
  assert(g_calls == 3);
  assert(g_last_value[0] == 3u && g_last_value[1] == 23u &&
         g_last_value[2] == 1u);
  for (uint32_t i = 0; i < 24; i++)
    {
      assert(output[i] == pattern(3, i));
    }

  memset(output, 0xee, sizeof(output));
  assert(rpi_otp_read(&otp, 8, output, 6 * 4) == 0);
  for (uint32_t i = 0; i < 6; i++)
    {
      assert(output[i] == pattern(3, 2 + i));
    }
  assert(g_last_value[1] == 2u && g_last_value[2] == 6u);

  memset(output, 0x5a, sizeof(output));
  g_forced_response = true;
  g_response_words = 3;
  assert(rpi_otp_read(&otp, 0, output, 4) == -EIO);
  for (uint32_t i = 0; i < 1; i++)
    {
      assert(output[i] == 0x5a5a5a5au);
    }
  g_forced_response = false;
  g_response_words = 0;

  for (uint32_t i = 0; i < 24; i++)
    {
      output[i] = 0x5a5a5a5au;
      expected[i] = 0x5a5a5a5au;
    }
  g_fail_call = g_calls + 2;
  assert(rpi_otp_read(&otp, 0, output, 24 * 4) == -ETIMEDOUT);
  assert(memcmp(output, expected, 24 * sizeof(uint32_t)) == 0);
  g_fail_call = 0;

  g_fail_allocation = true;
  uint32_t before = g_calls;
  assert(rpi_otp_read(&otp, 0, output, 4) == -ENOMEM);
  assert(g_calls == before);

  g_property_error = -EACCES;
  output[0] = 0x5a5a5a5au;
  assert(rpi_otp_read(&otp, 0, output, 4) == -EACCES);
  assert(output[0] == 0x5a5a5a5au);
  g_property_error = 0;

  assert(rpi_otp_uninitialize(&otp) == 0 && otp.identity == NULL);
  assert(rpi_otp_uninitialize(&otp) == -ENODEV);
  puts("Raspberry Pi OTP core tests passed.");
  return 0;
}
