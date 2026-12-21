/****************************************************************************
 * drivers/bluetooth/smp_crypto.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Bluetooth toolbox byte-order adaptation follows Zephyr v3.7.0
 * subsys/bluetooth/crypto/bt_crypto.c (Apache-2.0, Nordic Semiconductor).
 * AES-128 encryption and CMAC come from the pinned TinyCrypt files under
 * drivers/bluetooth/tinycrypt (BSD-3-Clause, Intel Corporation).
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "smp_crypto.h"
#include "tinycrypt/tc_aes.h"
#include "tinycrypt/tc_cmac_mode.h"
#include "tinycrypt/tc_constants.h"

static void secure_zero(void *buffer, size_t length)
{
  volatile uint8_t *bytes = buffer;
  while (length-- != 0)
    {
      *bytes++ = 0;
    }
}

static void reverse_bytes(uint8_t *output, const uint8_t *input,
                          size_t length)
{
  for (size_t i = 0; i < length; i++)
    {
      output[i] = input[length - 1u - i];
    }
}

static int aes_encrypt(const uint8_t key[HCI_SMP_AES_KEY_SIZE],
                       const uint8_t input[HCI_SMP_AES_BLOCK_SIZE],
                       uint8_t output[HCI_SMP_AES_BLOCK_SIZE])
{
  struct tc_aes_key_sched_struct schedule;
  uint8_t encrypted[HCI_SMP_AES_BLOCK_SIZE];
  int ret = tc_aes128_set_encrypt_key(&schedule, key) == TC_CRYPTO_SUCCESS &&
            tc_aes_encrypt(encrypted, input, &schedule) == TC_CRYPTO_SUCCESS ?
            0 : -EIO;
  if (ret == 0)
    {
      memcpy(output, encrypted, sizeof(encrypted));
    }
  secure_zero(encrypted, sizeof(encrypted));
  secure_zero(&schedule, sizeof(schedule));
  return ret;
}

int hci_smp_aes128(const uint8_t key[HCI_SMP_AES_KEY_SIZE],
                   const uint8_t input[HCI_SMP_AES_BLOCK_SIZE],
                   uint8_t output[HCI_SMP_AES_BLOCK_SIZE])
{
  if (key == NULL || input == NULL || output == NULL)
    {
      return -EINVAL;
    }
  return aes_encrypt(key, input, output);
}

int hci_smp_aes128_le(const uint8_t key[HCI_SMP_AES_KEY_SIZE],
                      const uint8_t input[HCI_SMP_AES_BLOCK_SIZE],
                      uint8_t output[HCI_SMP_AES_BLOCK_SIZE])
{
  if (key == NULL || input == NULL || output == NULL)
    {
      return -EINVAL;
    }
  uint8_t key_be[HCI_SMP_AES_KEY_SIZE];
  uint8_t input_be[HCI_SMP_AES_BLOCK_SIZE];
  uint8_t output_be[HCI_SMP_AES_BLOCK_SIZE];
  reverse_bytes(key_be, key, sizeof(key_be));
  reverse_bytes(input_be, input, sizeof(input_be));
  int ret = aes_encrypt(key_be, input_be, output_be);
  if (ret == 0)
    {
      reverse_bytes(output, output_be, sizeof(output_be));
    }
  secure_zero(key_be, sizeof(key_be));
  secure_zero(input_be, sizeof(input_be));
  secure_zero(output_be, sizeof(output_be));
  return ret;
}

int hci_smp_aes_cmac(const uint8_t key[HCI_SMP_AES_KEY_SIZE],
                     const uint8_t *input, size_t input_length,
                     uint8_t output[HCI_SMP_AES_BLOCK_SIZE])
{
  if (key == NULL || output == NULL ||
      (input_length != 0 && input == NULL))
    {
      return -EINVAL;
    }
  struct tc_aes_key_sched_struct schedule;
  struct tc_cmac_struct state;
  uint8_t tag[HCI_SMP_AES_BLOCK_SIZE];
  int ret = -EIO;
  if (tc_cmac_setup(&state, key, &schedule) == TC_CRYPTO_SUCCESS &&
      (input_length == 0 ||
       tc_cmac_update(&state, input, input_length) == TC_CRYPTO_SUCCESS) &&
      tc_cmac_final(tag, &state) == TC_CRYPTO_SUCCESS)
    {
      memcpy(output, tag, sizeof(tag));
      ret = 0;
    }
  else
    {
      (void)tc_cmac_erase(&state);
    }
  secure_zero(&schedule, sizeof(schedule));
  secure_zero(tag, sizeof(tag));
  return ret;
}

int hci_smp_f4(const uint8_t u[HCI_SMP_P256_COORDINATE_SIZE],
               const uint8_t v[HCI_SMP_P256_COORDINATE_SIZE],
               const uint8_t x[HCI_SMP_AES_BLOCK_SIZE], uint8_t z,
               uint8_t result[HCI_SMP_AES_BLOCK_SIZE])
{
  if (u == NULL || v == NULL || x == NULL || result == NULL)
    {
      return -EINVAL;
    }
  uint8_t key[HCI_SMP_AES_KEY_SIZE];
  uint8_t message[HCI_SMP_P256_COORDINATE_SIZE * 2u + 1u];
  uint8_t mac[HCI_SMP_AES_BLOCK_SIZE];
  reverse_bytes(key, x, sizeof(key));
  reverse_bytes(message, u, HCI_SMP_P256_COORDINATE_SIZE);
  reverse_bytes(message + HCI_SMP_P256_COORDINATE_SIZE, v,
                HCI_SMP_P256_COORDINATE_SIZE);
  message[HCI_SMP_P256_COORDINATE_SIZE * 2u] = z;
  int ret = hci_smp_aes_cmac(key, message, sizeof(message), mac);
  if (ret == 0)
    {
      reverse_bytes(result, mac, sizeof(mac));
    }
  secure_zero(key, sizeof(key));
  secure_zero(message, sizeof(message));
  secure_zero(mac, sizeof(mac));
  return ret;
}

static void address_to_be(uint8_t output[7],
                          const struct hci_smp_address_s *address)
{
  output[0] = address->type;
  reverse_bytes(output + 1, address->address, sizeof(address->address));
}

int hci_smp_f5(const uint8_t w[32],
               const uint8_t n1[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t n2[HCI_SMP_AES_BLOCK_SIZE],
               const struct hci_smp_address_s *a1,
               const struct hci_smp_address_s *a2,
               uint8_t mac_key[HCI_SMP_AES_BLOCK_SIZE],
               uint8_t ltk[HCI_SMP_AES_BLOCK_SIZE])
{
  static const uint8_t salt[HCI_SMP_AES_KEY_SIZE] =
    {0x6c, 0x88, 0x83, 0x91, 0xaa, 0xf5, 0xa5, 0x38,
     0x60, 0x37, 0x0b, 0xdb, 0x5a, 0x60, 0x83, 0xbe};
  if (w == NULL || n1 == NULL || n2 == NULL || a1 == NULL || a2 == NULL ||
      mac_key == NULL || ltk == NULL || mac_key == ltk)
    {
      return -EINVAL;
    }
  uint8_t w_be[32];
  uint8_t t[HCI_SMP_AES_BLOCK_SIZE];
  uint8_t message[53] =
    {0x00, 0x62, 0x74, 0x6c, 0x65};
  uint8_t mac[HCI_SMP_AES_BLOCK_SIZE];
  uint8_t result_ltk[HCI_SMP_AES_BLOCK_SIZE];
  reverse_bytes(w_be, w, sizeof(w_be));
  int ret = hci_smp_aes_cmac(salt, w_be, sizeof(w_be), t);
  if (ret == 0)
    {
      reverse_bytes(message + 5, n1, HCI_SMP_AES_BLOCK_SIZE);
      reverse_bytes(message + 21, n2, HCI_SMP_AES_BLOCK_SIZE);
      address_to_be(message + 37, a1);
      address_to_be(message + 44, a2);
      message[51] = 0x01;
      message[52] = 0x00;
      ret = hci_smp_aes_cmac(t, message, sizeof(message), mac);
    }
  if (ret == 0)
    {
      reverse_bytes(mac_key, mac, HCI_SMP_AES_BLOCK_SIZE);
      message[0] = 0x01;
      ret = hci_smp_aes_cmac(t, message, sizeof(message), result_ltk);
    }
  if (ret == 0)
    {
      reverse_bytes(ltk, result_ltk, HCI_SMP_AES_BLOCK_SIZE);
    }
  secure_zero(w_be, sizeof(w_be));
  secure_zero(t, sizeof(t));
  secure_zero(message, sizeof(message));
  secure_zero(mac, sizeof(mac));
  secure_zero(result_ltk, sizeof(result_ltk));
  return ret;
}

int hci_smp_f6(const uint8_t w[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t n1[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t n2[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t r[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t io_capability[3],
               const struct hci_smp_address_s *a1,
               const struct hci_smp_address_s *a2,
               uint8_t check[HCI_SMP_AES_BLOCK_SIZE])
{
  if (w == NULL || n1 == NULL || n2 == NULL || r == NULL ||
      io_capability == NULL || a1 == NULL || a2 == NULL || check == NULL)
    {
      return -EINVAL;
    }
  uint8_t key[HCI_SMP_AES_KEY_SIZE];
  uint8_t message[65];
  uint8_t mac[HCI_SMP_AES_BLOCK_SIZE];
  reverse_bytes(key, w, sizeof(key));
  reverse_bytes(message, n1, HCI_SMP_AES_BLOCK_SIZE);
  reverse_bytes(message + 16, n2, HCI_SMP_AES_BLOCK_SIZE);
  reverse_bytes(message + 32, r, HCI_SMP_AES_BLOCK_SIZE);
  reverse_bytes(message + 48, io_capability, 3);
  address_to_be(message + 51, a1);
  address_to_be(message + 58, a2);
  int ret = hci_smp_aes_cmac(key, message, sizeof(message), mac);
  if (ret == 0)
    {
      reverse_bytes(check, mac, sizeof(mac));
    }
  secure_zero(key, sizeof(key));
  secure_zero(message, sizeof(message));
  secure_zero(mac, sizeof(mac));
  return ret;
}

int hci_smp_g2(const uint8_t u[HCI_SMP_P256_COORDINATE_SIZE],
               const uint8_t v[HCI_SMP_P256_COORDINATE_SIZE],
               const uint8_t x[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t y[HCI_SMP_AES_BLOCK_SIZE],
               uint32_t *passkey)
{
  if (u == NULL || v == NULL || x == NULL || y == NULL || passkey == NULL)
    {
      return -EINVAL;
    }
  uint8_t key[HCI_SMP_AES_KEY_SIZE];
  uint8_t message[80];
  uint8_t mac[HCI_SMP_AES_BLOCK_SIZE];
  reverse_bytes(key, x, sizeof(key));
  reverse_bytes(message, u, HCI_SMP_P256_COORDINATE_SIZE);
  reverse_bytes(message + 32, v, HCI_SMP_P256_COORDINATE_SIZE);
  reverse_bytes(message + 64, y, HCI_SMP_AES_BLOCK_SIZE);
  int ret = hci_smp_aes_cmac(key, message, sizeof(message), mac);
  if (ret == 0)
    {
      uint32_t raw = ((uint32_t)mac[12] << 24) |
                     ((uint32_t)mac[13] << 16) |
                     ((uint32_t)mac[14] << 8) | mac[15];
      *passkey = raw % 1000000u;
    }
  secure_zero(key, sizeof(key));
  secure_zero(message, sizeof(message));
  secure_zero(mac, sizeof(mac));
  return ret;
}

int hci_smp_h6(const uint8_t w[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t key_id[4],
               uint8_t result[HCI_SMP_AES_BLOCK_SIZE])
{
  if (w == NULL || key_id == NULL || result == NULL)
    {
      return -EINVAL;
    }
  uint8_t key[HCI_SMP_AES_KEY_SIZE];
  uint8_t id[4];
  uint8_t mac[HCI_SMP_AES_BLOCK_SIZE];
  reverse_bytes(key, w, sizeof(key));
  reverse_bytes(id, key_id, sizeof(id));
  int ret = hci_smp_aes_cmac(key, id, sizeof(id), mac);
  if (ret == 0)
    {
      reverse_bytes(result, mac, sizeof(mac));
    }
  secure_zero(key, sizeof(key));
  secure_zero(id, sizeof(id));
  secure_zero(mac, sizeof(mac));
  return ret;
}

int hci_smp_h7(const uint8_t salt[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t w[HCI_SMP_AES_BLOCK_SIZE],
               uint8_t result[HCI_SMP_AES_BLOCK_SIZE])
{
  if (salt == NULL || w == NULL || result == NULL)
    {
      return -EINVAL;
    }
  uint8_t key[HCI_SMP_AES_KEY_SIZE];
  uint8_t plaintext[HCI_SMP_AES_BLOCK_SIZE];
  uint8_t mac[HCI_SMP_AES_BLOCK_SIZE];
  reverse_bytes(key, salt, sizeof(key));
  reverse_bytes(plaintext, w, sizeof(plaintext));
  int ret = hci_smp_aes_cmac(key, plaintext, sizeof(plaintext), mac);
  if (ret == 0)
    {
      reverse_bytes(result, mac, sizeof(mac));
    }
  secure_zero(key, sizeof(key));
  secure_zero(plaintext, sizeof(plaintext));
  secure_zero(mac, sizeof(mac));
  return ret;
}

int hci_smp_h8(const uint8_t k[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t s[HCI_SMP_AES_BLOCK_SIZE],
               const uint8_t key_id[4],
               uint8_t result[HCI_SMP_AES_BLOCK_SIZE])
{
  if (k == NULL || s == NULL || key_id == NULL || result == NULL)
    {
      return -EINVAL;
    }
  uint8_t k_be[HCI_SMP_AES_BLOCK_SIZE];
  uint8_t s_be[HCI_SMP_AES_BLOCK_SIZE];
  uint8_t id[4];
  uint8_t intermediate[HCI_SMP_AES_BLOCK_SIZE];
  uint8_t mac[HCI_SMP_AES_BLOCK_SIZE];
  reverse_bytes(k_be, k, sizeof(k_be));
  reverse_bytes(s_be, s, sizeof(s_be));
  reverse_bytes(id, key_id, sizeof(id));
  int ret = hci_smp_aes_cmac(s_be, k_be, sizeof(k_be), intermediate);
  if (ret == 0)
    {
      ret = hci_smp_aes_cmac(intermediate, id, sizeof(id), mac);
    }
  if (ret == 0)
    {
      reverse_bytes(result, mac, sizeof(mac));
    }
  secure_zero(k_be, sizeof(k_be));
  secure_zero(s_be, sizeof(s_be));
  secure_zero(id, sizeof(id));
  secure_zero(intermediate, sizeof(intermediate));
  secure_zero(mac, sizeof(mac));
  return ret;
}
