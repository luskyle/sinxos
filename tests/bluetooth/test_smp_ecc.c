/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/smp_ecc.h"
#include "drivers/bluetooth/tinycrypt/tc_ecc.h"

struct rng_s
{
  uint64_t state;
  unsigned int calls;
  int failure;
  bool recurse;
};

static int random_bytes(void *argument, uint8_t *output, size_t length)
{
  struct rng_s *rng = argument;
  rng->calls++;
  if (rng->recurse)
    {
      uint8_t public_key[64];
      uint8_t private_key[32];
      assert(hci_smp_p256_generate(public_key, private_key, random_bytes,
                                   rng) == -EBUSY);
      rng->recurse = false;
    }
  if (rng->failure != 0)
    {
      return rng->failure;
    }
  for (size_t i = 0; i < length; i++)
    {
      rng->state ^= rng->state << 13;
      rng->state ^= rng->state >> 7;
      rng->state ^= rng->state << 17;
      output[i] = (uint8_t)(rng->state >> 24);
    }
  return 0;
}

static const uint8_t private_a[32] =
  {0xc9, 0xaf, 0xa9, 0xd8, 0x45, 0xba, 0x75, 0x16,
   0x6b, 0x5c, 0x21, 0x57, 0x67, 0xb1, 0xd6, 0x93,
   0x4e, 0x50, 0xc3, 0xdb, 0x36, 0xe8, 0x9b, 0x12,
   0x7b, 0x8a, 0x62, 0x2b, 0x12, 0x0f, 0x67, 0x21};
static const uint8_t public_a[64] =
  {0x60, 0xfe, 0xd4, 0xba, 0x25, 0x5a, 0x9d, 0x31,
   0xc9, 0x61, 0xeb, 0x74, 0xc6, 0x35, 0x6d, 0x68,
   0xc0, 0x49, 0xb8, 0x92, 0x3b, 0x61, 0xfa, 0x6c,
   0xe6, 0x69, 0x62, 0x2e, 0x60, 0xf2, 0x9f, 0xb6,
   0x79, 0x03, 0xfe, 0x10, 0x08, 0xb8, 0xbc, 0x99,
   0xa4, 0x1a, 0xe9, 0xe9, 0x56, 0x28, 0xbc, 0x64,
   0xf2, 0xf1, 0xb2, 0x0c, 0x2d, 0x7e, 0x9f, 0x51,
   0x77, 0xa3, 0xc2, 0x94, 0xd4, 0x46, 0x22, 0x99};
static const uint8_t private_b[32] =
  {0x8d, 0x4a, 0x62, 0x53, 0x18, 0x8c, 0xfb, 0x1c,
   0x8f, 0xb6, 0x43, 0x98, 0x90, 0x33, 0x55, 0x09,
   0xa6, 0x25, 0xea, 0xa3, 0xca, 0x45, 0xe5, 0xb8,
   0xe2, 0x5a, 0x05, 0x5d, 0xac, 0x30, 0x77, 0xed};
static const uint8_t public_b[64] =
  {0x79, 0x86, 0x78, 0x00, 0x38, 0x70, 0x6b, 0x9d,
   0x0c, 0x0a, 0x72, 0xd2, 0xda, 0x26, 0x4c, 0x0d,
   0x1a, 0x2e, 0x3f, 0x84, 0x89, 0xed, 0xd1, 0x1a,
   0x91, 0x89, 0xc9, 0x1d, 0x0e, 0x68, 0x07, 0x1c,
   0xc1, 0xd9, 0xdc, 0x74, 0x3f, 0xe8, 0x77, 0xf4,
   0xb5, 0x53, 0x07, 0x78, 0xbf, 0xa4, 0x12, 0x3d,
   0x82, 0x41, 0x3f, 0x7e, 0x1e, 0xf7, 0xbe, 0x0c,
   0xe8, 0x96, 0x4d, 0x3b, 0xe4, 0x1e, 0x56, 0x9a};
static const uint8_t shared_secret[32] =
  {0x99, 0xb7, 0x76, 0x6d, 0x82, 0x5d, 0xb2, 0x61,
   0xf5, 0xad, 0x4d, 0x8e, 0x9d, 0x0e, 0xf0, 0xac,
   0xd7, 0x32, 0x1d, 0xa8, 0xd9, 0xf8, 0x48, 0x81,
   0xe3, 0xc0, 0x72, 0x23, 0x36, 0xab, 0xb7, 0xae};
