/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/random/chacha20_rng.h"

static void hex(uint8_t *out, const char *text, size_t length)
{
  for (size_t i = 0; i < length; i++)
    {
      unsigned int value;
      assert(sscanf(text + i * 2u, "%2x", &value) == 1);
      out[i] = (uint8_t)value;
    }
}

int main(void)
{
  static const uint8_t expected_block[64] =
    {
      0x10,0xf1,0xe7,0xe4,0xd1,0x3b,0x59,0x15,
      0x50,0x0f,0xdd,0x1f,0xa3,0x20,0x71,0xc4,
      0xc7,0xd1,0xf4,0xc7,0x33,0xc0,0x68,0x03,
      0x04,0x22,0xaa,0x9a,0xc3,0xd4,0x6c,0x4e,
      0xd2,0x82,0x64,0x46,0x07,0x9f,0xaa,0x09,
      0x14,0xc2,0xd7,0x05,0xd9,0x8b,0x02,0xa2,
      0xb5,0x12,0x9c,0xd1,0xde,0x16,0x4e,0xb9,
      0xcb,0xd0,0x83,0xe8,0xa2,0x50,0x3c,0x4e
    };
  static const uint8_t expected_hchacha[32] =
    {
      0x82,0x41,0x3b,0x42,0x27,0xb2,0x7b,0xfe,
      0xd3,0x0e,0x42,0x50,0x8a,0x87,0x7d,0x73,
      0xa0,0xf9,0xe4,0xd5,0x8a,0x74,0xa8,0x53,
      0xc1,0x2e,0xc4,0x13,0x26,0xd3,0xec,0xdc
    };
  uint8_t key[32];
  uint8_t nonce[12];
  uint8_t input[16];
  uint8_t block[64];
  uint8_t hchacha[32];
  uint8_t seed[64];
  uint8_t expected[96];
  uint8_t output[96];
  uint8_t chunks[96];
  uint8_t partial[32];
  struct sinxos_chacha20_rng_s state;
  struct sinxos_chacha20_rng_s zeroed;
  memset(&state, 0, sizeof(state));
  memset(&zeroed, 0, sizeof(zeroed));

  for (unsigned int i = 0; i < sizeof(key); i++)
    {
      key[i] = (uint8_t)i;
    }
  hex(nonce, "000000090000004a00000000", sizeof(nonce));
  hex(input, "000000090000004a0000000031415927", sizeof(input));
  sinxos_chacha20_block(key, 1, nonce, block);
  assert(memcmp(block, expected_block, sizeof(block)) == 0);
  sinxos_hchacha20(key, input, hchacha);
  assert(memcmp(hchacha, expected_hchacha, sizeof(hchacha)) == 0);
  memset(block, 0xaa, sizeof(block));
  sinxos_chacha20_block(NULL, 0, nonce, block);
  assert(block[0] == 0xaa && block[63] == 0xaa);
  memset(hchacha, 0x55, sizeof(hchacha));
  sinxos_hchacha20(NULL, input, hchacha);
  assert(hchacha[0] == 0x55 && hchacha[31] == 0x55);

  for (unsigned int i = 0; i < sizeof(seed); i++)
    {
      seed[i] = (uint8_t)i;
    }
  hex(expected,
      "8b99b2288a17ef0b96ac43fa852ef011da3c170d0fdf4cba1fc7e6977e3af85c"
      "233413fd7498c992ec21b2a12ec1cdd72df34906cecfed9d4778730b53cf2d7a"
      "e65e49a212500d7f5bc0b9937a9e51712c9deb39b2ec9b62e6ac0477c6daf0ad",
      sizeof(expected));

  assert(sinxos_chacha20_rng_initialize(NULL, seed) == -EINVAL);
  assert(sinxos_chacha20_rng_initialize(&state, NULL) == -EINVAL);
  memset(seed, 0, sizeof(seed));
  assert(sinxos_chacha20_rng_initialize(&state, seed) == -EINVAL);
  assert(memcmp(&state, &zeroed, sizeof(state)) == 0);
  for (unsigned int i = 0; i < sizeof(seed); i++)
    {
      seed[i] = (uint8_t)i;
    }
  assert(sinxos_chacha20_rng_initialize(&state, seed) == 0 && state.ready);
  assert(sinxos_chacha20_rng_initialize(&state, seed) == -EBUSY);

  memset(output, 0xaa, sizeof(output));
  assert(sinxos_chacha20_rng_generate(NULL, output, sizeof(output)) == -EINVAL);
  assert(sinxos_chacha20_rng_generate(&zeroed, output, 1) == -ENODEV);
  assert(sinxos_chacha20_rng_generate(&state, NULL, 1) == -EINVAL);
  assert(sinxos_chacha20_rng_generate(&state, NULL, 0) == 0);
  assert(output[0] == 0xaa);
  assert(sinxos_chacha20_rng_generate(&state, output, sizeof(output)) == 0);
  assert(memcmp(output, expected, sizeof(expected)) == 0);
  assert(state.key[0] == 0xad415472u && state.key[7] == 0xa293f9c1u);
  sinxos_chacha20_rng_clear(&state);
  assert(memcmp(&state, &zeroed, sizeof(state)) == 0);
  assert(sinxos_chacha20_rng_generate(&state, output, 1) == -ENODEV);

  for (unsigned int i = 0; i < sizeof(seed); i++)
    {
      seed[i] = (uint8_t)i;
    }
  assert(sinxos_chacha20_rng_initialize(&state, seed) == 0);
  assert(sinxos_chacha20_rng_generate(&state, chunks, 32) == 0);
  assert(sinxos_chacha20_rng_generate(&state, chunks + 32, 32) == 0);
  assert(sinxos_chacha20_rng_generate(&state, chunks + 64, 32) == 0);
  assert(memcmp(chunks, expected, sizeof(expected)) == 0);
  sinxos_chacha20_rng_clear(&state);

  assert(sinxos_chacha20_rng_initialize(&state, seed) == 0);
  memset(partial, 0xaa, sizeof(partial));
  assert(sinxos_chacha20_rng_generate(&state, partial, 15) == 0);
  assert(memcmp(partial, expected, 15) == 0 && partial[15] == 0xaa);
  assert(sinxos_chacha20_rng_generate(&state, partial, 32) == 0);
  assert(memcmp(partial, expected + 32, 32) == 0);
  sinxos_chacha20_rng_clear(&state);

  seed[0] ^= 1;
  assert(sinxos_chacha20_rng_initialize(&state, seed) == 0);
  assert(sinxos_chacha20_rng_generate(&state, output, sizeof(output)) == 0);
  assert(memcmp(output, expected, sizeof(expected)) != 0);
  sinxos_chacha20_rng_clear(NULL);
  sinxos_chacha20_rng_clear(&state);

  puts("ChaCha20 RNG core tests passed.");
  return 0;
}
