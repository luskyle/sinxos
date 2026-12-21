/****************************************************************************
 * drivers/bluetooth/hci_le_bond_store.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "smp_basic.h"

#define HCI_LE_BOND_SLOTS 4u
#define HCI_LE_BOND_KEY_SIZE 16u
#define HCI_LE_BOND_PAIRING_JUST_WORKS 1u
#define HCI_LE_BOND_PAIRING_NUMERIC_COMPARISON 2u
#define HCI_LE_BOND_PAIRING_PASSKEY_DISPLAY 3u
#define HCI_LE_BOND_PAIRING_PASSKEY_ENTRY 4u

#define HCI_LE_BOND_RECORD_IMAGE_SIZE 68u
#define HCI_LE_BOND_IMAGE_HEADER_SIZE 8u
#define HCI_LE_BOND_IMAGE_CHECKSUM_SIZE 4u
#define HCI_LE_BOND_IMAGE_SIZE \
  (HCI_LE_BOND_IMAGE_HEADER_SIZE + \
   HCI_LE_BOND_SLOTS * HCI_LE_BOND_RECORD_IMAGE_SIZE + \
   HCI_LE_BOND_IMAGE_CHECKSUM_SIZE)

struct hci_le_bond_record_s
{
  uint8_t peer_address_type; /* 0 public, 1 random. */
  uint8_t peer_address[6];   /* Connection address, wire order. */
  uint8_t identity_address_type; /* Valid when received_key_mask has ID. */
  uint8_t identity_address[6];
  uint8_t pairing_method;
  uint8_t encryption_key_size; /* 7..16. */
  uint8_t received_key_mask;   /* Identity/Signing bits only. */
  uint8_t ltk[HCI_LE_BOND_KEY_SIZE];
  uint8_t irk[HCI_LE_BOND_KEY_SIZE];
  uint8_t csrk[HCI_LE_BOND_KEY_SIZE];
};

struct hci_le_bond_slot_s
{
  bool valid;
  struct hci_le_bond_record_s record;
};

struct hci_le_bond_store_s
{
  struct hci_le_bond_store_s *identity;
  struct hci_le_bond_slot_s slots[HCI_LE_BOND_SLOTS];
};

/* Initialize fixed RAM storage. No platform storage is accessed. */
int hci_le_bond_store_initialize(struct hci_le_bond_store_s *store);

/* Erase all records while retaining the initialized store binding. */
int hci_le_bond_store_clear(struct hci_le_bond_store_s *store);

/* Validate and insert one peer record. Matching peer address type/bytes
 * replace the existing record in place; otherwise the first free slot is used.
 * A full store returns -ENOMEM without changing existing records. */
int hci_le_bond_store_put(struct hci_le_bond_store_s *store,
                          const struct hci_le_bond_record_s *record);

/* Copy one matching peer record into output. Missing peers return -ENOENT and
 * leave output unchanged. */
int hci_le_bond_store_find(
  const struct hci_le_bond_store_s *store, uint8_t peer_address_type,
  const uint8_t peer_address[6], struct hci_le_bond_record_s *output);

/* Erase one matching peer record and its resident key bytes. */
int hci_le_bond_store_remove(struct hci_le_bond_store_s *store,
                           uint8_t peer_address_type,
                           const uint8_t peer_address[6]);

/* Build the canonical portable image (versioned header, four fixed records and
 * a trailing CRC-32 for corruption detection). This checksum is not a keyed
 * authenticity tag and the key bytes are plaintext: a persistent backend must
 * provide atomic writes, confidentiality and authenticated storage. Output and
 * *output_length must not overlap; insufficient capacity writes nothing. */
int hci_le_bond_store_serialize(
  const struct hci_le_bond_store_s *store, uint8_t *output, size_t capacity,
  size_t *output_length);

/* Atomically replace RAM records from one exact-size canonical image. Bad
 * length, format, reserved bytes, record fields, empty slots or CRC leave the
 * existing store unchanged. */
int hci_le_bond_store_restore(struct hci_le_bond_store_s *store,
                              const uint8_t *image, size_t length);

/* Erase all resident records, keys and the store binding. */
int hci_le_bond_store_uninitialize(struct hci_le_bond_store_s *store);
