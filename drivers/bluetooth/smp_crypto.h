/****************************************************************************
 * drivers/bluetooth/smp_crypto.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define HCI_SMP_AES_BLOCK_SIZE 16u
#define HCI_SMP_AES_KEY_SIZE 16u
#define HCI_SMP_P256_PUBLIC_SIZE 64u
#define HCI_SMP_P256_COORDINATE_SIZE 32u

struct hci_smp_address_s
{
  uint8_t type; /* Public/random and identity variants are caller validated. */
  uint8_t address[6]; /* Wire order, least-significant displayed byte first. */
};

/* Raw FIPS-197 AES-128 encryption over one 16-byte block. Inputs and output
 * are ordinary byte strings; aliases are accepted and output changes only on
 * success. The _le form treats key, plaintext and ciphertext as 128-bit
 * little-endian SMP numeric values (reversing all three byte strings). */
int hci_smp_aes128(const uint8_t key[HCI_SMP_AES_KEY_SIZE],
                   const uint8_t input[HCI_SMP_AES_BLOCK_SIZE],
                   uint8_t output[HCI_SMP_AES_BLOCK_SIZE]);
int hci_smp_aes128_le(const uint8_t key[HCI_SMP_AES_KEY_SIZE],
                      const uint8_t input[HCI_SMP_AES_BLOCK_SIZE],
                      uint8_t output[HCI_SMP_AES_BLOCK_SIZE]);

/* RFC 4493 AES-CMAC and the Bluetooth Core cryptographic toolbox. SMP numeric
 * inputs use the byte order defined by Core Vol 3 Part H: 128/256-bit values
 * are little-endian byte strings and addresses are public/random type plus
 * six wire-order bytes. All outputs are written atomically, may alias inputs,
 * and internal key schedules are erased after use. */
int hci_smp_aes_cmac(const uint8_t key[HCI_SMP_AES_KEY_SIZE],
                     const uint8_t *input, size_t input_length,
                     uint8_t output[HCI_SMP_AES_BLOCK_SIZE]);
int hci_smp_f4(const uint8_t u[HCI_SMP_P256_COORDINATE_SIZE],
               const uint8_t v[HCI_SMP_P256_COORDINATE_SIZE],
               const uint8_t x[HCI_SMP_AES_BLOCK_SIZE], uint8_t z,
               uint8_t result[HCI_SMP_AES_BLOCK_SIZE]);
int hci_smp_f5(const uint8_t w[32],
               const uint8_t n1[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t n2[HCI_SMP_AES_BLOCK_SIZE],
               const struct hci_smp_address_s *a1,
               const struct hci_smp_address_s *a2,
               uint8_t mac_key[HCI_SMP_AES_BLOCK_SIZE],
               uint8_t ltk[HCI_SMP_AES_BLOCK_SIZE]);
int hci_smp_f6(const uint8_t w[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t n1[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t n2[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t r[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t io_capability[3],
               const struct hci_smp_address_s *a1,
               const struct hci_smp_address_s *a2,
               uint8_t check[HCI_SMP_AES_BLOCK_SIZE]);
int hci_smp_g2(const uint8_t u[HCI_SMP_P256_COORDINATE_SIZE],
               const uint8_t v[HCI_SMP_P256_COORDINATE_SIZE],
               const uint8_t x[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t y[HCI_SMP_AES_BLOCK_SIZE],
               uint32_t *passkey);
int hci_smp_h6(const uint8_t w[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t key_id[4],
               uint8_t result[HCI_SMP_AES_BLOCK_SIZE]);
int hci_smp_h7(const uint8_t salt[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t w[HCI_SMP_AES_BLOCK_SIZE],
               uint8_t result[HCI_SMP_AES_BLOCK_SIZE]);
int hci_smp_h8(const uint8_t k[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t s[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t key_id[4],
               uint8_t result[HCI_SMP_AES_BLOCK_SIZE]);
