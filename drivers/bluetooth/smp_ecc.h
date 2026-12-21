/****************************************************************************
 * drivers/bluetooth/smp_ecc.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "smp_crypto.h"

/* Fill output with length cryptographically secure random bytes. Return zero
 * on success or a negative errno on failure. */
typedef int (*hci_smp_p256_rng_fn)(void *argument, uint8_t *output,
                                   size_t length);

/* NIST P-256 operands use standard big-endian encoding. A public key is 64
 * bytes X || Y without the 0x04 prefix; private/scalar and shared-secret x
 * coordinates are 32 bytes. Byte reversal for SMP wire values belongs to the
 * pairing layer. Calls using rng must be serialized because TinyCrypt keeps
 * the temporary RNG callback binding in process-global state for one call. */
int hci_smp_p256_generate(uint8_t public_key[HCI_SMP_P256_PUBLIC_SIZE],
                          uint8_t private_key[HCI_SMP_P256_COORDINATE_SIZE],
                          hci_smp_p256_rng_fn rng, void *rng_argument);
int hci_smp_p256_public_from_private(
  const uint8_t private_key[HCI_SMP_P256_COORDINATE_SIZE],
  uint8_t public_key[HCI_SMP_P256_PUBLIC_SIZE]);
int hci_smp_p256_validate_public(
  const uint8_t public_key[HCI_SMP_P256_PUBLIC_SIZE]);
int hci_smp_p256_shared_secret(
  const uint8_t peer_public[HCI_SMP_P256_PUBLIC_SIZE],
  const uint8_t private_key[HCI_SMP_P256_COORDINATE_SIZE],
  hci_smp_p256_rng_fn rng, void *rng_argument,
  uint8_t secret[HCI_SMP_P256_COORDINATE_SIZE]);