static const uint8_t generator[64] =
  {0x6b, 0x17, 0xd1, 0xf2, 0xe1, 0x2c, 0x42, 0x47,
   0xf8, 0xbc, 0xe6, 0xe5, 0x63, 0xa4, 0x40, 0xf2,
   0x77, 0x03, 0x7d, 0x81, 0x2d, 0xeb, 0x33, 0xa0,
   0xf4, 0xa1, 0x39, 0x45, 0xd8, 0x98, 0xc2, 0x96,
   0x4f, 0xe3, 0x42, 0xe2, 0xfe, 0x1a, 0x7f, 0x9b,
   0x8e, 0xe7, 0xeb, 0x4a, 0x7c, 0x0f, 0x9e, 0x16,
   0x2b, 0xce, 0x33, 0x57, 0x6b, 0x31, 0x5e, 0xce,
   0xcb, 0xb6, 0x40, 0x68, 0x37, 0xbf, 0x51, 0xf5};

static void public_key_vectors(void)
{
  uint8_t public_key[64];
  assert(!hci_smp_p256_public_from_private(private_a, public_key));
  assert(!memcmp(public_key, public_a, sizeof(public_key)));
  assert(!hci_smp_p256_validate_public(public_key));
  assert(!hci_smp_p256_public_from_private(private_b, public_key));
  assert(!memcmp(public_key, public_b, sizeof(public_key)));
  assert(!hci_smp_p256_validate_public(public_key));
  uint8_t one[32];
  memset(one, 0, sizeof(one));
  one[31] = 1;
  assert(!hci_smp_p256_public_from_private(one, public_key));
  assert(!memcmp(public_key, generator, sizeof(public_key)));
  assert(!hci_smp_p256_validate_public(generator));
  uint8_t high_one[32] = {1};
  high_one[31] = 1;
  uint8_t high_public[64];
  assert(!hci_smp_p256_public_from_private(high_one, high_public));
  assert(hci_smp_p256_validate_public(high_public) == 0 &&
         memcmp(high_public, generator, sizeof(high_public)) != 0);
  assert(hci_smp_p256_validate_public(NULL) == -EINVAL);
}

static void ecdh_vectors_and_aliases(void)
{
  struct rng_s rng = {0x123456789abcdef0u, 0, 0, false};
  uint8_t secret[32];
  assert(!hci_smp_p256_shared_secret(public_b, private_a, random_bytes, &rng,
                                     secret));
  assert(!memcmp(secret, shared_secret, sizeof(secret)) && rng.calls >= 1 &&
         tc_uecc_get_rng() == NULL);
  unsigned int calls = rng.calls;
  assert(!hci_smp_p256_shared_secret(public_a, private_b, random_bytes, &rng,
                                     secret));
  assert(!memcmp(secret, shared_secret, sizeof(secret)) &&
         rng.calls > calls);

  uint8_t alias[32];
  memcpy(alias, private_a, sizeof(alias));
  assert(!hci_smp_p256_shared_secret(public_b, alias, random_bytes, &rng,
                                     alias));
  assert(!memcmp(alias, shared_secret, sizeof(alias)));

  assert(!hci_smp_p256_shared_secret(generator, private_b, random_bytes, &rng,
                                     secret));
  assert(!memcmp(secret, public_b, sizeof(secret)));
  uint8_t one[32];
  memset(one, 0, sizeof(one));
  one[31] = 1;
  assert(!hci_smp_p256_shared_secret(public_b, one, random_bytes, &rng,
                                     secret));
  assert(!memcmp(secret, public_b, sizeof(secret)));

  uint8_t overlap[64];
  memcpy(overlap, private_a, sizeof(private_a));
  assert(!hci_smp_p256_public_from_private(overlap, overlap));
  assert(!memcmp(overlap, public_a, sizeof(public_a)));
}

static void key_generation_and_rng_recovery(void)
{
  struct rng_s rng = {0xfedcba9876543210u, 0, 0, true};
  uint8_t public_key[64];
  uint8_t private_key[32];
  assert(!hci_smp_p256_generate(public_key, private_key, random_bytes, &rng));
  assert(rng.calls >= 1 && !hci_smp_p256_validate_public(public_key) &&
         tc_uecc_get_rng() == NULL);
  uint8_t derived[64];
  assert(!hci_smp_p256_public_from_private(private_key, derived));
  assert(!memcmp(public_key, derived, sizeof(public_key)));
  assert(!hci_smp_p256_shared_secret(public_key, private_key, random_bytes,
                                     &rng, derived));
  assert(derived[0] != 0 || derived[1] != 0 || derived[31] != 0);

  uint8_t saved_public[64];
  uint8_t saved_private[32];
  memset(saved_public, 0xa5, sizeof(saved_public));
  memset(saved_private, 0x5a, sizeof(saved_private));
  rng.failure = -EACCES;
  assert(hci_smp_p256_generate(saved_public, saved_private, random_bytes,
                               &rng) == -EACCES);
  assert(saved_public[0] == 0xa5 && saved_private[0] == 0x5a &&
         tc_uecc_get_rng() == NULL);
  uint8_t unchanged[32];
  memset(unchanged, 0x33, sizeof(unchanged));
  assert(hci_smp_p256_shared_secret(public_b, private_a, random_bytes, &rng,
                                    unchanged) == -EACCES);
  assert(unchanged[0] == 0x33 && unchanged[31] == 0x33 &&
         tc_uecc_get_rng() == NULL);
  rng.failure = 0;
  assert(!hci_smp_p256_generate(public_key, private_key, random_bytes, &rng));
  assert(!hci_smp_p256_shared_secret(public_b, private_a, random_bytes, &rng,
                                     unchanged));
  assert(!memcmp(unchanged, shared_secret, sizeof(unchanged)));
}

