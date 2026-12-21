/****************************************************************************
 * drivers/bluetooth/smp_ecc.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * NIST P-256 ECDH uses the pinned TinyCrypt implementation under
 * drivers/bluetooth/tinycrypt (BSD-2/3-Clause, Kenneth MacKay and Intel).
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stdbool.h"
#include "sinxos/string.h"
#include "smp_ecc.h"
#include "tinycrypt/tc_ecc.h"
#include "tinycrypt/tc_ecc_dh.h"
#include "tinycrypt/tc_constants.h"

static hci_smp_p256_rng_fn bound_rng;
static void *bound_rng_argument;
static int bound_rng_error;
static bool rng_bound;

static void secure_zero(void *buffer, size_t length)
{
  volatile uint8_t *bytes = buffer;
  while (length-- != 0)
    {
      *bytes++ = 0;
    }
}

static bool ranges_overlap(const void *first, size_t first_length,
                           const void *second, size_t second_length)
{
  uintptr_t first_start = (uintptr_t)first;
  uintptr_t second_start = (uintptr_t)second;
  return first_start < second_start + second_length &&
         second_start < first_start + first_length;
}

static int tinycrypt_rng(uint8_t *output, unsigned int length)
{
  int ret = bound_rng(bound_rng_argument, output, length);
  if (ret == 0)
    {
      return 1;
    }
  bound_rng_error = ret < 0 ? ret : -EIO;
  return 0;
}

static int bind_rng(hci_smp_p256_rng_fn rng, void *argument)
{
  if (rng == NULL)
    {
      return -EINVAL;
    }
  if (rng_bound)
    {
      return -EBUSY;
    }
  bound_rng = rng;
  bound_rng_argument = argument;
  bound_rng_error = 0;
  rng_bound = true;
  tc_uecc_set_rng(tinycrypt_rng);
  return 0;
}

static void release_rng(void)
{
  tc_uecc_set_rng(NULL);
  bound_rng = NULL;
  bound_rng_argument = NULL;
  bound_rng_error = 0;
  rng_bound = false;
}

static int rng_failure(void)
{
  return bound_rng_error != 0 ? bound_rng_error : -EIO;
}

static bool private_valid(const uint8_t private_key[32])
{
  static const uint8_t order[32] =
    {0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00,
     0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
     0xbc, 0xe6, 0xfa, 0xad, 0xa7, 0x17, 0x9e, 0x84,
     0xf3, 0xb9, 0xca, 0xc2, 0xfc, 0x63, 0x25, 0x51};
  bool nonzero = false;
  for (unsigned int i = 0; i < sizeof(order); i++)
    {
      nonzero |= private_key[i] != 0;
    }
  return nonzero && memcmp(private_key, order, sizeof(order)) < 0;
}

static bool private_is_one(const uint8_t private_key[32])
{
  uint8_t nonzero = 0;
  for (unsigned int i = 0; i < 31; i++)
    {
      nonzero |= private_key[i];
    }
  return nonzero == 0 && private_key[31] == 1;
}

int hci_smp_p256_generate(uint8_t public_key[HCI_SMP_P256_PUBLIC_SIZE],
                          uint8_t private_key[HCI_SMP_P256_COORDINATE_SIZE],
                          hci_smp_p256_rng_fn rng, void *rng_argument)
{
  if (public_key == NULL || private_key == NULL || rng == NULL ||
      ranges_overlap(public_key, HCI_SMP_P256_PUBLIC_SIZE, private_key,
                     HCI_SMP_P256_COORDINATE_SIZE))
    {
      return -EINVAL;
    }
  uint8_t public_local[HCI_SMP_P256_PUBLIC_SIZE];
  uint8_t private_local[HCI_SMP_P256_COORDINATE_SIZE];
  int ret = bind_rng(rng, rng_argument);
  if (ret < 0)
    {
      return ret;
    }
  if (tc_uecc_make_key(public_local, private_local,
                       tc_uecc_secp256r1()) != TC_CRYPTO_SUCCESS)
    {
      ret = rng_failure();
    }
  else
    {
      memcpy(public_key, public_local, sizeof(public_local));
      memcpy(private_key, private_local, sizeof(private_local));
    }
  release_rng();
  secure_zero(public_local, sizeof(public_local));
  secure_zero(private_local, sizeof(private_local));
  return ret;
}

int hci_smp_p256_public_from_private(
  const uint8_t private_key[HCI_SMP_P256_COORDINATE_SIZE],
  uint8_t public_key[HCI_SMP_P256_PUBLIC_SIZE])
{
  if (private_key == NULL || public_key == NULL ||
      !private_valid(private_key))
    {
      return -EINVAL;
    }
  if (private_is_one(private_key))
    {
      tc_uecc_Curve curve = tc_uecc_secp256r1();
      tc_uecc_vli_nativeToBytes(public_key, curve->num_bytes, curve->G);
      tc_uecc_vli_nativeToBytes(public_key + curve->num_bytes,
                                curve->num_bytes, curve->G + curve->num_words);
      return 0;
    }
  uint8_t public_local[HCI_SMP_P256_PUBLIC_SIZE];
  int ret = tc_uecc_compute_public_key(private_key, public_local,
                                      tc_uecc_secp256r1()) ==
            TC_CRYPTO_SUCCESS ? 0 : -EIO;
  if (ret == 0)
    {
      memcpy(public_key, public_local, sizeof(public_local));
    }
  secure_zero(public_local, sizeof(public_local));
  return ret;
}

int hci_smp_p256_validate_public(
  const uint8_t public_key[HCI_SMP_P256_PUBLIC_SIZE])
{
  if (public_key == NULL)
    {
      return -EINVAL;
    }
  return tc_uecc_valid_public_key(public_key, tc_uecc_secp256r1()) == 0 ?
    0 : -EINVAL;
}

int hci_smp_p256_shared_secret(
  const uint8_t peer_public[HCI_SMP_P256_PUBLIC_SIZE],
  const uint8_t private_key[HCI_SMP_P256_COORDINATE_SIZE],
  hci_smp_p256_rng_fn rng, void *rng_argument,
  uint8_t secret[HCI_SMP_P256_COORDINATE_SIZE])
{
  if (peer_public == NULL || private_key == NULL || rng == NULL ||
      secret == NULL || !private_valid(private_key) ||
      hci_smp_p256_validate_public(peer_public) < 0)
    {
      return -EINVAL;
    }
  if (private_is_one(private_key))
    {
      memcpy(secret, peer_public, HCI_SMP_P256_COORDINATE_SIZE);
      return 0;
    }
  uint8_t secret_local[HCI_SMP_P256_COORDINATE_SIZE];
  int ret = bind_rng(rng, rng_argument);
  if (ret < 0)
    {
      return ret;
    }
  if (tc_uecc_shared_secret(peer_public, private_key, secret_local,
                            tc_uecc_secp256r1()) != TC_CRYPTO_SUCCESS)
    {
      ret = rng_failure();
    }
  else
    {
      memcpy(secret, secret_local, sizeof(secret_local));
    }
  release_rng();
  secure_zero(secret_local, sizeof(secret_local));
  return ret;
}
