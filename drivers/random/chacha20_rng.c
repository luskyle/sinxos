/****************************************************************************
 * drivers/random/chacha20_rng.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Clean-room implementation of RFC 8439 ChaCha20, the HChaCha20 construction
 * from draft-irtf-cfrg-xchacha, and a fast-key-erasure generator.  No source
 * code was copied from another implementation.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "chacha20_rng.h"

#define CHACHA_BLOCK_SIZE 64u
#define CHACHA_OUTPUT_SIZE 32u

static const uint32_t g_constants[4] =
{
  0x61707865u, 0x3320646eu, 0x79622d32u, 0x6b206574u
};

static uint32_t load32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void store32(uint8_t *p, uint32_t value)
{
  p[0] = (uint8_t)value;
  p[1] = (uint8_t)(value >> 8);
  p[2] = (uint8_t)(value >> 16);
  p[3] = (uint8_t)(value >> 24);
}

static void secure_zero(void *memory, size_t length)
{
  volatile uint8_t *p = memory;
  while (length-- != 0)
    {
      *p++ = 0;
    }
}

static uint32_t rotate_left(uint32_t value, unsigned int count)
{
  return (value << count) | (value >> (32u - count));
}

static void quarter_round(uint32_t state[16], unsigned int a,
                          unsigned int b, unsigned int c, unsigned int d)
{
  state[a] += state[b];
  state[d] ^= state[a];
  state[d] = rotate_left(state[d], 16);
  state[c] += state[d];
  state[b] ^= state[c];
  state[b] = rotate_left(state[b], 12);
  state[a] += state[b];
  state[d] ^= state[a];
  state[d] = rotate_left(state[d], 8);
  state[c] += state[d];
  state[b] ^= state[c];
  state[b] = rotate_left(state[b], 7);
}

static void rounds(uint32_t state[16])
{
  for (unsigned int i = 0; i < 10; i++)
    {
      quarter_round(state, 0, 4, 8, 12);
      quarter_round(state, 1, 5, 9, 13);
      quarter_round(state, 2, 6, 10, 14);
      quarter_round(state, 3, 7, 11, 15);
      quarter_round(state, 0, 5, 10, 15);
      quarter_round(state, 1, 6, 11, 12);
      quarter_round(state, 2, 7, 8, 13);
      quarter_round(state, 3, 4, 9, 14);
    }
}

static void block_words(const uint32_t key[8], uint32_t counter,
                        const uint32_t nonce[3], uint32_t out[16])
{
  uint32_t initial[16];
  uint32_t working[16];
  for (unsigned int i = 0; i < 4; i++)
    {
      initial[i] = g_constants[i];
    }
  for (unsigned int i = 0; i < 8; i++)
    {
      initial[4 + i] = key[i];
    }
  initial[12] = counter;
  initial[13] = nonce[0];
  initial[14] = nonce[1];
  initial[15] = nonce[2];
  memcpy(working, initial, sizeof(working));
  rounds(working);
  for (unsigned int i = 0; i < 16; i++)
    {
      out[i] = working[i] + initial[i];
    }
  secure_zero(initial, sizeof(initial));
  secure_zero(working, sizeof(working));
}

void sinxos_chacha20_block(const uint8_t key[32], uint32_t counter,
                           const uint8_t nonce[12], uint8_t out[64])
{
  uint32_t words[8];
  uint32_t nonce_words[3];
  uint32_t result[16];
  if (key == NULL || nonce == NULL || out == NULL)
    {
      return;
    }
  for (unsigned int i = 0; i < 8; i++)
    {
      words[i] = load32(key + i * 4u);
    }
  for (unsigned int i = 0; i < 3; i++)
    {
      nonce_words[i] = load32(nonce + i * 4u);
    }
  block_words(words, counter, nonce_words, result);
  for (unsigned int i = 0; i < 16; i++)
    {
      store32(out + i * 4u, result[i]);
    }
  secure_zero(words, sizeof(words));
  secure_zero(nonce_words, sizeof(nonce_words));
  secure_zero(result, sizeof(result));
}

void sinxos_hchacha20(const uint8_t key[32], const uint8_t input[16],
                      uint8_t out[32])
{
  uint32_t state[16];
  uint32_t output[8];
  if (key == NULL || input == NULL || out == NULL)
    {
      return;
    }
  for (unsigned int i = 0; i < 4; i++)
    {
      state[i] = g_constants[i];
    }
  for (unsigned int i = 0; i < 8; i++)
    {
      state[4 + i] = load32(key + i * 4u);
    }
  for (unsigned int i = 0; i < 4; i++)
    {
      state[12 + i] = load32(input + i * 4u);
    }
  rounds(state);
  output[0] = state[0];
  output[1] = state[1];
  output[2] = state[2];
  output[3] = state[3];
  output[4] = state[12];
  output[5] = state[13];
  output[6] = state[14];
  output[7] = state[15];
  for (unsigned int i = 0; i < 8; i++)
    {
      store32(out + i * 4u, output[i]);
    }
  secure_zero(state, sizeof(state));
  secure_zero(output, sizeof(output));
}

int sinxos_chacha20_rng_initialize(struct sinxos_chacha20_rng_s *state,
                                   const uint8_t seed[64])
{
  uint8_t first[32];
  uint8_t final[32];
  uint8_t nonzero = 0;
  if (state == NULL || seed == NULL)
    {
      return -EINVAL;
    }
  if (state->ready)
    {
      return -EBUSY;
    }
  for (unsigned int i = 0; i < 64; i++)
    {
      nonzero |= seed[i];
    }
  if (nonzero == 0)
    {
      return -EINVAL;
    }

  sinxos_hchacha20(seed, seed + 32, first);
  sinxos_hchacha20(first, seed + 48, final);
  for (unsigned int i = 0; i < 8; i++)
    {
      state->key[i] = load32(final + i * 4u);
    }
  state->ready = true;
  secure_zero(first, sizeof(first));
  secure_zero(final, sizeof(final));
  return 0;
}

int sinxos_chacha20_rng_generate(struct sinxos_chacha20_rng_s *state,
                                 void *bytes, size_t nbytes)
{
  uint8_t block[CHACHA_BLOCK_SIZE];
  uint32_t nonce[3] = { 0, 0, 0 };
  uint32_t words[16];
  uint8_t *out = bytes;
  if (state == NULL || (nbytes != 0 && bytes == NULL))
    {
      return -EINVAL;
    }
  if (!state->ready)
    {
      return -ENODEV;
    }

  while (nbytes != 0)
    {
      size_t take = nbytes < (size_t)CHACHA_OUTPUT_SIZE ? nbytes :
                    (size_t)CHACHA_OUTPUT_SIZE;
      block_words(state->key, 0, nonce, words);
      for (unsigned int i = 0; i < 8; i++)
        {
          store32(block + i * 4u, words[8 + i]);
          state->key[i] = words[i];
        }
      memcpy(out, block, take);
      out += take;
      nbytes -= take;
      secure_zero(block, sizeof(block));
      secure_zero(words, sizeof(words));
    }
  secure_zero(nonce, sizeof(nonce));
  return 0;
}

void sinxos_chacha20_rng_clear(struct sinxos_chacha20_rng_s *state)
{
  if (state != NULL)
    {
      secure_zero(state, sizeof(*state));
    }
}