static void invalid_inputs_are_atomic(void)
{
  struct rng_s rng = {1, 0, 0, false};
  uint8_t public_key[64];
  uint8_t private_key[32];
  uint8_t secret[32];
  memset(public_key, 0xa5, sizeof(public_key));
  memset(private_key, 0x5a, sizeof(private_key));
  memset(secret, 0x33, sizeof(secret));
  assert(hci_smp_p256_generate(NULL, private_key, random_bytes, &rng) ==
         -EINVAL);
  assert(hci_smp_p256_generate(public_key, NULL, random_bytes, &rng) ==
         -EINVAL);
  assert(hci_smp_p256_generate(public_key, private_key, NULL, NULL) ==
         -EINVAL);
  assert(hci_smp_p256_generate(public_key, public_key, random_bytes, &rng) ==
         -EINVAL);
  uint8_t overlap[80];
  memset(overlap, 0xa5, sizeof(overlap));
  assert(hci_smp_p256_generate(overlap, overlap + 32, random_bytes, &rng) ==
         -EINVAL);
  assert(overlap[0] == 0xa5 && overlap[64] == 0xa5);
  assert(hci_smp_p256_public_from_private(NULL, public_key) == -EINVAL);
  assert(hci_smp_p256_public_from_private(private_key, NULL) == -EINVAL);
  memset(private_key, 0, sizeof(private_key));
  assert(hci_smp_p256_public_from_private(private_key, public_key) == -EINVAL);
  assert(public_key[0] == 0xa5 && public_key[63] == 0xa5);
  const uint8_t order[32] =
    {0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00,
     0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
     0xbc, 0xe6, 0xfa, 0xad, 0xa7, 0x17, 0x9e, 0x84,
     0xf3, 0xb9, 0xca, 0xc2, 0xfc, 0x63, 0x25, 0x51};
  assert(hci_smp_p256_public_from_private(order, public_key) == -EINVAL);
  uint8_t bad_public[64];
  memcpy(bad_public, public_b, sizeof(bad_public));
  bad_public[63] ^= 1;
  assert(hci_smp_p256_validate_public(bad_public) == -EINVAL);
  assert(hci_smp_p256_shared_secret(bad_public, private_a, random_bytes, &rng,
                                    secret) == -EINVAL);
  assert(secret[0] == 0x33 && secret[31] == 0x33 && rng.calls == 0);
  assert(hci_smp_p256_shared_secret(public_b, NULL, random_bytes, &rng,
                                    secret) == -EINVAL);
  assert(hci_smp_p256_shared_secret(public_b, private_a, NULL, NULL, secret) ==
         -EINVAL);
  assert(hci_smp_p256_shared_secret(public_b, private_a, random_bytes, &rng,
                                    NULL) == -EINVAL);
  assert(hci_smp_p256_shared_secret(public_b, private_key, random_bytes, &rng,
                                    secret) == -EINVAL);
  assert(hci_smp_p256_shared_secret(public_b, order, random_bytes, &rng,
                                    secret) == -EINVAL);
  uint8_t all_ones[32];
  memset(all_ones, 0xff, sizeof(all_ones));
  assert(hci_smp_p256_shared_secret(public_b, all_ones, random_bytes, &rng,
                                    secret) == -EINVAL);
  assert(rng.calls == 0);
  const uint8_t infinity[64] = {0};
  assert(hci_smp_p256_validate_public(infinity) == -EINVAL);
}

int main(void)
{
  public_key_vectors();
  ecdh_vectors_and_aliases();
  key_generation_and_rng_recovery();
  invalid_inputs_are_atomic();
  puts("SMP ECC tests passed.");
  return 0;
}
