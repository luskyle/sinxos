/****************************************************************************
 * drivers/bluetooth/hci_le_bond_vfs.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/string.h"
#include "hci_le_bond_vfs.h"

#define HCI_LE_BOND_VFS_SUFFIX_SIZE 13u /* "/btbond0.bin" plus NUL. */

static const char g_suffix[HCI_LE_BOND_JOURNAL_SLOTS]
                          [HCI_LE_BOND_VFS_SUFFIX_SIZE] =
{
  "/btbond0.bin",
  "/btbond1.bin",
};

static bool valid(const struct hci_le_bond_vfs_s *vfs)
{
  return vfs != NULL && vfs->identity == vfs;
}

static bool directory_valid(const char *directory, size_t *length)
{
  size_t size = 0;
  while (size < HCI_LE_BOND_VFS_PATH_MAX && directory[size] != '\0')
    {
      size++;
    }
  if (size == 0 || size >= HCI_LE_BOND_VFS_PATH_MAX ||
      directory[0] != '/' || directory[size - 1] == '/' ||
      size > HCI_LE_BOND_VFS_PATH_MAX - HCI_LE_BOND_VFS_SUFFIX_SIZE)
    {
      return false;
    }
  size_t segment = 1;
  for (size_t i = 1; i <= size; i++)
    {
      if (directory[i] != '/' && directory[i] != '\0')
        {
          continue;
        }
      size_t segment_length = i - segment;
      if (segment_length == 0 ||
          (segment_length == 1 && directory[segment] == '.') ||
          (segment_length == 2 && directory[segment] == '.' &&
           directory[segment + 1] == '.'))
        {
          return false;
        }
      segment = i + 1;
    }
  *length = size;
  return true;
}

int hci_le_bond_vfs_initialize(struct hci_le_bond_vfs_s *vfs,
                               const char *directory)
{
  size_t length;
  if (vfs == NULL || directory == NULL || vfs->identity != NULL ||
      !directory_valid(directory, &length))
    {
      return -EINVAL;
    }
  memset(vfs, 0, sizeof(*vfs));
  for (unsigned int slot = 0; slot < HCI_LE_BOND_JOURNAL_SLOTS; slot++)
    {
      memcpy(vfs->paths[slot], directory, length);
      memcpy(vfs->paths[slot] + length, g_suffix[slot],
             HCI_LE_BOND_VFS_SUFFIX_SIZE);
    }
  vfs->identity = vfs;
  return 0;
}

static int normalize(int result)
{
  return result == 0 ? 0 : result < 0 ? result : -EIO;
}

static int vfs_read(void *argument, unsigned int slot, uint8_t *buffer,
                    size_t length)
{
  struct hci_le_bond_vfs_s *vfs = argument;
  if (!valid(vfs) || slot >= HCI_LE_BOND_JOURNAL_SLOTS || buffer == NULL ||
      length != HCI_LE_BOND_JOURNAL_SLOT_SIZE)
    {
      return -EINVAL;
    }
  struct file file;
  memset(&file, 0, sizeof(file));
  int ret = normalize(file_open(&file, vfs->paths[slot],
                                O_RDONLY | O_NOFOLLOW));
  if (ret < 0)
    {
      return ret;
    }
  memset(buffer, 0, length);
  size_t total = 0;
  while (total < length)
    {
      ssize_t count = file_read(&file, buffer + total, length - total);
      if (count < 0)
        {
          ret = (int)count;
          break;
        }
      if (count == 0)
        {
          break;
        }
      if ((size_t)count > length - total)
        {
          ret = -EPROTO;
          break;
        }
      total += (size_t)count;
    }
  if (ret == 0 && total == length)
    {
      uint8_t extra;
      ssize_t count = file_read(&file, &extra, 1);
      if (count < 0)
        {
          ret = (int)count;
        }
      else if (count > 0)
        {
          memset(buffer, 0, length);
        }
    }
  if (ret == 0)
    {
      ret = normalize(file_close(&file));
    }
  else
    {
      (void)file_close(&file);
    }
  return ret;
}

static int vfs_write(void *argument, unsigned int slot,
                     const uint8_t *buffer, size_t length)
{
  struct hci_le_bond_vfs_s *vfs = argument;
  if (!valid(vfs) || slot >= HCI_LE_BOND_JOURNAL_SLOTS || buffer == NULL ||
      length != HCI_LE_BOND_JOURNAL_SLOT_SIZE)
    {
      return -EINVAL;
    }
  struct file file;
  memset(&file, 0, sizeof(file));
  int ret = normalize(file_open(&file, vfs->paths[slot],
                                O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW,
                                0600));
  if (ret < 0)
    {
      return ret;
    }
  size_t total = 0;
  while (total < length)
    {
      ssize_t count = file_write(&file, buffer + total, length - total);
      if (count < 0)
        {
          ret = (int)count;
          break;
        }
      if (count == 0 || (size_t)count > length - total)
        {
          ret = count == 0 ? -EIO : -EPROTO;
          break;
        }
      total += (size_t)count;
    }
  if (ret == 0)
    {
      ret = normalize(file_fsync(&file));
    }
  int close_ret = normalize(file_close(&file));
  return ret < 0 ? ret : close_ret;
}

static const struct hci_le_bond_journal_ops_s g_vfs_ops =
{
  vfs_read,
  vfs_write,
};

const struct hci_le_bond_journal_ops_s *hci_le_bond_vfs_ops(
  const struct hci_le_bond_vfs_s *vfs)
{
  return valid(vfs) ? &g_vfs_ops : NULL;
}

int hci_le_bond_vfs_uninitialize(struct hci_le_bond_vfs_s *vfs)
{
  if (!valid(vfs))
    {
      return -ENODEV;
    }
  memset(vfs, 0, sizeof(*vfs));
  return 0;
}
