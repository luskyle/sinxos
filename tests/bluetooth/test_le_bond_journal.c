/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_le_bond_journal.h"
#include "drivers/bluetooth/smp_crypto.h"

struct journal_model_s
{
  uint8_t slots[HCI_LE_BOND_JOURNAL_SLOTS][HCI_LE_BOND_JOURNAL_SLOT_SIZE];
  bool present[HCI_LE_BOND_JOURNAL_SLOTS];
  int read_error[HCI_LE_BOND_JOURNAL_SLOTS];
  int persistent_write_error;
  bool fail_next_write;
  bool partial_next_write;
  unsigned int fail_after_successes;
  int rng_error;
  bool zero_rng;
  uint32_t rng_state;
  unsigned int reads;
  unsigned int writes;
  unsigned int rng_calls;
  struct hci_le_bond_journal_s *reentrant_journal;
  struct hci_le_bond_store_s *reentrant_store;
  bool reentrant_attempted;
  int reentrant_result;
};

static bool bytes_zero(const uint8_t *bytes, size_t length)
{
  for (size_t i = 0; i < length; i++)
    {
      if (bytes[i] != 0)
        {
          return false;
        }
    }
  return true;
}

static bool bytes_equal(const uint8_t *first, const uint8_t *second,
                        size_t length)
{
  return memcmp(first, second, length) == 0;
}

static bool contains_bytes(const uint8_t *haystack, size_t haystack_length,
                           const uint8_t *needle, size_t needle_length)
{
  if (needle_length == 0 || needle_length > haystack_length)
    {
      return false;
    }
  for (size_t i = 0; i <= haystack_length - needle_length; i++)
    {
      if (memcmp(haystack + i, needle, needle_length) == 0)
        {
          return true;
        }
    }
  return false;
}

static struct hci_le_bond_record_s make_record(uint8_t index)
{
  struct hci_le_bond_record_s record;
  memset(&record, 0, sizeof(record));
  record.peer_address_type = (uint8_t)(index & 1u);
  for (unsigned int i = 0; i < 6; i++)
    {
      record.peer_address[i] = (uint8_t)(0x10u + index + i);
      record.identity_address[i] = (uint8_t)(0x20u + index + i);
    }
  record.identity_address_type = 1;
  record.pairing_method = HCI_LE_BOND_PAIRING_NUMERIC_COMPARISON;
  record.encryption_key_size = 16;
  record.received_key_mask = SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  for (unsigned int i = 0; i < 16; i++)
    {
      record.ltk[i] = (uint8_t)(0x30u + index + i);
      record.irk[i] = (uint8_t)(0x50u + index + i);
      record.csrk[i] = (uint8_t)(0x70u + index + i);
    }
  return record;
}

static unsigned int record_count(const struct hci_le_bond_store_s *store)
{
  unsigned int count = 0;
  for (unsigned int i = 0; i < HCI_LE_BOND_SLOTS; i++)
    {
      if (store->slots[i].valid)
        {
          count++;
        }
    }
  return count;
}

static void serialize_store(const struct hci_le_bond_store_s *store,
                            uint8_t image[HCI_LE_BOND_IMAGE_SIZE])
{
  size_t length = 0;
  assert(!hci_le_bond_store_serialize(store, image, HCI_LE_BOND_IMAGE_SIZE,
                                      &length));
  assert(length == HCI_LE_BOND_IMAGE_SIZE);
}

static void setup_model(struct journal_model_s *model)
{
  memset(model, 0, sizeof(*model));
  model->rng_state = 0x12345678u;
}

static int model_read(void *argument, unsigned int slot, uint8_t *buffer,
                      size_t length)
{
  struct journal_model_s *model = argument;
  if (slot >= HCI_LE_BOND_JOURNAL_SLOTS ||
      length != HCI_LE_BOND_JOURNAL_SLOT_SIZE)
    {
      return -EINVAL;
    }
  model->reads++;
  if (model->read_error[slot] != 0)
    {
      return model->read_error[slot];
    }
  if (!model->present[slot])
    {
      return -ENOENT;
    }
  memcpy(buffer, model->slots[slot], length);
  return 0;
}

