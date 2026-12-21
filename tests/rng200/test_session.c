/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/random/bcm_rng200.h"
#include "sinxos/libs/mutex.h"

#define BASE 0xfe104000u

static uint32_t control;
static uint32_t status;
static uint32_t fifo_count;
static uint32_t words[32];
static unsigned int word_count;
static unsigned int word_index;
static unsigned int writes;
static unsigned int data_reads;
static unsigned int delays;
static unsigned int drop_writes;
static int lock_error;
static int unlock_error;
static bool fail_after_data;

uint32_t getreg32(unsigned long address)
{
  switch (address - BASE)
    {
      case 0x00: return control;
      case 0x18:
        return status | (fail_after_data && data_reads ? 0x20u : 0);
      case 0x20:
        assert(word_index < word_count);
        data_reads++;
        return words[word_index++];
      case 0x24: return fifo_count;
      default: assert(0); return 0;
    }
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(address == BASE);
  writes++;
  if (drop_writes != 0)
    {
      drop_writes--;
      return;
    }
  control = value;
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
  control = status = writes = data_reads = delays = drop_writes = 0;
  fifo_count = 1;
  word_count = 0;
  word_index = 0;
  lock_error = unlock_error = 0;
  fail_after_data = false;
}

static void set_words(const uint32_t *values, unsigned int count)
{
  assert(count <= sizeof(words) / sizeof(words[0]));
  for (unsigned int i = 0; i < count; i++)
    {
      words[i] = values[i];
    }
  word_count = count;
  word_index = 0;
  fifo_count = count == 0 ? 0 : 1;
}

