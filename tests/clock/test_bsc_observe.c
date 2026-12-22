/****************************************************************************
 * tests/clock/test_bsc_observe.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_clock.h"
#include "drivers/clock/bcm2711_cprman.h"
#include "sinxos/arch/irq.h"

static struct bcm2711_cprman_s *provider;
static struct bcm2711_cprman_clock_info_s observed[2];
static uint32_t values[5];
static unsigned int observations;
static unsigned int properties;
static unsigned int observation_error;
static unsigned int property_error;
static unsigned int cases;
static bool late_fault;

bool up_interrupt_context(void) { return false; }

int bcm2711_cprman_initialize(struct bcm2711_cprman_s *clock,
                              volatile uint32_t *base, size_t size,
                              uint32_t oscillator)
{
  assert((uintptr_t)base == 0xfe101000 && size == 0x2000 &&
         oscillator == 54000000);
  provider = clock;
  clock->base = base;
  clock->size = size;
  clock->oscillator_hz = oscillator;
  clock->identity = clock;
  return 0; /* The observation model never accesses physical MMIO. */
}

int bcm2711_cprman_get_clock(const struct bcm2711_cprman_s *clock,
                             unsigned int id,
                             struct bcm2711_cprman_clock_info_s *info)
{
  unsigned int n = observations++;
  assert(clock == provider && id == BCM2711_CPRMAN_CLOCK_VPU && n < 2);
  if (observation_error == n + 1)
    {
      return -EIO;
    }
  *info = observed[n];
  if (late_fault && n == 1)
    {
      provider->fault = true;
    }
  return 0;
}

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus, uint32_t tag,
                             uint32_t *value, unsigned int words,
                             unsigned int *response_words)
{
  static const uint32_t tags[] = {0x30004, 0x30007, 0x30002, 0x30007, 0x30004};
  unsigned int n = properties++;
  assert(base == 0xfe00b880 && bus == 0xc0100000 && n < 5 &&
         tag == tags[n] && words == 2 && value[0] == FIRMWARE_CLOCK_CORE);
  if (property_error == n + 1)
    {
      return -ETIMEDOUT;
    }
  *response_words = 2;
  value[1] = values[n];
  return 0;
}

int raspi4b_mailbox_initialize(uintptr_t *base, uint32_t *bus)
{
  (void)base;
  (void)bus;
  assert(0 && "discovery supplies the validated mailbox in this model");
  return -ENOSYS;
}

const void *fdt_get(void)
{
  return NULL;
}

unsigned int fdt_get_size(void)
{
  return 0;
}

static void reset(void)
{
  unsigned int i;
  observations = properties = observation_error = property_error = 0;
  late_fault = false;
  provider->fault = false;
  values[0] = values[4] = 500000000;
  values[1] = values[3] = 200000000;
  values[2] = 300000000;
  for (i = 0; i < 2; i++)
    {
      observed[i] = (struct bcm2711_cprman_clock_info_s)
      {
        .enabled = true, .source = 5, .parent_hz = 1080000000,
        .rate_hz = i == 0 ? 300000000 : 450000000
      };
    }
}

static void check(int expected)
{
  struct raspi4b_bsc_clock_observation_s result;
  struct raspi4b_bsc_clock_observation_s before;
  memset(&result, 0xaa, sizeof(result));
  before = result;
  assert(raspi4b_clock_bsc_observe(&result) == expected);
  if (expected < 0)
    {
      assert(memcmp(&result, &before, sizeof(result)) == 0);
    }
  else
    {
      assert(result.observed_before_hz == observed[0].rate_hz &&
             result.observed_after_hz == observed[1].rate_hz &&
             result.limits.minimum_hz == values[1] &&
             result.limits.maximum_hz == values[0] &&
             result.limits.configured_hz == values[2]);
      assert(observations == 2 && properties == 5);
    }
  cases++;
}

int main(int argc, char **argv)
{
  FILE *input;
  long size;
  void *blob;
  unsigned int i;
  struct raspi4b_bsc_clock_observation_s result;
  assert(raspi4b_clock_bsc_observe(NULL) == -EINVAL);
  assert(raspi4b_clock_bsc_observe(&result) == -ENODEV);
  assert(argc == 2);
  input = fopen(argv[1], "rb");
  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  size = ftell(input);
  assert(size > 0);
  rewind(input);
  blob = malloc(size);
  assert(blob != NULL && fread(blob, 1, size, input) == (size_t)size);
  assert(fclose(input) == 0);
  assert(raspi4b_clock_discover(blob, size, 0xfe00b880, 0xc0100000) == 0);
  reset();
  check(0); /* A changing in-range core is not falsely called fixed. */
  for (i = 1; i <= 5; i++)
    {
      reset();
      property_error = i;
      check(-ETIMEDOUT);
      assert(properties == i && observations == 1);
    }
  for (i = 0; i < 2; i++)
    {
      reset();
      observation_error = i + 1;
      check(-EIO);
      reset();
      observed[i].enabled = false;
      check(-ENODEV);
      reset();
      observed[i].parent_hz = 0;
      check(-ENODEV);
      reset();
      observed[i].rate_hz = 0;
      check(-ENODEV);
      reset();
      observed[i].rate_hz = 199999999;
      check(-ERANGE);
      reset();
      observed[i].rate_hz = 500000001;
      check(-ERANGE);
      reset();
      observed[i].rate_hz = UINT64_C(0x100000000);
      check(-ERANGE);
    }
  reset();
  observed[0].rate_hz = values[1];
  observed[1].rate_hz = values[0];
  check(0);
  reset();
  values[4]++;
  check(-EAGAIN);
  reset();
  provider->fault = true;
  check(-EUCLEAN);
  assert(observations == 0 && properties == 0);
  reset();
  late_fault = true;
  check(-EUCLEAN);
  free(blob);
  printf("BSC board clock observation: %u range/error cases, no clock "
         "writes or lease, and unchanged failed outputs passed.\n", cases);
  return 0;
}