static int model_write(void *argument, unsigned int slot,
                       const uint8_t *buffer, size_t length)
{
  struct journal_model_s *model = argument;
  if (slot >= HCI_LE_BOND_JOURNAL_SLOTS || buffer == NULL ||
      length != HCI_LE_BOND_JOURNAL_SLOT_SIZE)
    {
      return -EINVAL;
    }
  model->writes++;
  if (model->fail_after_successes != 0)
    {
      model->fail_after_successes--;
    }
  else if (model->persistent_write_error != 0 || model->fail_next_write)
    {
      if (model->partial_next_write)
        {
          memcpy(model->slots[slot], buffer, 137);
          model->present[slot] = true;
        }
      model->fail_next_write = false;
      model->partial_next_write = false;
      return model->persistent_write_error != 0 ?
        model->persistent_write_error : -EIO;
    }
  memcpy(model->slots[slot], buffer, length);
  model->present[slot] = true;
  return 0;
}

static int model_rng(void *argument, uint8_t *output, size_t length)
{
  struct journal_model_s *model = argument;
  model->rng_calls++;
  if (model->reentrant_journal != NULL && !model->reentrant_attempted)
    {
      model->reentrant_attempted = true;
      model->reentrant_result = hci_le_bond_journal_save(
        model->reentrant_journal, model->reentrant_store);
    }
  if (model->zero_rng)
    {
      memset(output, 0, length);
      return 0;
    }
  for (size_t i = 0; i < length; i++)
    {
      uint32_t value = model->rng_state;
      value ^= value << 13;
      value ^= value >> 17;
      value ^= value << 5;
      model->rng_state = value;
      output[i] = (uint8_t)(value >> 24);
    }
  return model->rng_error;
}

static struct hci_le_bond_journal_config_s make_config(
  struct journal_model_s *model,
  const uint8_t key[HCI_LE_BOND_JOURNAL_KEY_SIZE])
{
  struct hci_le_bond_journal_config_s config =
    {{model_read, model_write}, model, key, model_rng, model};
  return config;
}

static void initialize_journal(
  struct hci_le_bond_journal_s *journal, struct journal_model_s *model,
  const uint8_t key[HCI_LE_BOND_JOURNAL_KEY_SIZE])
{
  memset(journal, 0, sizeof(*journal));
  struct hci_le_bond_journal_config_s config = make_config(model, key);
  assert(!hci_le_bond_journal_initialize(journal, &config));
}

static void initialize_empty_store(struct hci_le_bond_store_s *store)
{
  memset(store, 0, sizeof(*store));
  assert(!hci_le_bond_store_initialize(store));
}

static void add_record(struct hci_le_bond_store_s *store, uint8_t index)
{
  struct hci_le_bond_record_s record = make_record(index);
  record.peer_address_type = 1;
  record.peer_address[0] = (uint8_t)(0x90u + index);
  assert(!hci_le_bond_store_put(store, &record));
}

static void refresh_slot_tag(const struct hci_le_bond_journal_s *journal,
                             uint8_t slot[HCI_LE_BOND_JOURNAL_SLOT_SIZE])
{
  assert(!hci_smp_aes_cmac(journal->authentication_key, slot, 496,
                           slot + 496));
}

static void put_be32(uint8_t output[4], uint32_t value)
{
  output[0] = (uint8_t)(value >> 24);
  output[1] = (uint8_t)(value >> 16);
  output[2] = (uint8_t)(value >> 8);
  output[3] = (uint8_t)value;
}

static void move_ciphertext_to_zero_nonce(
  const struct hci_le_bond_journal_s *journal,
  uint8_t slot[HCI_LE_BOND_JOURNAL_SLOT_SIZE])
{
  uint8_t old_nonce[12];
  memcpy(old_nonce, slot + 20, sizeof(old_nonce));
  for (unsigned int offset = 0; offset < HCI_LE_BOND_IMAGE_SIZE; offset += 16)
    {
      uint8_t old_counter[16];
      uint8_t zero_counter[16];
      uint8_t old_stream[16];
      uint8_t zero_stream[16];
      memcpy(old_counter, old_nonce, 12);
      memset(zero_counter, 0, sizeof(zero_counter));
      put_be32(old_counter + 12, offset / 16);
      put_be32(zero_counter + 12, offset / 16);
      assert(!hci_smp_aes128(journal->encryption_key, old_counter,
                             old_stream));
      assert(!hci_smp_aes128(journal->encryption_key, zero_counter,
                             zero_stream));
      size_t count = HCI_LE_BOND_IMAGE_SIZE - offset;
      if (count > 16)
        {
          count = 16;
        }
      for (size_t i = 0; i < count; i++)
        {
          slot[32 + offset + i] ^= old_stream[i] ^ zero_stream[i];
        }
    }
  memset(slot + 20, 0, 12);
}

