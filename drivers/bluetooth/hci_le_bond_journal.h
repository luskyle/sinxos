/****************************************************************************
 * drivers/bluetooth/hci_le_bond_journal.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "hci_le_bond_store.h"

#define HCI_LE_BOND_JOURNAL_SLOTS 2u
#define HCI_LE_BOND_JOURNAL_SLOT_SIZE 512u
#define HCI_LE_BOND_JOURNAL_VERSION 1u
#define HCI_LE_BOND_JOURNAL_KEY_SIZE 16u

typedef int (*hci_le_bond_journal_rng_fn)(void *argument,
                                          uint8_t *output, size_t length);

struct hci_le_bond_journal_ops_s
{
  /* Read one complete slot. Return zero only after filling length bytes, or
   * -ENOENT when the slot has never been committed or was erased. Other
   * negative values are storage errors and do not publish a fallback image.
   */
  int (*read)(void *argument, unsigned int slot, uint8_t *buffer,
              size_t length);

  /* Replace one complete slot. Return zero only after the medium has accepted
   * the durable update. On failure the slot may contain a partial image; the
   * previous generation in the other slot remains the recovery copy.
   */
  int (*write)(void *argument, unsigned int slot, const uint8_t *buffer,
               size_t length);
};

struct hci_le_bond_journal_config_s
{
  struct hci_le_bond_journal_ops_s ops;
  void *ops_argument;
  const uint8_t *wrapping_key; /* 16-byte platform root key; not retained. */
  hci_le_bond_journal_rng_fn rng;
  void *rng_argument;
};

struct hci_le_bond_journal_s
{
  struct hci_le_bond_journal_s *identity;
  struct hci_le_bond_journal_ops_s ops;
  void *ops_argument;
  hci_le_bond_journal_rng_fn rng;
  void *rng_argument;
  uint8_t encryption_key[HCI_LE_BOND_JOURNAL_KEY_SIZE];
  uint8_t authentication_key[HCI_LE_BOND_JOURNAL_KEY_SIZE];
  uint64_t generation;
  uint8_t active_slot;
  bool has_record;
  bool loaded;
  bool busy;
};

/* Derive separate encryption and authentication keys from one caller-supplied
 * 16-byte wrapping key and copy the storage/random callbacks. No storage is
 * accessed and the root key is not retained. An all-zero root key is rejected.
 */
int hci_le_bond_journal_initialize(
  struct hci_le_bond_journal_s *journal,
  const struct hci_le_bond_journal_config_s *config);

/* Scan both slots, authenticate before decrypting, validate the canonical
 * bond image and atomically restore the newest valid generation into store.
 * A power-interrupted write may be ignored when the other slot is valid. A
 * read I/O error, equal valid generations or two invalid images return an
 * error without changing store. If both slots are absent, mark the journal
 * loaded as empty and return -ENOENT so the caller may save an initial store.
 */
int hci_le_bond_journal_load(
  struct hci_le_bond_journal_s *journal,
  struct hci_le_bond_store_s *store);

/* Require a prior load, serialize store, encrypt and authenticate it with a
 * fresh 96-bit RNG nonce, and write the inactive slot with generation + 1.
 * Journal metadata changes only after the slot write succeeds. A failed write
 * leaves the prior generation selectable and may be retried in the same slot.
 */
int hci_le_bond_journal_save(
  struct hci_le_bond_journal_s *journal,
  const struct hci_le_bond_store_s *store);

/* Persist an authenticated empty store and return only after both slots have
 * been overwritten with empty generations, removing prior bond ciphertext from
 * the current two backing slots. Clear caller RAM only after the first empty
 * generation commits. If the second cleanup write fails, the journal remains
 * logically empty and the caller may call clear again to finish sanitizing.
 */
int hci_le_bond_journal_clear(
  struct hci_le_bond_journal_s *journal,
  struct hci_le_bond_store_s *store);

/* Erase derived keys, copied callbacks and journal metadata. */
int hci_le_bond_journal_uninitialize(
  struct hci_le_bond_journal_s *journal);
