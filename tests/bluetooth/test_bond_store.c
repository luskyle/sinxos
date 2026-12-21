/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_le_bond_store.h"
#include "drivers/bluetooth/smp_initiator.h"

#define CHECKSUM_OFFSET \
  (HCI_LE_BOND_IMAGE_HEADER_SIZE + \
   HCI_LE_BOND_SLOTS * HCI_LE_BOND_RECORD_IMAGE_SIZE)
#define RECORD_PEER_TYPE 1u
#define RECORD_RESERVED 18u

static bool bytes_zero(const uint8_t *bytes, size_t length)
{
  for (size_t i = 0; i < length; i++)
    {
      if (bytes[i] != 0) return false;
    }
  return true;
}

static bool record_equal(const struct hci_le_bond_record_s *first,
                         const struct hci_le_bond_record_s *second)
{
  return first->peer_address_type == second->peer_address_type &&
         !memcmp(first->peer_address, second->peer_address, 6) &&
         first->identity_address_type == second->identity_address_type &&
         !memcmp(first->identity_address, second->identity_address, 6) &&
         first->pairing_method == second->pairing_method &&
         first->encryption_key_size == second->encryption_key_size &&
         first->received_key_mask == second->received_key_mask &&
         !memcmp(first->ltk, second->ltk, 16) &&
         !memcmp(first->irk, second->irk, 16) &&
         !memcmp(first->csrk, second->csrk, 16);
}

static unsigned int record_count(const struct hci_le_bond_store_s *store)
{
  unsigned int count = 0;
  for (unsigned int i = 0; i < HCI_LE_BOND_SLOTS; i++)
    {
      if (store->slots[i].valid) count++;
    }
  return count;
}

static struct hci_le_bond_record_s make_record(uint8_t index)
{
  struct hci_le_bond_record_s record;
  memset(&record, 0, sizeof(record));
  record.peer_address_type = (uint8_t)(index & 1u);
  for (unsigned int i = 0; i < 6; i++)
    {
      record.peer_address[i] = (uint8_t)(0x10u + index + i);
    }
  record.identity_address_type = (uint8_t)((index + 1u) & 1u);
  for (unsigned int i = 0; i < 6; i++)
    {
      record.identity_address[i] = (uint8_t)(0x20u + index + i);
    }
  record.pairing_method = HCI_LE_BOND_PAIRING_JUST_WORKS;
  record.encryption_key_size = 16;
  record.received_key_mask =
    SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  for (unsigned int i = 0; i < 16; i++)
    {
      record.ltk[i] = (uint8_t)(0x30u + index + i);
      record.irk[i] = (uint8_t)(0x50u + index + i);
      record.csrk[i] = (uint8_t)(0x70u + index + i);
    }
  return record;
}

static void set_key_mask(struct hci_le_bond_record_s *record, uint8_t mask)
{
  record->received_key_mask = mask;
  if ((mask & SMP_DIST_IDENTITY_KEY) == 0)
    {
      record->identity_address_type = 0;
      memset(record->identity_address, 0, sizeof(record->identity_address));
      memset(record->irk, 0, sizeof(record->irk));
    }
  if ((mask & SMP_DIST_SIGNING_KEY) == 0)
    {
      memset(record->csrk, 0, sizeof(record->csrk));
    }
}

static uint32_t crc32(const uint8_t *bytes, size_t length)
{
  uint32_t crc = 0xffffffffu;
  for (size_t i = 0; i < length; i++)
    {
      crc ^= bytes[i];
      for (unsigned int bit = 0; bit < 8; bit++)
        {
          crc = (crc & 1u) != 0 ? (crc >> 1) ^ 0xedb88320u : crc >> 1;
        }
    }
  return ~crc;
}

static void refresh_crc(uint8_t image[HCI_LE_BOND_IMAGE_SIZE])
{
  uint32_t crc = crc32(image, CHECKSUM_OFFSET);
  image[CHECKSUM_OFFSET] = (uint8_t)crc;
  image[CHECKSUM_OFFSET + 1] = (uint8_t)(crc >> 8);
  image[CHECKSUM_OFFSET + 2] = (uint8_t)(crc >> 16);
  image[CHECKSUM_OFFSET + 3] = (uint8_t)(crc >> 24);
}

