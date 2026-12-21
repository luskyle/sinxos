/****************************************************************************
 * drivers/bluetooth/hci_le_bond_vfs.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"
#include "hci_le_bond_journal.h"

#define HCI_LE_BOND_VFS_PATH_MAX 128u

struct hci_le_bond_vfs_s
{
  struct hci_le_bond_vfs_s *identity;
  char paths[HCI_LE_BOND_JOURNAL_SLOTS][HCI_LE_BOND_VFS_PATH_MAX];
};

/* Bind two fixed slot paths beneath one already-existing absolute directory.
 * The directory must not end in '/', contain empty or dot segments, or make
 * either path exceed the fixed buffer. No filesystem or hardware access occurs
 * here; the directory is not mounted or created and no file is opened.
 */
int hci_le_bond_vfs_initialize(struct hci_le_bond_vfs_s *vfs,
                               const char *directory);

/* Return the two-slot journal callbacks bound to vfs, or NULL when unbound. */
const struct hci_le_bond_journal_ops_s *hci_le_bond_vfs_ops(
  const struct hci_le_bond_vfs_s *vfs);

/* Forget both paths. No file descriptor is retained or closed. */
int hci_le_bond_vfs_uninitialize(struct hci_le_bond_vfs_s *vfs);
