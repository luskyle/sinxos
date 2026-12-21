/****************************************************************************
 * drivers/bluetooth/hci_le_bond_store.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_le_bond_store.h"

#define HCI_LE_BOND_VERSION 1u
#define HCI_LE_BOND_RECORD_PRESENT 0u
#define HCI_LE_BOND_RECORD_PEER_TYPE 1u
#define HCI_LE_BOND_RECORD_PEER_ADDRESS 2u
#define HCI_LE_BOND_RECORD_IDENTITY_TYPE 8u
#define HCI_LE_BOND_RECORD_IDENTITY_ADDRESS 9u
#define HCI_LE_BOND_RECORD_METHOD 15u
#define HCI_LE_BOND_RECORD_KEY_SIZE 16u
#define HCI_LE_BOND_RECORD_KEY_MASK 17u
#define HCI_LE_BOND_RECORD_RESERVED 18u
#define HCI_LE_BOND_RECORD_LTK 20u
#define HCI_LE_BOND_RECORD_IRK 36u
#define HCI_LE_BOND_RECORD_CSRK 52u
#define HCI_LE_BOND_IMAGE_CHECKSUM \
  (HCI_LE_BOND_IMAGE_HEADER_SIZE + \
   HCI_LE_BOND_SLOTS * HCI_LE_BOND_RECORD_IMAGE_SIZE)
#define HCI_LE_BOND_ALLOWED_KEYS \
  (SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY)

static bool valid(const struct hci_le_bond_store_s *store)
{
  return store != NULL && store->identity == store;
}

static bool wraps(const void *pointer, size_t length)
{
  return (uintptr_t)pointer > UINTPTR_MAX - length;
}

static bool overlaps(const void *first, size_t first_length,
                     const void *second, size_t second_length)
{
  return (uintptr_t)first < (uintptr_t)second + second_length &&
         (uintptr_t)second < (uintptr_t)first + first_length;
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

static uint32_t little32(const uint8_t *bytes)
{
  return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
         ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static void put_le32(uint8_t *bytes, uint32_t value)
{
  bytes[0] = (uint8_t)value;
  bytes[1] = (uint8_t)(value >> 8);
  bytes[2] = (uint8_t)(value >> 16);
  bytes[3] = (uint8_t)(value >> 24);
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

static bool record_valid(const struct hci_le_bond_record_s *record)
{
  if (record == NULL || record->peer_address_type > 1 ||
      record->pairing_method < HCI_LE_BOND_PAIRING_JUST_WORKS ||
      record->pairing_method > HCI_LE_BOND_PAIRING_NUMERIC_COMPARISON ||
      record->encryption_key_size < SMP_MIN_ENCRYPTION_KEY_SIZE ||
      record->encryption_key_size > SMP_MAX_ENCRYPTION_KEY_SIZE ||
      (record->received_key_mask & (uint8_t)~HCI_LE_BOND_ALLOWED_KEYS) != 0)
    {
      return false;
    }
  if ((record->received_key_mask & SMP_DIST_IDENTITY_KEY) == 0)
    {
      if (record->identity_address_type != 0 ||
          !all_zero(record->identity_address, 6) ||
          !all_zero(record->irk, sizeof(record->irk)))
        {
          return false;
        }
    }
  else if (record->identity_address_type > 1)
    {
      return false;
    }
  return (record->received_key_mask & SMP_DIST_SIGNING_KEY) != 0 ||
         all_zero(record->csrk, sizeof(record->csrk));
}

static int find_slot(const struct hci_le_bond_store_s *store,
                     uint8_t peer_address_type, const uint8_t *peer_address)
{
  for (unsigned int i = 0; i < HCI_LE_BOND_SLOTS; i++)
    {
      const struct hci_le_bond_record_s *record = &store->slots[i].record;
      if (store->slots[i].valid &&
          record->peer_address_type == peer_address_type &&
          !memcmp(record->peer_address, peer_address, 6))
        {
          return (int)i;
        }
    }
  return -1;
}

int hci_le_bond_store_initialize(struct hci_le_bond_store_s *store)
{
  if (store == NULL || store->identity != NULL)
    {
      return -EINVAL;
    }
  memset(store, 0, sizeof(*store));
  store->identity = store;
  return 0;
}

int hci_le_bond_store_clear(struct hci_le_bond_store_s *store)
{
  if (!valid(store))
    {
      return -ENODEV;
    }
  secure_zero(store->slots, sizeof(store->slots));
  return 0;
}

int hci_le_bond_store_put(struct hci_le_bond_store_s *store,
                          const struct hci_le_bond_record_s *record)
{
  if (!valid(store))
    {
      return -ENODEV;
    }
  if (!record_valid(record))
    {
      return -EINVAL;
    }
  struct hci_le_bond_record_s copy = *record;
  int index = find_slot(store, copy.peer_address_type,
                        copy.peer_address);
  if (index < 0)
    {
      for (unsigned int i = 0; i < HCI_LE_BOND_SLOTS; i++)
        {
          if (!store->slots[i].valid)
            {
              index = (int)i;
              break;
            }
        }
    }
  if (index < 0)
    {
      secure_zero(&copy, sizeof(copy));
      return -ENOMEM;
    }
  secure_zero(&store->slots[index], sizeof(store->slots[index]));
  store->slots[index].record = copy;
  store->slots[index].valid = true;
  secure_zero(&copy, sizeof(copy));
  return 0;
}

int hci_le_bond_store_find(
  const struct hci_le_bond_store_s *store, uint8_t peer_address_type,
  const uint8_t peer_address[6], struct hci_le_bond_record_s *output)
{
  if (!valid(store))
    {
      return -ENODEV;
    }
  if (peer_address == NULL || output == NULL || peer_address_type > 1 ||
      overlaps(output, sizeof(*output), store, sizeof(*store)))
    {
      return -EINVAL;
    }
  int index = find_slot(store, peer_address_type, peer_address);
  if (index < 0)
    {
      return -ENOENT;
    }
  *output = store->slots[index].record;
  return 0;
}

int hci_le_bond_store_remove(struct hci_le_bond_store_s *store,
                           uint8_t peer_address_type,
                           const uint8_t peer_address[6])
{
  if (!valid(store))
    {
      return -ENODEV;
    }
  if (peer_address == NULL || peer_address_type > 1)
    {
      return -EINVAL;
    }
  int index = find_slot(store, peer_address_type, peer_address);
  if (index < 0)
    {
      return -ENOENT;
    }
  secure_zero(&store->slots[index], sizeof(store->slots[index]));
  return 0;
}

int hci_le_bond_store_serialize(
  const struct hci_le_bond_store_s *store, uint8_t *output, size_t capacity,
  size_t *output_length)
{
  if (!valid(store))
    {
      return -ENODEV;
    }
  if (output == NULL || output_length == NULL ||
      wraps(output, HCI_LE_BOND_IMAGE_SIZE) ||
      wraps(output_length, sizeof(*output_length)) ||
      overlaps(output, HCI_LE_BOND_IMAGE_SIZE, output_length,
               sizeof(*output_length)) ||
      overlaps(output_length, sizeof(*output_length), store, sizeof(*store)) ||
      overlaps(output, HCI_LE_BOND_IMAGE_SIZE, store, sizeof(*store)))
    {
      return -EINVAL;
    }
  if (capacity < HCI_LE_BOND_IMAGE_SIZE)
    {
      return -ENOSPC;
    }
  uint8_t image[HCI_LE_BOND_IMAGE_SIZE];
  memset(image, 0, sizeof(image));
  image[0] = 'S';
  image[1] = 'X';
  image[2] = 'B';
  image[3] = 'T';
  image[4] = HCI_LE_BOND_VERSION;
  image[5] = HCI_LE_BOND_SLOTS;
  image[6] = HCI_LE_BOND_RECORD_IMAGE_SIZE;
  image[7] = HCI_LE_BOND_RECORD_IMAGE_SIZE >> 8;
  for (unsigned int i = 0; i < HCI_LE_BOND_SLOTS; i++)
    {
      if (!store->slots[i].valid)
        {
          continue;
        }
      const struct hci_le_bond_record_s *record = &store->slots[i].record;
      uint8_t *entry = image + HCI_LE_BOND_IMAGE_HEADER_SIZE +
        i * HCI_LE_BOND_RECORD_IMAGE_SIZE;
      entry[HCI_LE_BOND_RECORD_PRESENT] = 1;
      entry[HCI_LE_BOND_RECORD_PEER_TYPE] = record->peer_address_type;
      memcpy(entry + HCI_LE_BOND_RECORD_PEER_ADDRESS, record->peer_address,
             6);
      entry[HCI_LE_BOND_RECORD_IDENTITY_TYPE] = record->identity_address_type;
      memcpy(entry + HCI_LE_BOND_RECORD_IDENTITY_ADDRESS,
             record->identity_address, 6);
      entry[HCI_LE_BOND_RECORD_METHOD] = record->pairing_method;
      entry[HCI_LE_BOND_RECORD_KEY_SIZE] = record->encryption_key_size;
      entry[HCI_LE_BOND_RECORD_KEY_MASK] = record->received_key_mask;
      memcpy(entry + HCI_LE_BOND_RECORD_LTK, record->ltk,
             HCI_LE_BOND_KEY_SIZE);
      memcpy(entry + HCI_LE_BOND_RECORD_IRK, record->irk,
             HCI_LE_BOND_KEY_SIZE);
      memcpy(entry + HCI_LE_BOND_RECORD_CSRK, record->csrk,
             HCI_LE_BOND_KEY_SIZE);
    }
  put_le32(image + HCI_LE_BOND_IMAGE_CHECKSUM,
           crc32(image, HCI_LE_BOND_IMAGE_CHECKSUM));
  memcpy(output, image, sizeof(image));
  *output_length = sizeof(image);
  secure_zero(image, sizeof(image));
  return 0;
}

int hci_le_bond_store_restore(struct hci_le_bond_store_s *store,
                              const uint8_t *image, size_t length)
{
  if (!valid(store))
    {
      return -ENODEV;
    }
  if (image == NULL || wraps(image, length) || length != HCI_LE_BOND_IMAGE_SIZE)
    {
      return -EPROTO;
    }
  if (image[0] != 'S' || image[1] != 'X' || image[2] != 'B' ||
      image[3] != 'T' || image[4] != HCI_LE_BOND_VERSION ||
      image[5] != HCI_LE_BOND_SLOTS ||
      ((uint16_t)image[6] | ((uint16_t)image[7] << 8)) !=
        HCI_LE_BOND_RECORD_IMAGE_SIZE ||
      little32(image + HCI_LE_BOND_IMAGE_CHECKSUM) !=
        crc32(image, HCI_LE_BOND_IMAGE_CHECKSUM))
    {
      return -EPROTO;
    }
  struct hci_le_bond_slot_s slots[HCI_LE_BOND_SLOTS];
  memset(slots, 0, sizeof(slots));
  int ret = 0;
  for (unsigned int i = 0; i < HCI_LE_BOND_SLOTS; i++)
    {
      const uint8_t *entry = image + HCI_LE_BOND_IMAGE_HEADER_SIZE +
        i * HCI_LE_BOND_RECORD_IMAGE_SIZE;
      if (entry[HCI_LE_BOND_RECORD_PRESENT] == 0)
        {
          if (!all_zero(entry, HCI_LE_BOND_RECORD_IMAGE_SIZE))
            {
              ret = -EPROTO;
              goto done;
            }
          continue;
        }
      if (entry[HCI_LE_BOND_RECORD_PRESENT] != 1 ||
          entry[HCI_LE_BOND_RECORD_RESERVED] != 0 ||
          entry[HCI_LE_BOND_RECORD_RESERVED + 1u] != 0)
        {
          ret = -EPROTO;
          goto done;
        }
      struct hci_le_bond_record_s record;
      memset(&record, 0, sizeof(record));
      record.peer_address_type = entry[HCI_LE_BOND_RECORD_PEER_TYPE];
      memcpy(record.peer_address,
             entry + HCI_LE_BOND_RECORD_PEER_ADDRESS, 6);
      record.identity_address_type =
        entry[HCI_LE_BOND_RECORD_IDENTITY_TYPE];
      memcpy(record.identity_address,
             entry + HCI_LE_BOND_RECORD_IDENTITY_ADDRESS, 6);
      record.pairing_method = entry[HCI_LE_BOND_RECORD_METHOD];
      record.encryption_key_size = entry[HCI_LE_BOND_RECORD_KEY_SIZE];
      record.received_key_mask = entry[HCI_LE_BOND_RECORD_KEY_MASK];
      memcpy(record.ltk, entry + HCI_LE_BOND_RECORD_LTK,
             HCI_LE_BOND_KEY_SIZE);
      memcpy(record.irk, entry + HCI_LE_BOND_RECORD_IRK,
             HCI_LE_BOND_KEY_SIZE);
      memcpy(record.csrk, entry + HCI_LE_BOND_RECORD_CSRK,
             HCI_LE_BOND_KEY_SIZE);
      if (!record_valid(&record))
        {
          secure_zero(&record, sizeof(record));
          ret = -EPROTO;
          goto done;
        }
      slots[i].valid = true;
      slots[i].record = record;
      secure_zero(&record, sizeof(record));
    }
  secure_zero(store->slots, sizeof(store->slots));
  memcpy(store->slots, slots, sizeof(slots));
done:
  secure_zero(slots, sizeof(slots));
  return ret;
}

int hci_le_bond_store_uninitialize(struct hci_le_bond_store_s *store)
{
  if (!valid(store))
    {
      return -ENODEV;
    }
  secure_zero(store, sizeof(*store));
  return 0;
}