static void serialize(const struct hci_le_bond_store_s *store,
                      uint8_t image[HCI_LE_BOND_IMAGE_SIZE])
{
  size_t length = 0;
  assert(!hci_le_bond_store_serialize(store, image, HCI_LE_BOND_IMAGE_SIZE,
                                      &length));
  assert(length == HCI_LE_BOND_IMAGE_SIZE);
}

static void expect_restore_rejected(
  struct hci_le_bond_store_s *store,
  const uint8_t image[HCI_LE_BOND_IMAGE_SIZE],
  const uint8_t before[HCI_LE_BOND_IMAGE_SIZE])
{
  assert(hci_le_bond_store_restore(store, image,
                                   HCI_LE_BOND_IMAGE_SIZE) == -EPROTO);
  uint8_t after[HCI_LE_BOND_IMAGE_SIZE];
  serialize(store, after);
  assert(!memcmp(before, after, sizeof(after)));
}

static void initialization_validation_and_clear(void)
{
  struct hci_le_bond_store_s store;
  memset(&store, 0, sizeof(store));
  assert(HCI_LE_BOND_PAIRING_JUST_WORKS ==
         HCI_SMP_INITIATOR_METHOD_JUST_WORKS);
  assert(HCI_LE_BOND_PAIRING_NUMERIC_COMPARISON ==
         HCI_SMP_INITIATOR_METHOD_NUMERIC_COMPARISON);
  assert(hci_le_bond_store_initialize(NULL) == -EINVAL);
  assert(!hci_le_bond_store_initialize(&store) && store.identity == &store);
  assert(hci_le_bond_store_initialize(&store) == -EINVAL);
  assert(hci_le_bond_store_clear(NULL) == -ENODEV);
  assert(hci_le_bond_store_uninitialize(NULL) == -ENODEV);
  assert(hci_le_bond_store_put(NULL, NULL) == -ENODEV);
  assert(hci_le_bond_store_find(NULL, 0, NULL, NULL) == -ENODEV);
  assert(hci_le_bond_store_remove(NULL, 0, NULL) == -ENODEV);
  assert(hci_le_bond_store_restore(NULL, NULL, 0) == -ENODEV);
  assert(hci_le_bond_store_put(&store, NULL) == -EINVAL);

  struct hci_le_bond_record_s record = make_record(0);
  assert(!hci_le_bond_store_put(&store, &record) &&
         record_count(&store) == 1 && bytes_zero(
                                                 (const uint8_t *)&store.slots[1],
                                                 sizeof(store.slots[1])));
  assert(!hci_le_bond_store_clear(&store) && record_count(&store) == 0 &&
         bytes_zero((const uint8_t *)store.slots, sizeof(store.slots)) &&
         store.identity == &store);
  assert(!hci_le_bond_store_put(&store, &record));
  assert(!hci_le_bond_store_uninitialize(&store));
  assert(bytes_zero((const uint8_t *)&store, sizeof(store)));
  assert(hci_le_bond_store_uninitialize(&store) == -ENODEV);
}

static void record_validation(void)
{
  struct hci_le_bond_store_s store;
  memset(&store, 0, sizeof(store));
  assert(!hci_le_bond_store_initialize(&store));
  struct hci_le_bond_record_s record = make_record(0);
  record.peer_address_type = 2;
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL);
  record = make_record(0);
  record.pairing_method = 0;
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL);
  record.pairing_method = 3;
  assert(!hci_le_bond_store_put(&store, &record));
  record.pairing_method = 4;
  assert(!hci_le_bond_store_put(&store, &record));
  assert(!hci_le_bond_store_clear(&store));
  record.pairing_method = 5;
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL);
  record = make_record(0);
  record.encryption_key_size = 6;
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL);
  record.encryption_key_size = 17;
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL);
  record = make_record(0);
  set_key_mask(&record, SMP_DIST_ENCRYPTION_KEY);
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL);
  set_key_mask(&record, SMP_DIST_LINK_KEY);
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL);
  set_key_mask(&record, 0x80);
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL);
  record = make_record(0);
  set_key_mask(&record, SMP_DIST_SIGNING_KEY);
  record.identity_address_type = 1;
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL);
  record.identity_address_type = 0;
  record.identity_address[0] = 1;
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL);
  record.identity_address[0] = 0;
  record.irk[0] = 1;
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL);
  memset(record.irk, 0, sizeof(record.irk));
  assert(!hci_le_bond_store_put(&store, &record) &&
         record_count(&store) == 1);
  assert(!hci_le_bond_store_clear(&store));
  record = make_record(0);
  set_key_mask(&record, SMP_DIST_IDENTITY_KEY);
  record.csrk[0] = 1;
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL);
  memset(record.csrk, 0, sizeof(record.csrk));
  assert(!hci_le_bond_store_put(&store, &record));
  record = make_record(0);
  set_key_mask(&record, SMP_DIST_IDENTITY_KEY);
  record.identity_address_type = 2;
  assert(hci_le_bond_store_put(&store, &record) == -EINVAL &&
         record_count(&store) == 1);
  assert(!hci_le_bond_store_uninitialize(&store));
}

