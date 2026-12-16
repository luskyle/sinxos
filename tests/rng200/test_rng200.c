/****************************************************************************
 * tests/rng200/test_rng200.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>

#include "drivers/random/bcm_rng200.h"
#include "sinxos/libs/mutex.h"

#define BASE 0xfe104000u

static uint32_t control;
static uint32_t status;
static uint32_t fifo_count;
static uint32_t fifo_data;
static unsigned int writes;
static unsigned int data_reads;
static unsigned int delays;
static int lock_error;
static int unlock_error;
static int fail_after_data;

uint32_t getreg32(unsigned long address)
{
  switch (address - BASE)
    {
      case 0x00: return control;
      case 0x18:
        return status | (fail_after_data && data_reads ? 0x20u : 0);
      case 0x20:
        data_reads++;
        return fifo_data;
      case 0x24: return fifo_count;
      default: assert(0); return 0;
    }
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(address == BASE);
  control = value;
  writes++;
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 10);
  delays++;
}

int nxmutex_lock(mutex_t *mutex)
{
  (void)mutex;
  return lock_error;
}

int nxmutex_unlock(mutex_t *mutex)
{
  (void)mutex;
  return unlock_error;
}

static void reset(void)
{
  control = status = writes = data_reads = delays = 0;
  fifo_count = 1;
  fifo_data = 0x12345678;
  lock_error = unlock_error = fail_after_data = 0;
}

int main(void)
{
  uint32_t value = 0xaaaaaaaa;

  reset();
  assert(bcm_rng200_read_word(0, &value) == -EINVAL);
  assert(bcm_rng200_read_word(BASE + 1, &value) == -EINVAL);
  assert(bcm_rng200_read_word(UINTPTR_MAX - 3, &value) == -EINVAL);
  assert(bcm_rng200_read_word(BASE, NULL) == -EINVAL);
  assert(writes == 0 && value == 0xaaaaaaaa);

  assert(bcm_rng200_read_word(BASE, &value) == 0);
  assert(value == fifo_data && control == 1 && writes == 1);
  assert(bcm_rng200_read_word(BASE, &value) == 0 && writes == 1);

  reset();
  value = 0xaaaaaaaa;
  control = 2;
  assert(bcm_rng200_read_word(BASE, &value) == -EBUSY);
  assert(writes == 0 && value == 0xaaaaaaaa);
  control = 3;
  assert(bcm_rng200_read_word(BASE, &value) == 0);
  assert(writes == 0 && control == 3 && value == fifo_data);

  reset();
  value = 0xaaaaaaaa;
  status = 0x80000000u;
  assert(bcm_rng200_read_word(BASE, &value) == -EIO);
  assert(writes == 0 && data_reads == 0 && value == 0xaaaaaaaa);

  reset();
  fail_after_data = 1;
  assert(bcm_rng200_read_word(BASE, &value) == -EIO);
  assert(data_reads == 1 && value == 0xaaaaaaaa);

  reset();
  fifo_count = 0x100;
  assert(bcm_rng200_read_word(BASE, &value) == -ETIMEDOUT);
  assert(delays == 1000 && data_reads == 0 && value == 0xaaaaaaaa);

  reset();
  lock_error = -EINTR;
  assert(bcm_rng200_read_word(BASE, &value) == -EINTR);
  assert(writes == 0 && value == 0xaaaaaaaa);

  reset();
  unlock_error = -EPERM;
  assert(bcm_rng200_read_word(BASE, &value) == -EPERM);
  assert(value == 0xaaaaaaaa);

  puts("RNG200 driver tests passed.");
  return 0;
}
