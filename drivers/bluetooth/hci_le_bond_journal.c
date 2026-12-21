/****************************************************************************
 * drivers/bluetooth/hci_le_bond_journal.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_le_bond_journal.h"
#include "smp_crypto.h"

#define HCI_LE_BOND_JOURNAL_ALGORITHM 1u
#define HCI_LE_BOND_JOURNAL_HEADER_SIZE 32u
#define HCI_LE_BOND_JOURNAL_NONCE_SIZE 12u
#define HCI_LE_BOND_JOURNAL_TAG_SIZE 16u
#define HCI_LE_BOND_JOURNAL_TAG_OFFSET \
  (HCI_LE_BOND_JOURNAL_SLOT_SIZE - HCI_LE_BOND_JOURNAL_TAG_SIZE)
#define HCI_LE_BOND_JOURNAL_CIPHERTEXT_OFFSET \
  HCI_LE_BOND_JOURNAL_HEADER_SIZE
#define HCI_LE_BOND_JOURNAL_PADDING_OFFSET \
  (HCI_LE_BOND_JOURNAL_CIPHERTEXT_OFFSET + HCI_LE_BOND_IMAGE_SIZE)
#define HCI_LE_BOND_JOURNAL_MAGIC0 'S'
#define HCI_LE_BOND_JOURNAL_MAGIC1 'X'
#define HCI_LE_BOND_JOURNAL_MAGIC2 'B'
#define HCI_LE_BOND_JOURNAL_MAGIC3 'J'
#define HCI_LE_BOND_JOURNAL_VERSION_OFFSET 4u
#define HCI_LE_BOND_JOURNAL_ALGORITHM_OFFSET 5u
#define HCI_LE_BOND_JOURNAL_SLOT_SIZE_OFFSET 6u
#define HCI_LE_BOND_JOURNAL_PAYLOAD_SIZE_OFFSET 8u
#define HCI_LE_BOND_JOURNAL_RESERVED_OFFSET 10u
#define HCI_LE_BOND_JOURNAL_GENERATION_OFFSET 12u
#define HCI_LE_BOND_JOURNAL_NONCE_OFFSET 20u

static const uint8_t g_encryption_label[] =
  "SXOS Bluetooth bond journal encryption v1";
static const uint8_t g_authentication_label[] =
  "SXOS Bluetooth bond journal authentication v1";

static bool valid(const struct hci_le_bond_journal_s *journal)
{
  return journal != NULL && journal->identity == journal &&
         journal->rng != NULL && journal->ops.read != NULL &&
         journal->ops.write != NULL;
}

static void secure_zero(void *buffer, size_t length)
{
  volatile uint8_t *bytes = buffer;
  while (length-- != 0)
    {
      *bytes++ = 0;
    }
}

static bool all_zero(const uint8_t *bytes, size_t length)
{
  uint8_t value = 0;
  for (size_t i = 0; i < length; i++)
    {
      value |= bytes[i];
    }
  return value == 0;
}

static bool constant_time_equal(const uint8_t *first,
                                const uint8_t *second, size_t length)
{
  uint8_t difference = 0;
  for (size_t i = 0; i < length; i++)
    {
      difference |= first[i] ^ second[i];
    }
  return difference == 0;
}

static void put_le16(uint8_t *output, uint16_t value)
{
  output[0] = (uint8_t)value;
  output[1] = (uint8_t)(value >> 8);
}

static void put_le64(uint8_t *output, uint64_t value)
{
  for (unsigned int i = 0; i < 8; i++)
    {
      output[i] = (uint8_t)(value >> (8u * i));
    }
}

static void put_be32(uint8_t *output, uint32_t value)
{
  output[0] = (uint8_t)(value >> 24);
  output[1] = (uint8_t)(value >> 16);
  output[2] = (uint8_t)(value >> 8);
  output[3] = (uint8_t)value;
}

static uint16_t get_le16(const uint8_t *input)
{
  return (uint16_t)input[0] | ((uint16_t)input[1] << 8);
}

static uint64_t get_le64(const uint8_t *input)
{
  uint64_t value = 0;
  for (unsigned int i = 0; i < 8; i++)
    {
      value |= (uint64_t)input[i] << (8u * i);
    }
  return value;
}

static int normalize_callback_result(int result)
{
  return result == 0 ? 0 : result < 0 ? result : -EIO;
}

static int derive_keys(struct hci_le_bond_journal_s *journal,
                       const uint8_t wrapping_key[HCI_LE_BOND_JOURNAL_KEY_SIZE])
{
  uint8_t encryption[HCI_LE_BOND_JOURNAL_KEY_SIZE];
  uint8_t authentication[HCI_LE_BOND_JOURNAL_KEY_SIZE];
  int ret = hci_smp_aes_cmac(wrapping_key, g_encryption_label,
                             sizeof(g_encryption_label) - 1,
                             encryption);
  if (ret == 0)
    {
      ret = hci_smp_aes_cmac(wrapping_key, g_authentication_label,
                             sizeof(g_authentication_label) - 1,
                             authentication);
    }
  if (ret == 0 && constant_time_equal(encryption, authentication,
                                      sizeof(encryption)))
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      memcpy(journal->encryption_key, encryption, sizeof(encryption));
      memcpy(journal->authentication_key, authentication,
             sizeof(authentication));
    }
  secure_zero(encryption, sizeof(encryption));
  secure_zero(authentication, sizeof(authentication));
  return ret;
}

static int crypt_payload(
  const uint8_t key[HCI_LE_BOND_JOURNAL_KEY_SIZE],
  const uint8_t nonce[HCI_LE_BOND_JOURNAL_NONCE_SIZE],
  const uint8_t *input, uint8_t *output, size_t length)
{
  uint8_t counter[HCI_SMP_AES_BLOCK_SIZE];
  uint8_t stream[HCI_SMP_AES_BLOCK_SIZE];
  size_t offset = 0;
  int ret = 0;
  memcpy(counter, nonce, HCI_LE_BOND_JOURNAL_NONCE_SIZE);
  while (offset < length)
    {
      put_be32(counter + HCI_LE_BOND_JOURNAL_NONCE_SIZE,
               (uint32_t)(offset / HCI_SMP_AES_BLOCK_SIZE));
      ret = hci_smp_aes128(key, counter, stream);
      if (ret < 0)
        {
          break;
        }
      size_t remaining = length - offset;
      size_t count = remaining < HCI_SMP_AES_BLOCK_SIZE ?
        remaining : HCI_SMP_AES_BLOCK_SIZE;
      for (size_t i = 0; i < count; i++)
        {
          output[offset + i] = input[offset + i] ^ stream[i];
        }
      offset += count;
    }
  secure_zero(counter, sizeof(counter));
  secure_zero(stream, sizeof(stream));
  return ret;
}

static void build_header(uint8_t *slot, uint64_t generation,
                         const uint8_t nonce[HCI_LE_BOND_JOURNAL_NONCE_SIZE])
{
  slot[0] = HCI_LE_BOND_JOURNAL_MAGIC0;
  slot[1] = HCI_LE_BOND_JOURNAL_MAGIC1;
  slot[2] = HCI_LE_BOND_JOURNAL_MAGIC2;
  slot[3] = HCI_LE_BOND_JOURNAL_MAGIC3;
  slot[HCI_LE_BOND_JOURNAL_VERSION_OFFSET] =
    HCI_LE_BOND_JOURNAL_VERSION;
  slot[HCI_LE_BOND_JOURNAL_ALGORITHM_OFFSET] =
    HCI_LE_BOND_JOURNAL_ALGORITHM;
  put_le16(slot + HCI_LE_BOND_JOURNAL_SLOT_SIZE_OFFSET,
           HCI_LE_BOND_JOURNAL_SLOT_SIZE);
  put_le16(slot + HCI_LE_BOND_JOURNAL_PAYLOAD_SIZE_OFFSET,
           HCI_LE_BOND_IMAGE_SIZE);
  put_le16(slot + HCI_LE_BOND_JOURNAL_RESERVED_OFFSET, 0);
  put_le64(slot + HCI_LE_BOND_JOURNAL_GENERATION_OFFSET, generation);
  memcpy(slot + HCI_LE_BOND_JOURNAL_NONCE_OFFSET, nonce,
         HCI_LE_BOND_JOURNAL_NONCE_SIZE);
}

static bool header_valid(const uint8_t *slot)
{
  return slot[0] == HCI_LE_BOND_JOURNAL_MAGIC0 &&
         slot[1] == HCI_LE_BOND_JOURNAL_MAGIC1 &&
         slot[2] == HCI_LE_BOND_JOURNAL_MAGIC2 &&
         slot[3] == HCI_LE_BOND_JOURNAL_MAGIC3 &&
         slot[HCI_LE_BOND_JOURNAL_VERSION_OFFSET] ==
           HCI_LE_BOND_JOURNAL_VERSION &&
         slot[HCI_LE_BOND_JOURNAL_ALGORITHM_OFFSET] ==
           HCI_LE_BOND_JOURNAL_ALGORITHM &&
         get_le16(slot + HCI_LE_BOND_JOURNAL_SLOT_SIZE_OFFSET) ==
           HCI_LE_BOND_JOURNAL_SLOT_SIZE &&
         get_le16(slot + HCI_LE_BOND_JOURNAL_PAYLOAD_SIZE_OFFSET) ==
           HCI_LE_BOND_IMAGE_SIZE &&
         get_le16(slot + HCI_LE_BOND_JOURNAL_RESERVED_OFFSET) == 0 &&
         get_le64(slot + HCI_LE_BOND_JOURNAL_GENERATION_OFFSET) != 0 &&
         !all_zero(slot + HCI_LE_BOND_JOURNAL_NONCE_OFFSET,
                   HCI_LE_BOND_JOURNAL_NONCE_SIZE) &&
         all_zero(slot + HCI_LE_BOND_JOURNAL_PADDING_OFFSET,
                  HCI_LE_BOND_JOURNAL_TAG_OFFSET -
                    HCI_LE_BOND_JOURNAL_PADDING_OFFSET);
}

static int authenticate_slot(const struct hci_le_bond_journal_s *journal,
                             const uint8_t *slot)
{
  uint8_t tag[HCI_LE_BOND_JOURNAL_TAG_SIZE];
  int ret = hci_smp_aes_cmac(journal->authentication_key, slot,
                             HCI_LE_BOND_JOURNAL_TAG_OFFSET, tag);
  if (ret < 0)
    {
      secure_zero(tag, sizeof(tag));
      return ret;
    }
  bool matches = constant_time_equal(
    tag, slot + HCI_LE_BOND_JOURNAL_TAG_OFFSET, sizeof(tag));
  secure_zero(tag, sizeof(tag));
  return matches ? 0 : -EPROTO;
}

static int decode_slot(const struct hci_le_bond_journal_s *journal,
                       const uint8_t *slot,
                       uint8_t plaintext[HCI_LE_BOND_IMAGE_SIZE],
                       uint64_t *generation)
{
  int ret = authenticate_slot(journal, slot);
  if (ret < 0)
    {
      return ret;
    }
  if (!header_valid(slot))
    {
      return -EPROTO;
    }
  ret = crypt_payload(journal->encryption_key,
                      slot + HCI_LE_BOND_JOURNAL_NONCE_OFFSET,
                      slot + HCI_LE_BOND_JOURNAL_CIPHERTEXT_OFFSET,
                      plaintext, HCI_LE_BOND_IMAGE_SIZE);
  if (ret == 0)
    {
      *generation = get_le64(slot +
                             HCI_LE_BOND_JOURNAL_GENERATION_OFFSET);
    }
  return ret;
}

int hci_le_bond_journal_initialize(
  struct hci_le_bond_journal_s *journal,
  const struct hci_le_bond_journal_config_s *config)
{
  if (journal == NULL || config == NULL || journal->identity != NULL ||
      config->ops.read == NULL || config->ops.write == NULL ||
      config->rng == NULL || config->wrapping_key == NULL ||
      all_zero(config->wrapping_key, HCI_LE_BOND_JOURNAL_KEY_SIZE))
    {
      return -EINVAL;
    }
  memset(journal, 0, sizeof(*journal));
  journal->ops = config->ops;
  journal->ops_argument = config->ops_argument;
  journal->rng = config->rng;
  journal->rng_argument = config->rng_argument;
  int ret = derive_keys(journal, config->wrapping_key);
  if (ret < 0)
    {
      memset(journal, 0, sizeof(*journal));
      return ret;
    }
  journal->active_slot = HCI_LE_BOND_JOURNAL_SLOTS;
  journal->identity = journal;
  return 0;
}

static int validate_store(struct hci_le_bond_store_s *store)
{
  if (store == NULL)
    {
      return -EINVAL;
    }
  return store->identity == store ? 0 : -ENODEV;
}

static int load_inner(struct hci_le_bond_journal_s *journal,
                      struct hci_le_bond_store_s *store)
{
  uint8_t slot[HCI_LE_BOND_JOURNAL_SLOT_SIZE];
  uint8_t plaintext[HCI_LE_BOND_IMAGE_SIZE];
  uint8_t best[HCI_LE_BOND_IMAGE_SIZE];
  bool any_present = false;
  bool found = false;
  uint64_t best_generation = 0;
  uint8_t best_slot = 0;
  memset(plaintext, 0, sizeof(plaintext));
  memset(best, 0, sizeof(best));
  int ret = 0;
  for (unsigned int i = 0; i < HCI_LE_BOND_JOURNAL_SLOTS; i++)
    {
      memset(slot, 0, sizeof(slot));
      ret = journal->ops.read(journal->ops_argument, i, slot, sizeof(slot));
      if (ret == -ENOENT)
        {
          continue;
        }
      ret = normalize_callback_result(ret);
      if (ret < 0)
        {
          goto done;
        }
      any_present = true;
      uint64_t generation = 0;
      ret = decode_slot(journal, slot, plaintext, &generation);
      if (ret == -EPROTO)
        {
          ret = 0;
          continue;
        }
      if (ret < 0)
        {
          goto done;
        }
      struct hci_le_bond_store_s candidate;
      memset(&candidate, 0, sizeof(candidate));
      ret = hci_le_bond_store_initialize(&candidate);
      if (ret == 0)
        {
          ret = hci_le_bond_store_restore(&candidate, plaintext,
                                          sizeof(plaintext));
        }
      (void)hci_le_bond_store_uninitialize(&candidate);
      if (ret == -EPROTO)
        {
          ret = 0;
          continue;
        }
      if (ret < 0)
        {
          goto done;
        }
      if (found && generation == best_generation)
        {
          ret = -EPROTO;
          goto done;
        }
      if (!found || generation > best_generation)
        {
          found = true;
          best_generation = generation;
          best_slot = (uint8_t)i;
          memcpy(best, plaintext, sizeof(best));
        }
    }
  if (!found)
    {
      if (any_present)
        {
          ret = -EPROTO;
          goto done;
        }
      journal->loaded = true;
      journal->has_record = false;
      journal->generation = 0;
      journal->active_slot = (uint8_t)HCI_LE_BOND_JOURNAL_SLOTS;
      ret = -ENOENT;
      goto done;
    }
  ret = hci_le_bond_store_restore(store, best, sizeof(best));
  if (ret == 0)
    {
      journal->generation = best_generation;
      journal->active_slot = best_slot;
      journal->has_record = true;
      journal->loaded = true;
    }
done:
  secure_zero(slot, sizeof(slot));
  secure_zero(plaintext, sizeof(plaintext));
  secure_zero(best, sizeof(best));
  return ret;
}

int hci_le_bond_journal_load(
  struct hci_le_bond_journal_s *journal,
  struct hci_le_bond_store_s *store)
{
  if (!valid(journal))
    {
      return -ENODEV;
    }
  if (journal->busy)
    {
      return -EBUSY;
    }
  int ret = validate_store(store);
  if (ret < 0)
    {
      return ret;
    }
  if (journal->loaded)
    {
      return -EBUSY;
    }
  journal->busy = true;
  ret = load_inner(journal, store);
  journal->busy = false;
  return ret;
}

static int save_inner(struct hci_le_bond_journal_s *journal,
                      const struct hci_le_bond_store_s *store,
                      uint8_t target, uint64_t generation)
{
  uint8_t plaintext[HCI_LE_BOND_IMAGE_SIZE];
  uint8_t slot[HCI_LE_BOND_JOURNAL_SLOT_SIZE];
  uint8_t nonce[HCI_LE_BOND_JOURNAL_NONCE_SIZE];
  size_t plaintext_length = 0;
  memset(slot, 0, sizeof(slot));
  memset(nonce, 0, sizeof(nonce));
  int ret = hci_le_bond_store_serialize(store, plaintext, sizeof(plaintext),
                                        &plaintext_length);
  if (ret < 0 || plaintext_length != sizeof(plaintext))
    {
      ret = ret < 0 ? ret : -EPROTO;
      goto done;
    }
  ret = journal->rng(journal->rng_argument, nonce, sizeof(nonce));
  ret = normalize_callback_result(ret);
  if (ret < 0 || all_zero(nonce, sizeof(nonce)))
    {
      ret = ret < 0 ? ret : -EIO;
      goto done;
    }
  build_header(slot, generation, nonce);
  ret = crypt_payload(journal->encryption_key, nonce, plaintext,
                      slot + HCI_LE_BOND_JOURNAL_CIPHERTEXT_OFFSET,
                      plaintext_length);
  if (ret < 0)
    {
      goto done;
    }
  ret = hci_smp_aes_cmac(journal->authentication_key, slot,
                         HCI_LE_BOND_JOURNAL_TAG_OFFSET,
                         slot + HCI_LE_BOND_JOURNAL_TAG_OFFSET);
  if (ret < 0)
    {
      goto done;
    }
  ret = journal->ops.write(journal->ops_argument, target, slot,
                           sizeof(slot));
  ret = normalize_callback_result(ret);
  if (ret < 0)
    {
      goto done;
    }
  journal->generation = generation;
  journal->active_slot = target;
  journal->has_record = true;
done:
  secure_zero(plaintext, sizeof(plaintext));
  secure_zero(slot, sizeof(slot));
  secure_zero(nonce, sizeof(nonce));
  return ret;
}

static int next_generation(struct hci_le_bond_journal_s *journal,
                           uint8_t *target, uint64_t *generation)
{
  if (journal->has_record)
    {
      if (journal->generation == UINT64_MAX ||
          journal->active_slot >= HCI_LE_BOND_JOURNAL_SLOTS)
        {
          return -EOVERFLOW;
        }
      *target = (uint8_t)(1u - journal->active_slot);
      *generation = journal->generation + 1u;
    }
  else
    {
      *target = 0;
      *generation = 1;
    }
  return 0;
}

int hci_le_bond_journal_save(
  struct hci_le_bond_journal_s *journal,
  const struct hci_le_bond_store_s *store)
{
  if (!valid(journal))
    {
      return -ENODEV;
    }
  if (journal->busy)
    {
      return -EBUSY;
    }
  if (store == NULL)
    {
      return -EINVAL;
    }
  if (store->identity != store)
    {
      return -ENODEV;
    }
  if (!journal->loaded)
    {
      return -EINVAL;
    }
  uint8_t target;
  uint64_t generation;
  int ret = next_generation(journal, &target, &generation);
  if (ret < 0)
    {
      return ret;
    }
  journal->busy = true;
  ret = save_inner(journal, store, target, generation);
  journal->busy = false;
  return ret;
}

int hci_le_bond_journal_clear(
  struct hci_le_bond_journal_s *journal,
  struct hci_le_bond_store_s *store)
{
  if (!valid(journal))
    {
      return -ENODEV;
    }
  if (journal->busy)
    {
      return -EBUSY;
    }
  int ret = validate_store(store);
  if (ret < 0)
    {
      return ret;
    }
  if (!journal->loaded)
    {
      return -EINVAL;
    }
  if (!journal->has_record)
    {
      return hci_le_bond_store_clear(store);
    }
  if (journal->generation > UINT64_MAX - 2u ||
      journal->active_slot >= HCI_LE_BOND_JOURNAL_SLOTS)
    {
      return -EOVERFLOW;
    }
  struct hci_le_bond_store_s empty;
  memset(&empty, 0, sizeof(empty));
  ret = hci_le_bond_store_initialize(&empty);
  journal->busy = true;
  uint8_t target;
  uint64_t generation;
  if (ret == 0)
    {
      ret = next_generation(journal, &target, &generation);
    }
  if (ret == 0)
    {
      ret = save_inner(journal, &empty, target, generation);
    }
  if (ret == 0)
    {
      ret = hci_le_bond_store_clear(store);
    }
  if (ret == 0)
    {
      ret = next_generation(journal, &target, &generation);
    }
  if (ret == 0)
    {
      ret = save_inner(journal, &empty, target, generation);
    }
  (void)hci_le_bond_store_uninitialize(&empty);
  journal->busy = false;
  return ret;
}

int hci_le_bond_journal_uninitialize(
  struct hci_le_bond_journal_s *journal)
{
  if (!valid(journal))
    {
      return -ENODEV;
    }
  if (journal->busy)
    {
      return -EBUSY;
    }
  secure_zero(journal, sizeof(*journal));
  return 0;
}