static void lookup_update_remove_and_capacity(void)
{
  struct hci_le_bond_store_s store;
  memset(&store, 0, sizeof(store));
  assert(!hci_le_bond_store_initialize(&store));
  struct hci_le_bond_record_s records[HCI_LE_BOND_SLOTS];
  for (unsigned int i = 0; i < HCI_LE_BOND_SLOTS; i++)
    {
      records[i] = make_record((uint8_t)i);
      records[i].peer_address_type = 1;
      records[i].peer_address[0] = (uint8_t)(0x80u + i);
      assert(!hci_le_bond_store_put(&store, &records[i]));
    }
  assert(record_count(&store) == HCI_LE_BOND_SLOTS);
  for (unsigned int i = 0; i < HCI_LE_BOND_SLOTS; i++)
    {
      struct hci_le_bond_record_s found;
      memset(&found, 0xa5, sizeof(found));
      assert(!hci_le_bond_store_find(&store, 1, records[i].peer_address,
                                     &found) &&
             record_equal(&found, &records[i]));
      assert(hci_le_bond_store_find(&store, 0, records[i].peer_address,
                                     &found) == -ENOENT);
    }

  struct hci_le_bond_record_s updated = records[1];
  updated.pairing_method = HCI_LE_BOND_PAIRING_NUMERIC_COMPARISON;
  updated.csrk[0] ^= 0x5a;
  assert(!hci_le_bond_store_put(&store, &updated) &&
         record_count(&store) == HCI_LE_BOND_SLOTS);
  struct hci_le_bond_record_s found;
  assert(!hci_le_bond_store_find(&store, 1, updated.peer_address, &found) &&
         record_equal(&found, &updated));
  struct hci_le_bond_record_s invalid = updated;
  invalid.encryption_key_size = 0;
  assert(hci_le_bond_store_put(&store, &invalid) == -EINVAL &&
         !hci_le_bond_store_find(&store, 1, updated.peer_address, &found) &&
         record_equal(&found, &updated));

  struct hci_le_bond_record_s extra = make_record(4);
  extra.peer_address_type = 1;
  extra.peer_address[0] = 0x99;
  uint8_t before[HCI_LE_BOND_IMAGE_SIZE];
  uint8_t after[HCI_LE_BOND_IMAGE_SIZE];
  serialize(&store, before);
  assert(hci_le_bond_store_put(&store, &extra) == -ENOMEM);
  serialize(&store, after);
  assert(!memcmp(before, after, sizeof(before)));

  memset(&found, 0xa5, sizeof(found));
  const uint8_t missing[6] = {0xee, 1, 2, 3, 4, 5};
  assert(hci_le_bond_store_find(&store, 1, missing, &found) == -ENOENT &&
         found.peer_address_type == 0xa5 && found.ltk[0] == 0xa5);
  assert(hci_le_bond_store_remove(&store, 0, records[2].peer_address) ==
         -ENOENT);
  assert(hci_le_bond_store_remove(&store, 1, missing) == -ENOENT);
  assert(!hci_le_bond_store_remove(&store, 1, records[2].peer_address) &&
         record_count(&store) == 3);
  assert(bytes_zero((const uint8_t *)&store.slots[2],
                    sizeof(store.slots[2])));
  assert(!hci_le_bond_store_put(&store, &extra) &&
         record_count(&store) == HCI_LE_BOND_SLOTS &&
         !hci_le_bond_store_find(&store, 1, extra.peer_address, &found));
  assert(hci_le_bond_store_find(&store, 2, extra.peer_address, &found) ==
         -EINVAL);
  assert(hci_le_bond_store_find(&store, 1, NULL, &found) == -EINVAL);
  assert(hci_le_bond_store_find(&store, 1, extra.peer_address, NULL) ==
         -EINVAL);
  assert(hci_le_bond_store_find(&store, 1, extra.peer_address,
                                &store.slots[0].record) == -EINVAL);
  assert(hci_le_bond_store_remove(&store, 2, extra.peer_address) == -EINVAL);
  assert(hci_le_bond_store_remove(&store, 1, NULL) == -EINVAL);
  assert(!hci_le_bond_store_uninitialize(&store));
}

