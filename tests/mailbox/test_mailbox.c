/****************************************************************************
 * tests/mailbox/test_mailbox.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "sinxos/libs/mutex.h"

#define BASE 0xfe00b880u
#define BUS 0xc0100000u
#define EMPTY (1u << 30)
#define FULL (1u << 31)
#define RESPONSE (1u << 31)

static int submitted;
static int flushed;
static int invalidated;
static int received;
static int lock_result;
static int unlock_result;
static int mode;
static size_t cache_line = 64;
static unsigned int waits;

int nxmutex_lock(mutex_t *mutex)
{
  (void)mutex;
  return lock_result;
}

int nxmutex_unlock(mutex_t *mutex)
{
  (void)mutex;
  return unlock_result;
}

size_t up_get_dcache_linesize(void)
{
  return cache_line;
}

void up_flush_dcache(uintptr_t start, uintptr_t end)
{
  assert(start == bcm2835_mailbox_buffer_address());
  assert(end - start == BCM2835_MAILBOX_BUFFER_SIZE);
  assert(!submitted);
  flushed++;
}

void up_invalidate_dcache(uintptr_t start, uintptr_t end)
{
  assert(start == bcm2835_mailbox_buffer_address());
  assert(end - start == BCM2835_MAILBOX_BUFFER_SIZE);
  assert(received);
  invalidated++;
}

void up_udelay(unsigned int us)
{
  assert(us == 10);
  waits++;
}

uint32_t getreg32(unsigned long address)
{
  if (address == BASE + 0x18)
    {
      if (mode == 3 && !submitted)
        {
          return 0;
        }

      if (mode == 6 && submitted)
        {
          return UINT32_MAX;
        }

      return submitted && mode != 2 ? 0 : EMPTY;
    }

  if (address == BASE + 0x38)
    {
      return mode == 1 ? FULL : 0;
    }

  assert(address == BASE && submitted);
  received++;
  return mode == 4 ? BUS + 0x18 : BUS + 8;
}

void putreg32(uint32_t value, unsigned long address)
{
  uint32_t *buffer = (uint32_t *)bcm2835_mailbox_buffer_address();

  assert(address == BASE + 0x20 && value == BUS + 8);
  assert(flushed && !submitted);
  if (mode == 13)
    {
      assert(buffer[0] == 32 && buffer[1] == 0 && buffer[2] == 0x30041 &&
             buffer[3] == 8 && buffer[4] == 8 && buffer[5] == 130 &&
             buffer[6] == 0 && buffer[8] == 0);
    }
  else if (mode >= 10)
    {
      assert(buffer[0] == 32 && buffer[1] == 0 && buffer[2] == 0x30002 &&
             buffer[3] == 8 && buffer[4] == 8 && buffer[5] == 2 &&
             buffer[7] == 0);
    }
  else if (mode == 8 || mode == 9)
    {
      assert(buffer[0] == 32 && buffer[1] == 0 && buffer[2] == 0x30006 &&
             buffer[3] == 8 && buffer[4] == 8 && buffer[5] == 0 &&
             buffer[7] == 0);
    }
  else
    {
      assert(buffer[0] == 28 && buffer[1] == 0 && buffer[2] == 1 &&
             buffer[3] == 4 && buffer[4] == 4 && buffer[6] == 0);
    }
  submitted++;
  buffer[1] = RESPONSE;
  if (mode == 13)
    {
      buffer[4] = RESPONSE | 8;
      buffer[5] = 0;
      buffer[6] = 1;
    }
  else if (mode >= 10)
    {
      buffer[4] = RESPONSE | 8;
      buffer[5] = mode == 12 ? 3 : 2;
      buffer[6] = mode == 11 ? 0 : 48000000;
    }
  else if (mode == 8 || mode == 9)
    {
      buffer[4] = RESPONSE | 8;
      buffer[5] = mode == 9 ? 1 : 0;
      buffer[6] = 42000;
    }
  else
    {
      buffer[4] = mode == 5 ? RESPONSE : RESPONSE | 4;
      buffer[5] = 0x12345678;
    }
}

int main(int argc, char **argv)
{
  uint32_t revision = 0xdeadbeef;
  int ret;

  assert(argc == 2);
  mode = atoi(argv[1]);
  assert((bcm2835_mailbox_buffer_address() &
          (BCM2835_MAILBOX_BUFFER_SIZE - 1u)) == 0);
  assert(bcm2835_mailbox_firmware_revision(0, BUS, &revision) == -EINVAL);
  assert(bcm2835_mailbox_firmware_revision(BASE, BUS + 1, &revision) == -EINVAL);
  assert(bcm2835_mailbox_firmware_revision(BASE, BUS, NULL) == -EINVAL);
  assert(bcm2835_mailbox_clock_rate(BASE, BUS, 0, &revision) == -EINVAL);
  assert(bcm2835_mailbox_clock_rate(BASE, BUS, 2, NULL) == -EINVAL);
  {
    uint32_t words[2] = { 130, 0 };
    unsigned int count = 0;
    assert(bcm2835_mailbox_property(BASE, BUS, 0, words, 2, &count) ==
           -EINVAL);
    assert(bcm2835_mailbox_property(BASE, BUS, 0x30041u, NULL, 2, &count) ==
           -EINVAL);
    assert(bcm2835_mailbox_property(BASE, BUS, 0x30041u, words, 2, NULL) ==
           -EINVAL);
    assert(bcm2835_mailbox_property(BASE, BUS, 0x30041u, words, 0, &count) ==
           -EINVAL);
    assert(bcm2835_mailbox_property(BASE, BUS, 0x30041u, words,
                                    BCM2835_MAILBOX_MAX_VALUE_WORDS + 1,
                                    &count) == -EINVAL);
  }
  cache_line = 512;
  assert(bcm2835_mailbox_firmware_revision(BASE, BUS, &revision) == -ENOTSUP);
  cache_line = 64;
  lock_result = -EINTR;
  assert(bcm2835_mailbox_firmware_revision(BASE, BUS, &revision) == -EINTR);
  lock_result = 0;
  unlock_result = mode == 7 ? -EIO : 0;

  if (mode == 13)
    {
      uint32_t words[2] = { 130, 0 };
      unsigned int count = 0;
      ret = bcm2835_mailbox_property(BASE, BUS, 0x30041u, words, 2, &count);
      if (ret == 0)
        {
          assert(count == 2 && words[0] == 0 && words[1] == 1);
        }
    }
  else if (mode >= 10)
    {
      ret = bcm2835_mailbox_clock_rate(BASE, BUS, 2, &revision);
    }
  else if (mode == 8 || mode == 9)
    {
      ret = bcm2835_mailbox_temperature(BASE, BUS, &revision);
    }
  else
    {
      ret = bcm2835_mailbox_firmware_revision(BASE, BUS, &revision);
    }
  switch (mode)
    {
    case 0:
      assert(ret == 0 && revision == 0x12345678);
      assert(flushed == 1 && invalidated == 1 && received == 1);
      break;
    case 1:
      assert(ret == -ETIMEDOUT && !submitted && waits == 100000);
      mode = 0;
      assert(bcm2835_mailbox_firmware_revision(BASE, BUS, &revision) == 0);
      break;
    case 2:
      assert(ret == -ETIMEDOUT && submitted && waits == 100000);
      assert(bcm2835_mailbox_firmware_revision(BASE, BUS, &revision) == -EBUSY);
      assert(submitted == 1 && !invalidated && revision == 0xdeadbeef);
      break;
    case 3:
      assert(ret == -EBUSY && !submitted && !flushed);
      break;
    case 4:
    case 6:
      assert(ret == -EIO && submitted && !invalidated);
      assert(bcm2835_mailbox_firmware_revision(BASE, BUS, &revision) == -EBUSY);
      assert(revision == 0xdeadbeef);
      break;
    case 5:
    case 7:
    case 9:
    case 12:
      assert(ret == -EIO && submitted && invalidated == 1);
      assert(revision == 0xdeadbeef);
      break;
    case 8:
      assert(ret == 0 && revision == 42000);
      assert(flushed == 1 && invalidated == 1 && received == 1);
      break;
    case 10:
      assert(ret == 0 && revision == 48000000 && invalidated == 1);
      break;
    case 13:
      assert(ret == 0 && flushed == 1 && invalidated == 1 && received == 1);
      break;
    case 11:
      assert(ret == -ENODEV && revision == 0xdeadbeef && invalidated == 1);
      break;
    default:
      assert(0);
    }

  puts("BCM2835 mailbox test passed.");
  return 0;
}