static void initialization_validation(void)
{
  const uint8_t key[HCI_LE_BOND_JOURNAL_KEY_SIZE] =
    {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
  const uint8_t zero_key[HCI_LE_BOND_JOURNAL_KEY_SIZE] = {0};
  struct journal_model_s model;
  struct hci_le_bond_journal_s journal;
  struct hci_le_bond_store_s store;
  setup_model(&model);
  memset(&journal, 0, sizeof(journal));
  struct hci_le_bond_journal_config_s config = make_config(&model, key);
  assert(hci_le_bond_journal_initialize(NULL, &config) == -EINVAL);
  assert(hci_le_bond_journal_initialize(&journal, NULL) == -EINVAL);
  config.wrapping_key = zero_key;
  assert(hci_le_bond_journal_initialize(&journal, &config) == -EINVAL);
  config.wrapping_key = key;
  config.ops.read = NULL;
  assert(hci_le_bond_journal_initialize(&journal, &config) == -EINVAL);
  config.ops.read = model_read;
  config.ops.write = NULL;
  assert(hci_le_bond_journal_initialize(&journal, &config) == -EINVAL);
  config.ops.write = model_write;
  config.rng = NULL;
  assert(hci_le_bond_journal_initialize(&journal, &config) == -EINVAL);
  config.rng = model_rng;
  assert(!hci_le_bond_journal_initialize(&journal, &config));
  assert(journal.identity == &journal && !journal.loaded &&
         !journal.has_record && journal.active_slot == 2 &&
         !bytes_zero(journal.encryption_key, 16) &&
         !bytes_zero(journal.authentication_key, 16) &&
         memcmp(journal.encryption_key, journal.authentication_key, 16) != 0 &&
         memcmp(journal.encryption_key, key, 16) != 0 &&
         memcmp(journal.authentication_key, key, 16) != 0);
  assert(hci_le_bond_journal_initialize(&journal, &config) == -EINVAL);
  assert(hci_le_bond_journal_load(NULL, &store) == -ENODEV);
  assert(hci_le_bond_journal_save(NULL, &store) == -ENODEV);
  assert(hci_le_bond_journal_clear(NULL, &store) == -ENODEV);
  assert(hci_le_bond_journal_uninitialize(NULL) == -ENODEV);
  memset(&store, 0, sizeof(store));
  assert(hci_le_bond_journal_load(&journal, NULL) == -EINVAL);
  assert(hci_le_bond_journal_load(&journal, &store) == -ENODEV);
  assert(hci_le_bond_journal_save(&journal, NULL) == -EINVAL);
  assert(hci_le_bond_journal_clear(&journal, NULL) == -EINVAL);
  assert(hci_le_bond_journal_save(&journal, &store) == -ENODEV);
  assert(hci_le_bond_journal_clear(&journal, &store) == -ENODEV);
  initialize_empty_store(&store);
  assert(hci_le_bond_journal_save(&journal, &store) == -EINVAL);
  assert(hci_le_bond_journal_clear(&journal, &store) == -EINVAL);
  assert(hci_le_bond_journal_load(&journal, &store) == -ENOENT);
  assert(journal.loaded && !journal.has_record && !journal.busy &&
         model.writes == 0);
  assert(hci_le_bond_journal_load(&journal, &store) == -EBUSY);
  assert(!hci_le_bond_journal_uninitialize(&journal));
  assert(bytes_zero((const uint8_t *)&journal, sizeof(journal)));
  assert(hci_le_bond_journal_uninitialize(&journal) == -ENODEV);
  assert(!hci_le_bond_store_uninitialize(&store));
}

static void generation_round_trip_and_clear(void)
{
  const uint8_t key[HCI_LE_BOND_JOURNAL_KEY_SIZE] =
    {0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38,
     0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x40};
  struct journal_model_s model;
  struct hci_le_bond_journal_s journal;
  struct hci_le_bond_store_s source;
  struct hci_le_bond_store_s target;
  struct hci_le_bond_record_s record = make_record(0);
  struct hci_le_bond_record_s found;
  record.peer_address_type = 1;
  record.peer_address[0] = 0x90;
  setup_model(&model);
  initialize_empty_store(&source);
  add_record(&source, 0);
  initialize_journal(&journal, &model, key);
  const uint8_t expected_encryption_key[16] =
    {0x41, 0x7b, 0x6e, 0x95, 0x6a, 0x77, 0x9a, 0x92,
     0xad, 0x97, 0xbc, 0x68, 0x68, 0x3e, 0x80, 0x3e};
  const uint8_t expected_authentication_key[16] =
    {0xc0, 0x00, 0x82, 0xb3, 0xa7, 0x41, 0x7c, 0xfc,
     0x75, 0xe8, 0x4f, 0x74, 0x86, 0x7d, 0x55, 0xfe};
  assert(!memcmp(journal.encryption_key, expected_encryption_key, 16) &&
         !memcmp(journal.authentication_key, expected_authentication_key,
                 16));
  assert(hci_le_bond_journal_load(&journal, &source) == -ENOENT);
  assert(!hci_le_bond_journal_save(&journal, &source));
  assert(model.present[0] && !model.present[1] && model.writes == 1 &&
         journal.loaded && journal.has_record && journal.active_slot == 0 &&
         journal.generation == 1);
  assert(model.slots[0][0] == 'S' && model.slots[0][1] == 'X' &&
         model.slots[0][2] == 'B' && model.slots[0][3] == 'J' &&
         model.slots[0][4] == HCI_LE_BOND_JOURNAL_VERSION &&
         model.slots[0][5] == 1u && model.slots[0][6] == 0 &&
         model.slots[0][7] == 2 && model.slots[0][8] ==
           (HCI_LE_BOND_IMAGE_SIZE & 0xffu) &&
         model.slots[0][9] == (HCI_LE_BOND_IMAGE_SIZE >> 8) &&
         model.slots[0][10] == 0 && model.slots[0][11] == 0 &&
         model.slots[0][12] == 1 && bytes_zero(model.slots[0] + 13, 7) &&
         !bytes_zero(model.slots[0] + 20, 12) &&
         bytes_zero(model.slots[0] + 316, 180) &&
         !bytes_zero(model.slots[0] + 496, 16) &&
         !contains_bytes(model.slots[0], HCI_LE_BOND_JOURNAL_SLOT_SIZE,
                         record.ltk, sizeof(record.ltk)));
  const uint8_t expected_nonce[12] =
    {0x87, 0x15, 0x48, 0x81, 0x70, 0x29, 0x89, 0xc5, 0xd3, 0x3a, 0x69, 0x4e};
  const uint8_t expected_ciphertext_prefix[32] =
    {0xcc, 0x6e, 0xeb, 0x4e, 0x2d, 0x12, 0x1e, 0x0d,
     0x3a, 0x8c, 0x49, 0xc7, 0x24, 0x20, 0xc0, 0x34,
     0xfd, 0x89, 0x27, 0xff, 0xfa, 0xaf, 0xfa, 0xae,
     0x7c, 0x30, 0x90, 0x4d, 0xe2, 0x1d, 0x3d, 0xbe};
  const uint8_t expected_ciphertext_suffix[32] =
    {0x14, 0x65, 0x7a, 0xb3, 0x52, 0x03, 0x8f, 0xea,
     0x69, 0x42, 0xfe, 0x38, 0x25, 0xcb, 0x1d, 0xe6,
     0x5b, 0x6b, 0x93, 0x14, 0x7c, 0xd6, 0x8a, 0x41,
     0xd9, 0x63, 0xbc, 0xe5, 0xd8, 0xef, 0x0e, 0x84};
  const uint8_t expected_tag[16] =
    {0x80, 0x64, 0x70, 0x68, 0x1b, 0xbe, 0x8f, 0x2b,
     0xe4, 0x73, 0x7b, 0xdd, 0x68, 0xd7, 0x38, 0xe5};
  assert(!memcmp(model.slots[0] + 20, expected_nonce, 12) &&
         !memcmp(model.slots[0] + 32, expected_ciphertext_prefix, 32) &&
         !memcmp(model.slots[0] + 32 + HCI_LE_BOND_IMAGE_SIZE - 32,
                 expected_ciphertext_suffix, 32) &&
         !memcmp(model.slots[0] + 496, expected_tag, 16));
  uint8_t slot0[HCI_LE_BOND_JOURNAL_SLOT_SIZE];
  uint8_t nonce0[12];
  memcpy(slot0, model.slots[0], sizeof(slot0));
  memcpy(nonce0, model.slots[0] + 20, sizeof(nonce0));
  add_record(&source, 1);
  assert(!hci_le_bond_journal_save(&journal, &source));
  assert(model.present[1] && model.writes == 2 &&
         journal.active_slot == 1 && journal.generation == 2 &&
         bytes_equal(model.slots[0], slot0, sizeof(slot0)) &&
         !bytes_equal(model.slots[1] + 20, nonce0, sizeof(nonce0)) &&
         model.slots[1][12] == 2 && bytes_zero(model.slots[1] + 13, 7));

  initialize_empty_store(&target);
  add_record(&target, 7);
  initialize_journal(&journal, &model, key);
  assert(!hci_le_bond_journal_load(&journal, &target));
  assert(journal.has_record && journal.loaded &&
         journal.active_slot == 1 && journal.generation == 2 &&
         record_count(&target) == 2);
  uint8_t expected[HCI_LE_BOND_IMAGE_SIZE];
  uint8_t actual[HCI_LE_BOND_IMAGE_SIZE];
  serialize_store(&source, expected);
  serialize_store(&target, actual);
  assert(bytes_equal(expected, actual, sizeof(expected)));
  assert(!hci_le_bond_journal_uninitialize(&journal));

  model.slots[1][40] ^= 0x40;
  initialize_empty_store(&target);
  initialize_journal(&journal, &model, key);
  assert(!hci_le_bond_journal_load(&journal, &target));
  assert(journal.active_slot == 0 && journal.generation == 1 &&
         record_count(&target) == 1);
  assert(!hci_le_bond_store_find(&target, 1, record.peer_address, &found) &&
         !memcmp(found.ltk, record.ltk, sizeof(record.ltk)));
  assert(!hci_le_bond_journal_save(&journal, &source));
  assert(journal.active_slot == 1 && journal.generation == 2);
  assert(!hci_le_bond_journal_uninitialize(&journal));
  initialize_journal(&journal, &model, key);
  assert(!hci_le_bond_journal_load(&journal, &target));
  assert(record_count(&target) == 2);
  assert(!hci_le_bond_journal_clear(&journal, &target));
  assert(record_count(&target) == 0 && journal.active_slot == 1 &&
         journal.generation == 4);
  struct hci_le_bond_record_s second_record = make_record(1);
  bool leaked = false;
  for (unsigned int slot = 0; slot < HCI_LE_BOND_JOURNAL_SLOTS; slot++)
    {
      leaked |= contains_bytes(model.slots[slot],
                               HCI_LE_BOND_JOURNAL_SLOT_SIZE,
                               record.ltk, sizeof(record.ltk));
      leaked |= contains_bytes(model.slots[slot],
                               HCI_LE_BOND_JOURNAL_SLOT_SIZE,
                               second_record.ltk,
                               sizeof(second_record.ltk));
    }
  assert(!leaked);
  initialize_journal(&journal, &model, key);
  assert(!hci_le_bond_journal_load(&journal, &target));
  assert(record_count(&target) == 0 && journal.generation == 4 &&
         journal.active_slot == 1);
  assert(!hci_le_bond_journal_uninitialize(&journal));
  assert(!hci_le_bond_store_uninitialize(&source));
  assert(!hci_le_bond_store_uninitialize(&target));
}

static void failure_recovery_and_rng(void)
{
  const uint8_t key[HCI_LE_BOND_JOURNAL_KEY_SIZE] =
    {0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48,
     0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f, 0x50};
  struct journal_model_s model;
  struct hci_le_bond_journal_s journal;
  struct hci_le_bond_store_s store;
  struct hci_le_bond_store_s restored;
  setup_model(&model);
  initialize_empty_store(&store);
  add_record(&store, 0);
  initialize_journal(&journal, &model, key);
  assert(hci_le_bond_journal_load(&journal, &store) == -ENOENT);
  model.fail_next_write = true;
  model.partial_next_write = true;
  assert(hci_le_bond_journal_save(&journal, &store) == -EIO);
  assert(model.writes == 1 && model.present[0] && !model.present[1] &&
         !journal.has_record && journal.generation == 0 &&
         !journal.busy);
  assert(!hci_le_bond_journal_save(&journal, &store));
  assert(journal.generation == 1 && journal.active_slot == 0 &&
         model.writes == 2);

  add_record(&store, 1);
  model.fail_next_write = true;
  model.partial_next_write = true;
  assert(hci_le_bond_journal_save(&journal, &store) == -EIO);
  assert(model.present[1] && journal.generation == 1 &&
         journal.active_slot == 0 && !journal.busy);
  initialize_empty_store(&restored);
  initialize_journal(&journal, &model, key);
  assert(!hci_le_bond_journal_load(&journal, &restored));
  assert(journal.generation == 1 && journal.active_slot == 0 &&
         record_count(&restored) == 1);
  model.zero_rng = true;
  unsigned int writes = model.writes;
  assert(hci_le_bond_journal_save(&journal, &store) == -EIO);
  assert(model.writes == writes && journal.generation == 1 &&
         journal.active_slot == 0 && !journal.busy);
  model.zero_rng = false;
  model.rng_error = -EIO;
  assert(hci_le_bond_journal_save(&journal, &store) == -EIO);
  assert(model.writes == writes && journal.generation == 1 &&
         journal.active_slot == 0 && !journal.busy);
  model.rng_error = 0;
  assert(!hci_le_bond_journal_save(&journal, &store));
  assert(journal.generation == 2 && journal.active_slot == 1 &&
         model.writes == writes + 1);
  assert(!hci_le_bond_journal_uninitialize(&journal));

  initialize_journal(&journal, &model, key);
  assert(!hci_le_bond_journal_load(&journal, &restored));
  assert(journal.generation == 2 && record_count(&restored) == 2);
  model.reentrant_journal = &journal;
  model.reentrant_store = &store;
  model.reentrant_attempted = false;
  add_record(&store, 2);
  assert(!hci_le_bond_journal_save(&journal, &store));
  assert(model.reentrant_attempted && model.reentrant_result == -EBUSY &&
         journal.generation == 3 && journal.active_slot == 0);
  model.reentrant_journal = NULL;
  writes = model.writes;
  journal.generation = UINT64_MAX;
  assert(hci_le_bond_journal_save(&journal, &store) == -EOVERFLOW &&
         model.writes == writes);
  assert(!hci_le_bond_journal_uninitialize(&journal));
  assert(!hci_le_bond_store_uninitialize(&store));
  assert(!hci_le_bond_store_uninitialize(&restored));
}

static void integrity_replay_and_rollback(void)
{
  const uint8_t key[HCI_LE_BOND_JOURNAL_KEY_SIZE] =
    {0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68,
     0x69, 0x6a, 0x6b, 0x6c, 0x6d, 0x6e, 0x6f, 0x70};
  const uint8_t wrong_key[HCI_LE_BOND_JOURNAL_KEY_SIZE] =
    {0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78,
     0x79, 0x7a, 0x7b, 0x7c, 0x7d, 0x7e, 0x7f, 0x80};
  struct journal_model_s model;
  struct hci_le_bond_journal_s journal;
  struct hci_le_bond_store_s source;
  struct hci_le_bond_store_s target;
  setup_model(&model);
  initialize_empty_store(&source);
  add_record(&source, 0);
  initialize_journal(&journal, &model, key);
  assert(hci_le_bond_journal_load(&journal, &source) == -ENOENT);
  assert(!hci_le_bond_journal_save(&journal, &source));
  assert(!hci_le_bond_journal_uninitialize(&journal));
  uint8_t valid[HCI_LE_BOND_JOURNAL_SLOT_SIZE];
  memcpy(valid, model.slots[0], sizeof(valid));
  initialize_empty_store(&target);
  add_record(&target, 9);
  uint8_t marker[HCI_LE_BOND_IMAGE_SIZE];
  uint8_t after[HCI_LE_BOND_IMAGE_SIZE];
  serialize_store(&target, marker);

  initialize_journal(&journal, &model, wrong_key);
  assert(hci_le_bond_journal_load(&journal, &target) == -EPROTO);
  assert(!journal.loaded && !journal.busy);
  serialize_store(&target, after);
  assert(bytes_equal(marker, after, sizeof(marker)));
  assert(!hci_le_bond_journal_uninitialize(&journal));

  model.present[0] = true;
  model.present[1] = false;
  for (unsigned int byte = 0; byte < HCI_LE_BOND_JOURNAL_SLOT_SIZE; byte++)
    {
      for (unsigned int bit = 0; bit < 8; bit++)
        {
          memcpy(model.slots[0], valid, sizeof(valid));
          model.slots[0][byte] ^= (uint8_t)(1u << bit);
          initialize_journal(&journal, &model, key);
          assert(hci_le_bond_journal_load(&journal, &target) == -EPROTO);
          serialize_store(&target, after);
          assert(bytes_equal(marker, after, sizeof(marker)));
          assert(!hci_le_bond_journal_uninitialize(&journal));
        }
    }
  memcpy(model.slots[0], valid, sizeof(valid));
  initialize_journal(&journal, &model, key);
  assert(!hci_le_bond_journal_load(&journal, &target));
  assert(journal.active_slot == 0 && journal.generation == 1 &&
         record_count(&target) == 1);
  assert(!hci_le_bond_journal_save(&journal, &source));
  assert(journal.active_slot == 1 && journal.generation == 2);
  assert(!hci_le_bond_journal_uninitialize(&journal));

  memcpy(model.slots[0], model.slots[1], HCI_LE_BOND_JOURNAL_SLOT_SIZE);
  model.present[0] = true;
  model.present[1] = true;
  initialize_empty_store(&target);
  add_record(&target, 9);
  serialize_store(&target, marker);
  initialize_journal(&journal, &model, key);
  assert(hci_le_bond_journal_load(&journal, &target) == -EPROTO);
  assert(!journal.loaded);
  serialize_store(&target, after);
  assert(bytes_equal(marker, after, sizeof(marker)));
  assert(!hci_le_bond_journal_uninitialize(&journal));

  model.read_error[0] = -EIO;
  initialize_journal(&journal, &model, key);
  assert(hci_le_bond_journal_load(&journal, &target) == -EIO);
  assert(!journal.loaded);
  assert(!hci_le_bond_journal_uninitialize(&journal));
  model.read_error[0] = 0;

  setup_model(&model);
  initialize_empty_store(&source);
  memset(source.slots[0].record.peer_address, 0,
         sizeof(source.slots[0].record.peer_address));
  source.slots[0].record = make_record(0);
  source.slots[0].record.peer_address_type = 2;
  source.slots[0].valid = true;
  initialize_journal(&journal, &model, key);
  assert(hci_le_bond_journal_load(&journal, &source) == -ENOENT);
  assert(!hci_le_bond_journal_save(&journal, &source));
  assert(!hci_le_bond_journal_uninitialize(&journal));
  initialize_empty_store(&target);
  add_record(&target, 9);
  serialize_store(&target, marker);
  initialize_journal(&journal, &model, key);
  assert(hci_le_bond_journal_load(&journal, &target) == -EPROTO);
  assert(!journal.loaded);
  serialize_store(&target, after);
  assert(bytes_equal(marker, after, sizeof(marker)));
  assert(!hci_le_bond_journal_uninitialize(&journal));
  assert(!hci_le_bond_store_uninitialize(&source));
  assert(!hci_le_bond_store_uninitialize(&target));
}

static void signed_header_validation(void)
{
  const uint8_t key[HCI_LE_BOND_JOURNAL_KEY_SIZE] =
    {0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
     0x59, 0x5a, 0x5b, 0x5c, 0x5d, 0x5e, 0x5f, 0x60};
  struct journal_model_s model;
  struct hci_le_bond_journal_s signer;
  struct hci_le_bond_journal_s loader;
  struct hci_le_bond_store_s source;
  struct hci_le_bond_store_s target;
  setup_model(&model);
  initialize_empty_store(&source);
  add_record(&source, 0);
  initialize_journal(&signer, &model, key);
  assert(hci_le_bond_journal_load(&signer, &source) == -ENOENT);
  assert(!hci_le_bond_journal_save(&signer, &source));
  uint8_t valid[HCI_LE_BOND_JOURNAL_SLOT_SIZE];
  uint8_t mutated[HCI_LE_BOND_JOURNAL_SLOT_SIZE];
  memcpy(valid, model.slots[0], sizeof(valid));
  initialize_empty_store(&target);
  add_record(&target, 9);
  uint8_t marker[HCI_LE_BOND_IMAGE_SIZE];
  uint8_t after[HCI_LE_BOND_IMAGE_SIZE];
  serialize_store(&target, marker);

  for (unsigned int mutation = 0; mutation < 9; mutation++)
    {
      memcpy(mutated, valid, sizeof(mutated));
      switch (mutation)
        {
          case 0:
            mutated[0] ^= 1;
            break;
          case 1:
            mutated[4] = 2;
            break;
          case 2:
            mutated[5] = 2;
            break;
          case 3:
            mutated[6] = 0;
            mutated[7] = 1;
            break;
          case 4:
            mutated[8] = (uint8_t)(HCI_LE_BOND_IMAGE_SIZE - 1);
            break;
          case 5:
            mutated[10] = 1;
            break;
          case 6:
            memset(mutated + 12, 0, 8);
            break;
          case 7:
            move_ciphertext_to_zero_nonce(&signer, mutated);
            break;
          default:
            mutated[316] = 1;
            break;
        }
      refresh_slot_tag(&signer, mutated);
      memcpy(model.slots[0], mutated, sizeof(mutated));
      initialize_journal(&loader, &model, key);
      assert(hci_le_bond_journal_load(&loader, &target) == -EPROTO);
      assert(!loader.loaded);
      serialize_store(&target, after);
      assert(bytes_equal(marker, after, sizeof(marker)));
      assert(!hci_le_bond_journal_uninitialize(&loader));
    }
  assert(!hci_le_bond_journal_uninitialize(&signer));
  assert(!hci_le_bond_store_uninitialize(&source));
  assert(!hci_le_bond_store_uninitialize(&target));
}

static void clear_failure_recovery(void)
{
  const uint8_t key[HCI_LE_BOND_JOURNAL_KEY_SIZE] =
    {0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88,
     0x89, 0x8a, 0x8b, 0x8c, 0x8d, 0x8e, 0x8f, 0x90};
  struct journal_model_s model;
  struct hci_le_bond_journal_s journal;
  struct hci_le_bond_store_s store;
  struct hci_le_bond_store_s restored;
  setup_model(&model);
  initialize_empty_store(&store);
  add_record(&store, 0);
  initialize_journal(&journal, &model, key);
  assert(hci_le_bond_journal_load(&journal, &store) == -ENOENT);
  assert(!hci_le_bond_journal_save(&journal, &store));
  add_record(&store, 1);
  assert(!hci_le_bond_journal_save(&journal, &store));
  assert(journal.generation == 2 && journal.active_slot == 1);

  model.fail_next_write = true;
  model.partial_next_write = true;
  assert(hci_le_bond_journal_clear(&journal, &store) == -EIO);
  assert(record_count(&store) == 2 && journal.generation == 2 &&
         journal.active_slot == 1 && !journal.busy);
  initialize_empty_store(&restored);
  initialize_journal(&journal, &model, key);
  assert(!hci_le_bond_journal_load(&journal, &restored));
  assert(record_count(&restored) == 2 && journal.generation == 2 &&
         journal.active_slot == 1);
  assert(!hci_le_bond_journal_clear(&journal, &restored));
  assert(record_count(&restored) == 0 && journal.generation == 4 &&
         journal.active_slot == 1);

  add_record(&restored, 2);
  assert(!hci_le_bond_journal_save(&journal, &restored));
  model.fail_after_successes = 1;
  model.fail_next_write = true;
  model.partial_next_write = true;
  assert(hci_le_bond_journal_clear(&journal, &restored) == -EIO);
  assert(record_count(&restored) == 0 && journal.generation == 6 &&
         journal.active_slot == 1 && !journal.busy);
  initialize_journal(&journal, &model, key);
  assert(!hci_le_bond_journal_load(&journal, &restored));
  assert(record_count(&restored) == 0 && journal.generation == 6 &&
         journal.active_slot == 1);
  assert(!hci_le_bond_journal_clear(&journal, &restored));
  assert(record_count(&restored) == 0 && journal.generation == 8 &&
         journal.active_slot == 1);
  assert(!hci_le_bond_journal_uninitialize(&journal));
  assert(!hci_le_bond_store_uninitialize(&store));
  assert(!hci_le_bond_store_uninitialize(&restored));
}

int main(void)
{
  initialization_validation();
  generation_round_trip_and_clear();
  failure_recovery_and_rng();
  integrity_replay_and_rollback();
  signed_header_validation();
  clear_failure_recovery();
  puts("LE bond journal tests passed.");
  return 0;
}