static void serialization_and_restore(void)
{
  struct hci_le_bond_store_s source;
  struct hci_le_bond_store_s target;
  memset(&source, 0, sizeof(source));
  memset(&target, 0, sizeof(target));
  assert(!hci_le_bond_store_initialize(&source));
  assert(!hci_le_bond_store_initialize(&target));
  struct hci_le_bond_record_s first = make_record(0);
  struct hci_le_bond_record_s second = make_record(1);
  struct hci_le_bond_record_s third = make_record(2);
  first.peer_address_type = 1;
  second.peer_address_type = 1;
  third.peer_address_type = 0;
  first.peer_address[0] = 0x91;
  second.peer_address[0] = 0x92;
  third.peer_address[0] = 0x93;
  assert(!hci_le_bond_store_put(&source, &first));
  assert(!hci_le_bond_store_put(&source, &second));
  assert(!hci_le_bond_store_put(&source, &third));
  assert(!hci_le_bond_store_remove(&source, 1, second.peer_address));
  uint8_t image[HCI_LE_BOND_IMAGE_SIZE];
  size_t length = 99;
  assert(!hci_le_bond_store_serialize(&source, image, sizeof(image), &length) &&
         length == sizeof(image));
  assert(image[0] == 'S' && image[1] == 'X' && image[2] == 'B' &&
         image[3] == 'T' && image[4] == 1 && image[5] == HCI_LE_BOND_SLOTS &&
         image[6] == HCI_LE_BOND_RECORD_IMAGE_SIZE && image[7] == 0);
  assert(image[HCI_LE_BOND_IMAGE_HEADER_SIZE] == 1);
  assert(bytes_zero(image + HCI_LE_BOND_IMAGE_HEADER_SIZE +
                      HCI_LE_BOND_RECORD_IMAGE_SIZE,
                    HCI_LE_BOND_RECORD_IMAGE_SIZE));
  assert(image[HCI_LE_BOND_IMAGE_HEADER_SIZE +
               2u * HCI_LE_BOND_RECORD_IMAGE_SIZE] == 1);
  assert(bytes_zero(image + HCI_LE_BOND_IMAGE_HEADER_SIZE +
                      RECORD_RESERVED,
                    2));
  uint32_t checksum = (uint32_t)image[CHECKSUM_OFFSET] |
    ((uint32_t)image[CHECKSUM_OFFSET + 1] << 8) |
    ((uint32_t)image[CHECKSUM_OFFSET + 2] << 16) |
    ((uint32_t)image[CHECKSUM_OFFSET + 3] << 24);
  assert(checksum == crc32(image, CHECKSUM_OFFSET));
  refresh_crc(image);

  uint8_t small[HCI_LE_BOND_IMAGE_SIZE - 1];
  memset(small, 0xa5, sizeof(small));
  length = 77;
  assert(hci_le_bond_store_serialize(&source, small, sizeof(small), &length) ==
         -ENOSPC && length == 77 && small[0] == 0xa5);
  assert(hci_le_bond_store_serialize(NULL, image, sizeof(image), &length) ==
         -ENODEV);
  assert(hci_le_bond_store_serialize(&source, NULL, sizeof(image), &length) ==
         -EINVAL);
  assert(hci_le_bond_store_serialize(&source, image, sizeof(image), NULL) ==
         -EINVAL);
  size_t overlap[2] = {0, 0};
  assert(hci_le_bond_store_serialize(
           &source, (uint8_t *)&overlap[0], HCI_LE_BOND_IMAGE_SIZE,
           &overlap[0]) == -EINVAL);
  assert(hci_le_bond_store_serialize(&source, (uint8_t *)&source,
                                     HCI_LE_BOND_IMAGE_SIZE, &length) ==
         -EINVAL);
  assert(hci_le_bond_store_serialize(&source, image, HCI_LE_BOND_IMAGE_SIZE,
                                     (size_t *)(void *)&source) == -EINVAL);

  assert(!hci_le_bond_store_put(&target, &first));
  uint8_t before[HCI_LE_BOND_IMAGE_SIZE];
  serialize(&target, before);
  uint8_t bad[HCI_LE_BOND_IMAGE_SIZE];
  memcpy(bad, image, sizeof(bad));
  assert(hci_le_bond_store_restore(&target, NULL,
                                   HCI_LE_BOND_IMAGE_SIZE) == -EPROTO);
  assert(hci_le_bond_store_restore(&target, bad,
                                   HCI_LE_BOND_IMAGE_SIZE - 1) == -EPROTO);
  assert(hci_le_bond_store_restore(&target, bad,
                                   HCI_LE_BOND_IMAGE_SIZE + 1) == -EPROTO);
  bad[0] ^= 1;
  expect_restore_rejected(&target, bad, before);
  memcpy(bad, image, sizeof(bad));
  bad[4] = 2;
  refresh_crc(bad);
  expect_restore_rejected(&target, bad, before);
  memcpy(bad, image, sizeof(bad));
  bad[5] = 3;
  refresh_crc(bad);
  expect_restore_rejected(&target, bad, before);
  memcpy(bad, image, sizeof(bad));
  bad[6] = HCI_LE_BOND_RECORD_IMAGE_SIZE + 1;
  refresh_crc(bad);
  expect_restore_rejected(&target, bad, before);

  for (size_t i = 0; i < CHECKSUM_OFFSET; i++)
    {
      for (unsigned int bit = 0; bit < 8; bit++)
        {
          memcpy(bad, image, sizeof(bad));
          bad[i] ^= (uint8_t)(1u << bit);
          expect_restore_rejected(&target, bad, before);
        }
    }
  for (unsigned int bit = 0; bit < 32; bit++)
    {
      memcpy(bad, image, sizeof(bad));
      bad[CHECKSUM_OFFSET + bit / 8u] ^= (uint8_t)(1u << (bit % 8u));
      expect_restore_rejected(&target, bad, before);
    }

  memcpy(bad, image, sizeof(bad));
  bad[HCI_LE_BOND_IMAGE_HEADER_SIZE] = 2;
  refresh_crc(bad);
  expect_restore_rejected(&target, bad, before);
  memcpy(bad, image, sizeof(bad));
  bad[HCI_LE_BOND_IMAGE_HEADER_SIZE + RECORD_RESERVED] = 1;
  refresh_crc(bad);
  expect_restore_rejected(&target, bad, before);
  memcpy(bad, image, sizeof(bad));
  bad[HCI_LE_BOND_IMAGE_HEADER_SIZE + RECORD_PEER_TYPE] = 2;
  refresh_crc(bad);
  expect_restore_rejected(&target, bad, before);
  memcpy(bad, image, sizeof(bad));
  bad[HCI_LE_BOND_IMAGE_HEADER_SIZE + HCI_LE_BOND_RECORD_IMAGE_SIZE + 1u] = 1;
  refresh_crc(bad);
  expect_restore_rejected(&target, bad, before);

  assert(!hci_le_bond_store_restore(&target, image, sizeof(image)));
  uint8_t restored[HCI_LE_BOND_IMAGE_SIZE];
  serialize(&target, restored);
  assert(!memcmp(image, restored, sizeof(image)) &&
         record_count(&target) == 2);
  struct hci_le_bond_record_s found;
  assert(!hci_le_bond_store_find(&target, first.peer_address_type,
                                 first.peer_address, &found) &&
         record_equal(&found, &first));
  assert(!hci_le_bond_store_find(&target, third.peer_address_type,
                                 third.peer_address, &found) &&
         record_equal(&found, &third));
  assert(hci_le_bond_store_find(&target, second.peer_address_type,
                                 second.peer_address, &found) == -ENOENT);
  assert(!hci_le_bond_store_uninitialize(&source));
  assert(!hci_le_bond_store_uninitialize(&target));
}

int main(void)
{
  initialization_validation_and_clear();
  record_validation();
  lookup_update_remove_and_capacity();
  serialization_and_restore();
  puts("LE bond store tests passed.");
  return 0;
}