int main(void)
{
  static const uint32_t sequence[] =
    { 0x12345678u, 0x9abcdef1u, 0x55aa00ffu };
  static const uint32_t repeated[] =
    { 0x11u, 0x22u, 0x22u, 0x22u, 0x22u };
  struct bcm_rng200_session_s session;
  struct bcm_rng200_session_s other;
  uint32_t value;

  reset();
  assert(bcm_rng200_session_initialize(NULL, BASE) == -EINVAL);
  assert(bcm_rng200_session_initialize(&session, 0) == -EINVAL);
  assert(bcm_rng200_session_initialize(&session, BASE + 1) == -EINVAL);
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  assert(session.identity == &session && session.active &&
         session.original_control == 0 && writes == 0);
  memset(&other, 0, sizeof(other));
  assert(bcm_rng200_session_initialize(&other, BASE) == -EBUSY);
  value = 0xdeadbeefu;
  assert(bcm_rng200_read_word(BASE, &value) == -EBUSY);
  assert(value == 0xdeadbeefu && data_reads == 0 && writes == 0);

  set_words(sequence, 3);
  assert(bcm_rng200_session_read(&session, &value) == 0);
  assert(value == sequence[0] && control == 1 && writes == 1);
  assert(bcm_rng200_session_read(&session, &value) == 0);
  assert(value == sequence[1] && writes == 1);
  struct bcm_rng200_session_s copied = session;
  assert(bcm_rng200_session_read(&copied, &value) == -ENODEV);
  assert(bcm_rng200_session_close(&session) == 0);
  assert(control == 0 && writes == 2 && session.identity == NULL);
  assert(bcm_rng200_session_read(&session, &value) == -ENODEV);

  reset();
  control = 0x40000000u;
  set_words(sequence, 1);
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  assert(bcm_rng200_session_read(&session, &value) == 0 &&
         control == 0x40000001u);
  assert(bcm_rng200_session_close(&session) == 0);
  assert(control == 0x40000000u && writes == 2);

  reset();
  control = 0x40000001u;
  set_words(sequence, 1);
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  assert(bcm_rng200_session_read(&session, &value) == 0 &&
         value == sequence[0] && writes == 0);
  assert(bcm_rng200_session_close(&session) == 0);
  assert(control == 0x40000001u && writes == 0);

  reset();
  control = 2;
  assert(bcm_rng200_session_initialize(&session, BASE) == -EBUSY &&
         writes == 0 && session.identity == NULL);
  reset();
  status = 0x20u;
  assert(bcm_rng200_session_initialize(&session, BASE) == -EIO &&
         writes == 0 && session.identity == NULL);

  reset();
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  set_words((uint32_t[]){0}, 1);
  value = 0xdeadbeefu;
  assert(bcm_rng200_session_read(&session, &value) == -EIO);
  assert(value == 0xdeadbeefu && session.fault && control == 1);
  assert(bcm_rng200_session_close(&session) == -EUCLEAN);
  assert(control == 1 && session.identity == &session);
  assert(bcm_rng200_session_recover_close(&session) == 0);
  assert(control == 0 && session.identity == NULL);

  reset();
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  set_words((uint32_t[]){UINT32_MAX}, 1);
  value = 0xdeadbeefu;
  assert(bcm_rng200_session_read(&session, &value) == -EIO);
  assert(value == 0xdeadbeefu && session.fault);
  assert(bcm_rng200_session_recover_close(&session) == 0 && control == 0);

  reset();
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  set_words(sequence, 1);
  assert(bcm_rng200_session_read(&session, &value) == 0 && control == 1);
  control = 3;
  assert(bcm_rng200_session_close(&session) == -EUCLEAN);
  assert(session.fault && control == 3 && session.identity == &session);
  control = 0;
  assert(bcm_rng200_session_recover_close(&session) == 0);

  reset();
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  set_words(repeated, 5);
  assert(bcm_rng200_session_read(&session, &value) == 0 &&
         value == repeated[0]);
  assert(bcm_rng200_session_read(&session, &value) == 0 &&
         value == repeated[1]);
  assert(bcm_rng200_session_read(&session, &value) == 0 &&
         value == repeated[2]);
  assert(bcm_rng200_session_read(&session, &value) == 0 &&
         value == repeated[3]);
  value = 0xdeadbeefu;
  assert(bcm_rng200_session_read(&session, &value) == -EIO);
  assert(value == 0xdeadbeefu && session.fault);
  assert(bcm_rng200_session_recover_close(&session) == 0 && control == 0);

  reset();
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  set_words(sequence, 1);
  fail_after_data = true;
  value = 0xdeadbeefu;
  assert(bcm_rng200_session_read(&session, &value) == -EIO);
  assert(value == 0xdeadbeefu && session.fault);
  fail_after_data = false;
  assert(bcm_rng200_session_recover_close(&session) == 0 && control == 0);

  reset();
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  fifo_count = 0;
  value = 0xdeadbeefu;
  assert(bcm_rng200_session_read(&session, &value) == -ETIMEDOUT);
  assert(value == 0xdeadbeefu && delays == 1000 && session.fault);
  assert(bcm_rng200_session_recover_close(&session) == 0 && control == 0);

  reset();
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  control = 3;
  value = 0xdeadbeefu;
  assert(bcm_rng200_session_read(&session, &value) == -EUCLEAN);
  assert(value == 0xdeadbeefu && data_reads == 0 && session.fault);
  control = 0;
  assert(bcm_rng200_session_recover_close(&session) == 0);

  reset();
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  set_words(sequence, 1);
  drop_writes = 1;
  value = 0xdeadbeefu;
  assert(bcm_rng200_session_read(&session, &value) == -EIO);
  assert(session.fault && value == 0xdeadbeefu);
  drop_writes = 0;
  assert(bcm_rng200_session_recover_close(&session) == 0 && control == 0);

  reset();
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  set_words(sequence, 1);
  assert(bcm_rng200_session_read(&session, &value) == 0 && control == 1);
  drop_writes = 1;
  assert(bcm_rng200_session_close(&session) == -EUCLEAN);
  assert(session.fault && control == 1 && session.identity == &session);
  drop_writes = 0;
  assert(bcm_rng200_session_recover_close(&session) == 0 && control == 0);

  reset();
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  set_words(sequence, 2);
  lock_error = -EINTR;
  value = 0xdeadbeefu;
  assert(bcm_rng200_session_read(&session, &value) == -EINTR);
  assert(!session.fault && value == 0xdeadbeefu);
  lock_error = 0;
  assert(bcm_rng200_session_read(&session, &value) == 0 && value == sequence[0]);
  unlock_error = -EPERM;
  value = 0xdeadbeefu;
  assert(bcm_rng200_session_read(&session, &value) == -EPERM);
  assert(session.fault && value == 0xdeadbeefu);
  unlock_error = 0;
  assert(bcm_rng200_session_recover_close(&session) == 0 && control == 0);

  reset();
  assert(bcm_rng200_session_initialize(&session, BASE) == 0);
  set_words(sequence, 1);
  assert(bcm_rng200_session_read(&session, &value) == 0);
  unlock_error = -EPERM;
  assert(bcm_rng200_session_close(&session) == -EPERM);
  assert(control == 0 && session.identity == &session && session.fault);
  unlock_error = 0;
  assert(bcm_rng200_session_recover_close(&session) == 0);
  assert(control == 0 && session.identity == NULL);

  puts("RNG200 controlled session tests passed.");
  return 0;
}
