/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "bsp/arm64/raspi4b/src/raspi4b_i2s_tone.h"
#include "bsp/arm64/raspi4b/src/raspi4b_i2s_device.h"

static unsigned int inits, applies, writes, restore_calls, close_calls, recover_close_calls;
static unsigned int words, write_fail;
static uint32_t first_word, last_word;

int raspi4b_i2s_device_initialize_board(struct raspi4b_i2s_device_s *d,
                                        unsigned int source)
{ assert(source == 1); inits++; d->ready = true; return 0; }
int raspi4b_i2s_device_apply(struct raspi4b_i2s_device_s *d,
                             const struct bcm2835_i2s_config_s *c)
{
  assert(d->ready && c->sample_rate_hz == 48000 && c->data_bits == 16 &&
         c->direction == BCM2835_I2S_TX); applies++; return 0;
}
int raspi4b_i2s_device_write(struct raspi4b_i2s_device_s *d,
                             const uint32_t *w, size_t n, unsigned int timeout)
{
  assert(d->ready && timeout == 1000000u && n && n <= 32); writes++;
  if (write_fail && --write_fail == 0) return -EIO;
  if (!words) first_word = w[0];
  last_word = w[n - 1]; words += (unsigned int)n; return 0;
}
int raspi4b_i2s_device_restore(struct raspi4b_i2s_device_s *d)
{ assert(d->ready); restore_calls++; return 0; }
int raspi4b_i2s_device_close(struct raspi4b_i2s_device_s *d)
{ close_calls++; memset(d, 0, sizeof(*d)); return 0; }
int raspi4b_i2s_device_recover_close(struct raspi4b_i2s_device_s *d)
{ recover_close_calls++; memset(d, 0, sizeof(*d)); return 0; }

static void reset(void)
{
  inits = applies = writes = restore_calls = close_calls = recover_close_calls = 0;
  words = write_fail = 0; first_word = last_word = 0;
}

int main(void)
{
  struct raspi4b_i2s_tone_result_s result;
  reset();
  assert(raspi4b_i2s_tone_run(NULL) == -EINVAL);
  assert(raspi4b_i2s_tone_run(&result) == 0);
  assert(inits == 1 && applies == 1 && writes == 150 && words == 4800);
  assert(first_word == 0x7fff7fffu && last_word == 0x80008000u);
  assert(restore_calls == 1 && close_calls == 1 && recover_close_calls == 0);
  assert(result.frames_written == 4800 && result.writes == 150 &&
         result.error == 0 && result.restored);

  reset(); write_fail = 2;
  assert(raspi4b_i2s_tone_run(&result) == -EIO);
  assert(inits == 1 && applies == 1 && writes == 2 && words == 32);
  assert(restore_calls == 0 && close_calls == 0 && recover_close_calls == 1);
  assert(result.frames_written == 32 && result.writes == 1 &&
         result.error == -EIO && !result.restored);
  puts("Raspberry Pi I2S tone diagnostic tests passed.");
  return 0;
}
