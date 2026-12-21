/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "drivers/bluetooth/hci_le_bond_vfs.h"

struct fake_open_s
{
  int slot;
  bool active;
  size_t written;
};

struct fake_vfs_s
{
  uint8_t data[HCI_LE_BOND_JOURNAL_SLOTS]
               [HCI_LE_BOND_JOURNAL_SLOT_SIZE + 1];
  size_t length[HCI_LE_BOND_JOURNAL_SLOTS];
  bool exists[HCI_LE_BOND_JOURNAL_SLOTS];
  int open_error[HCI_LE_BOND_JOURNAL_SLOTS];
  int read_error[HCI_LE_BOND_JOURNAL_SLOTS];
  int write_error[HCI_LE_BOND_JOURNAL_SLOTS];
  int fsync_error[HCI_LE_BOND_JOURNAL_SLOTS];
  int close_error[HCI_LE_BOND_JOURNAL_SLOTS];
  size_t write_before_error[HCI_LE_BOND_JOURNAL_SLOTS];
  bool write_zero[HCI_LE_BOND_JOURNAL_SLOTS];
  size_t max_read_chunk;
  size_t max_write_chunk;
  struct fake_open_s opens[HCI_LE_BOND_JOURNAL_SLOTS];
  unsigned int open_calls;
  unsigned int read_calls;
  unsigned int write_calls;
  unsigned int fsync_calls;
  unsigned int close_calls;
  int last_open_flags[HCI_LE_BOND_JOURNAL_SLOTS];
  int last_open_mode[HCI_LE_BOND_JOURNAL_SLOTS];
};

static struct fake_vfs_s g_fs;

static void reset_filesystem(void)
{
  memset(&g_fs, 0, sizeof(g_fs));
}

static int path_slot(const char *path)
{
  if (strcmp(path, "/data/btbond0.bin") == 0)
    {
      return 0;
    }
  if (strcmp(path, "/data/btbond1.bin") == 0)
    {
      return 1;
    }
  return -1;
}

int file_open(struct file *file, const char *path, int oflags, ...)
{
  va_list arguments;
  va_start(arguments, oflags);
  int mode = (oflags & O_CREAT) != 0 ? va_arg(arguments, int) : 0;
  va_end(arguments);
  g_fs.open_calls++;
  int slot = path_slot(path);
  if (file == NULL || slot < 0)
    {
      return -ENOENT;
    }
  if (g_fs.open_error[slot] != 0)
    {
      return g_fs.open_error[slot];
    }
  if ((oflags & O_WRONLY) != 0)
    {
      if ((oflags & (O_CREAT | O_TRUNC | O_NOFOLLOW)) !=
          (O_CREAT | O_TRUNC | O_NOFOLLOW))
        {
          return -EINVAL;
        }
      g_fs.exists[slot] = true;
      g_fs.length[slot] = 0;
    }
  else if (!g_fs.exists[slot])
    {
      return -ENOENT;
    }
  memset(file, 0, sizeof(*file));
  memset(&g_fs.opens[slot], 0, sizeof(g_fs.opens[slot]));
  g_fs.opens[slot].slot = slot;
  g_fs.opens[slot].active = true;
  file->f_oflags = oflags;
  file->f_pos = 0;
  file->f_priv = &g_fs.opens[slot];
  g_fs.last_open_flags[slot] = oflags;
  g_fs.last_open_mode[slot] = mode;
  return 0;
}

ssize_t file_read(struct file *file, void *buffer, size_t length)
{
  struct fake_open_s *open = file->f_priv;
  int slot = open->slot;
  g_fs.read_calls++;
  if (g_fs.read_error[slot] != 0)
    {
      return g_fs.read_error[slot];
    }
  if ((size_t)file->f_pos >= g_fs.length[slot] || length == 0)
    {
      return 0;
    }
  size_t remaining = g_fs.length[slot] - (size_t)file->f_pos;
  if (length > remaining)
    {
      length = remaining;
    }
  if (g_fs.max_read_chunk != 0 && length > g_fs.max_read_chunk)
    {
      length = g_fs.max_read_chunk;
    }
  memcpy(buffer, g_fs.data[slot] + file->f_pos, length);
  file->f_pos += (off_t)length;
  return (ssize_t)length;
}

ssize_t file_write(struct file *file, const void *buffer, size_t length)
{
  struct fake_open_s *open = file->f_priv;
  int slot = open->slot;
  g_fs.write_calls++;
  if (g_fs.write_zero[slot])
    {
      return 0;
    }
  if (g_fs.write_error[slot] != 0)
    {
      if (open->written >= g_fs.write_before_error[slot])
        {
          return g_fs.write_error[slot];
        }
      size_t allowed = g_fs.write_before_error[slot] - open->written;
      if (length > allowed)
        {
          length = allowed;
        }
    }
  if (g_fs.max_write_chunk != 0 && length > g_fs.max_write_chunk)
    {
      length = g_fs.max_write_chunk;
    }
  assert(length <= sizeof(g_fs.data[slot]) - (size_t)file->f_pos);
  memcpy(g_fs.data[slot] + file->f_pos, buffer, length);
  file->f_pos += (off_t)length;
  open->written += length;
  if ((size_t)file->f_pos > g_fs.length[slot])
    {
      g_fs.length[slot] = (size_t)file->f_pos;
    }
  return (ssize_t)length;
}

int file_fsync(struct file *file)
{
  struct fake_open_s *open = file->f_priv;
  g_fs.fsync_calls++;
  return g_fs.fsync_error[open->slot];
}

int file_close(struct file *file)
{
  struct fake_open_s *open = file->f_priv;
  int slot = open->slot;
  g_fs.close_calls++;
  open->active = false;
  memset(file, 0, sizeof(*file));
  return g_fs.close_error[slot];
}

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

static bool contains_bytes(const uint8_t *haystack, size_t haystack_length,
                           const uint8_t *needle, size_t needle_length)
{
  for (size_t i = 0; i + needle_length <= haystack_length; i++)
    {
      if (memcmp(haystack + i, needle, needle_length) == 0)
        {
          return true;
        }
    }
  return false;
}

static void initialize_vfs(struct hci_le_bond_vfs_s *vfs)
{
  memset(vfs, 0, sizeof(*vfs));
  assert(!hci_le_bond_vfs_initialize(vfs, "/data"));
}

static void initialization_and_paths(void)
{
  struct hci_le_bond_vfs_s vfs;
  memset(&vfs, 0, sizeof(vfs));
  reset_filesystem();
  assert(hci_le_bond_vfs_initialize(NULL, "/data") == -EINVAL);
  assert(hci_le_bond_vfs_initialize(&vfs, NULL) == -EINVAL);
  assert(hci_le_bond_vfs_initialize(&vfs, "") == -EINVAL);
  assert(hci_le_bond_vfs_initialize(&vfs, "data") == -EINVAL);
  assert(hci_le_bond_vfs_initialize(&vfs, "/") == -EINVAL);
  assert(hci_le_bond_vfs_initialize(&vfs, "/data/") == -EINVAL);
  assert(hci_le_bond_vfs_initialize(&vfs, "/data//bt") == -EINVAL);
  assert(hci_le_bond_vfs_initialize(&vfs, "/data/./bt") == -EINVAL);
  assert(hci_le_bond_vfs_initialize(&vfs, "/data/../bt") == -EINVAL);
  char long_path[HCI_LE_BOND_VFS_PATH_MAX + 1];
  memset(long_path, 'a', 120);
  long_path[0] = '/';
  long_path[120] = '\0';
  assert(hci_le_bond_vfs_initialize(&vfs, long_path) == -EINVAL);
  assert(hci_le_bond_vfs_ops(NULL) == NULL &&
         hci_le_bond_vfs_ops(&vfs) == NULL);
  assert(hci_le_bond_vfs_uninitialize(NULL) == -ENODEV);
  assert(hci_le_bond_vfs_uninitialize(&vfs) == -ENODEV);
  assert(g_fs.open_calls == 0);

  assert(!hci_le_bond_vfs_initialize(&vfs, "/data"));
  assert(vfs.identity == &vfs &&
         !strcmp(vfs.paths[0], "/data/btbond0.bin") &&
         !strcmp(vfs.paths[1], "/data/btbond1.bin") &&
         hci_le_bond_vfs_ops(&vfs) != NULL);
  assert(hci_le_bond_vfs_initialize(&vfs, "/other") == -EINVAL);
  assert(g_fs.open_calls == 0);
  assert(!hci_le_bond_vfs_uninitialize(&vfs));
  assert(bytes_zero((const uint8_t *)&vfs, sizeof(vfs)));
  assert(hci_le_bond_vfs_uninitialize(&vfs) == -ENODEV);

  memset(&vfs, 0, sizeof(vfs));
  assert(!hci_le_bond_vfs_initialize(&vfs, "/mnt/data"));
  assert(!strcmp(vfs.paths[0], "/mnt/data/btbond0.bin") &&
         !strcmp(vfs.paths[1], "/mnt/data/btbond1.bin"));
  assert(!hci_le_bond_vfs_uninitialize(&vfs));
}

static void file_read_write_and_short_slots(void)
{
  struct hci_le_bond_vfs_s vfs;
  struct hci_le_bond_vfs_s unbound;
  memset(&unbound, 0, sizeof(unbound));
  reset_filesystem();
  initialize_vfs(&vfs);
  const struct hci_le_bond_journal_ops_s *ops = hci_le_bond_vfs_ops(&vfs);
  assert(ops != NULL && ops->read != NULL && ops->write != NULL);
  uint8_t data[HCI_LE_BOND_JOURNAL_SLOT_SIZE];
  uint8_t output[HCI_LE_BOND_JOURNAL_SLOT_SIZE];
  for (size_t i = 0; i < sizeof(data); i++)
    {
      data[i] = (uint8_t)(i * 9u + 0x31u);
    }
  memset(output, 0x5a, sizeof(output));
  assert(ops->read(&vfs, 0, output, sizeof(output)) == -ENOENT &&
         g_fs.open_calls == 1 && g_fs.close_calls == 0);
  assert(ops->read(NULL, 0, output, sizeof(output)) == -EINVAL);
  assert(ops->read(&unbound, 0, output, sizeof(output)) == -EINVAL);
  assert(ops->read(&vfs, 2, output, sizeof(output)) == -EINVAL);
  assert(ops->read(&vfs, 0, NULL, sizeof(output)) == -EINVAL);
  assert(ops->read(&vfs, 0, output, sizeof(output) - 1) == -EINVAL);
  assert(ops->write(&vfs, 0, NULL, sizeof(data)) == -EINVAL);
  assert(ops->write(&vfs, 0, data, sizeof(data) - 1) == -EINVAL);

  g_fs.max_write_chunk = 7;
  assert(!ops->write(&vfs, 0, data, sizeof(data)));
  assert(g_fs.exists[0] && !g_fs.exists[1] &&
         g_fs.length[0] == HCI_LE_BOND_JOURNAL_SLOT_SIZE &&
         !memcmp(g_fs.data[0], data, sizeof(data)) &&
         g_fs.last_open_flags[0] ==
           (O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW) &&
         g_fs.last_open_mode[0] == 0600 && g_fs.fsync_calls == 1 &&
         g_fs.close_calls == 1 && g_fs.write_calls > 1);

  g_fs.max_read_chunk = 5;
  memset(output, 0, sizeof(output));
  assert(!ops->read(&vfs, 0, output, sizeof(output)) &&
         !memcmp(output, data, sizeof(data)) &&
         g_fs.last_open_flags[0] == (O_RDONLY | O_NOFOLLOW) &&
         g_fs.close_calls == 2);

  g_fs.max_read_chunk = 0;
  g_fs.length[0] = HCI_LE_BOND_JOURNAL_SLOT_SIZE + 1;
  g_fs.data[0][HCI_LE_BOND_JOURNAL_SLOT_SIZE] = 0xaa;
  memset(output, 0x5a, sizeof(output));
  assert(!ops->read(&vfs, 0, output, sizeof(output)) &&
         bytes_zero(output, sizeof(output)));
  g_fs.length[0] = 200;
  memset(output, 0x5a, sizeof(output));
  assert(!ops->read(&vfs, 0, output, sizeof(output)) &&
         !memcmp(output, data, 200) &&
         bytes_zero(output + 200, sizeof(output) - 200));
  assert(!hci_le_bond_vfs_uninitialize(&vfs));
}

static void file_error_paths(void)
{
  struct hci_le_bond_vfs_s vfs;
  uint8_t data[HCI_LE_BOND_JOURNAL_SLOT_SIZE];
  uint8_t output[HCI_LE_BOND_JOURNAL_SLOT_SIZE];
  memset(data, 0x3c, sizeof(data));
  initialize_vfs(&vfs);
  const struct hci_le_bond_journal_ops_s *ops = hci_le_bond_vfs_ops(&vfs);

  reset_filesystem();
  g_fs.open_error[0] = -EACCES;
  assert(ops->write(&vfs, 0, data, sizeof(data)) == -EACCES &&
         g_fs.fsync_calls == 0 && g_fs.close_calls == 0);

  reset_filesystem();
  g_fs.max_write_chunk = 4;
  g_fs.write_error[0] = -EIO;
  g_fs.write_before_error[0] = 10;
  assert(ops->write(&vfs, 0, data, sizeof(data)) == -EIO &&
         g_fs.length[0] == 10 && g_fs.fsync_calls == 0 &&
         g_fs.close_calls == 1);

  reset_filesystem();
  g_fs.write_zero[0] = true;
  assert(ops->write(&vfs, 0, data, sizeof(data)) == -EIO &&
         g_fs.length[0] == 0 && g_fs.fsync_calls == 0 &&
         g_fs.close_calls == 1);

  reset_filesystem();
  g_fs.fsync_error[0] = -EIO;
  assert(ops->write(&vfs, 0, data, sizeof(data)) == -EIO &&
         g_fs.length[0] == HCI_LE_BOND_JOURNAL_SLOT_SIZE &&
         g_fs.fsync_calls == 1 && g_fs.close_calls == 1);

  reset_filesystem();
  g_fs.close_error[0] = -EIO;
  assert(ops->write(&vfs, 0, data, sizeof(data)) == -EIO &&
         g_fs.fsync_calls == 1 && g_fs.close_calls == 1);

  reset_filesystem();
  g_fs.open_error[0] = -EACCES;
  assert(ops->read(&vfs, 0, output, sizeof(output)) == -EACCES &&
         g_fs.close_calls == 0);
  reset_filesystem();
  g_fs.exists[0] = true;
  g_fs.length[0] = sizeof(output);
  g_fs.read_error[0] = -EIO;
  assert(ops->read(&vfs, 0, output, sizeof(output)) == -EIO &&
         g_fs.close_calls == 1);
  reset_filesystem();
  g_fs.exists[0] = true;
  g_fs.length[0] = sizeof(output);
  memset(g_fs.data[0], 0x42, sizeof(output));
  g_fs.close_error[0] = -EIO;
  assert(ops->read(&vfs, 0, output, sizeof(output)) == -EIO &&
         g_fs.close_calls == 1);
  assert(!hci_le_bond_vfs_uninitialize(&vfs));
}

struct test_rng_s
{
  uint32_t state;
};

static int test_rng(void *argument, uint8_t *output, size_t length)
{
  struct test_rng_s *rng = argument;
  for (size_t i = 0; i < length; i++)
    {
      rng->state ^= rng->state << 13;
      rng->state ^= rng->state >> 17;
      rng->state ^= rng->state << 5;
      output[i] = (uint8_t)(rng->state >> 24);
    }
  return 0;
}

static struct hci_le_bond_record_s make_record(uint8_t index)
{
  struct hci_le_bond_record_s record;
  memset(&record, 0, sizeof(record));
  record.peer_address_type = 1;
  record.peer_address[0] = (uint8_t)(0x80u + index);
  record.identity_address_type = 1;
  record.pairing_method = HCI_LE_BOND_PAIRING_JUST_WORKS;
  record.encryption_key_size = 16;
  record.received_key_mask = SMP_DIST_IDENTITY_KEY | SMP_DIST_SIGNING_KEY;
  for (unsigned int i = 0; i < 16; i++)
    {
      record.ltk[i] = (uint8_t)(0x20u + index + i);
      record.irk[i] = (uint8_t)(0x40u + index + i);
      record.csrk[i] = (uint8_t)(0x60u + index + i);
    }
  return record;
}

static void compose_with_journal(void)
{
  const uint8_t key[16] =
    {0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98,
     0x99, 0x9a, 0x9b, 0x9c, 0x9d, 0x9e, 0x9f, 0xa0};
  struct hci_le_bond_vfs_s vfs;
  struct hci_le_bond_journal_s journal;
  struct hci_le_bond_store_s store;
  struct hci_le_bond_store_s restored;
  struct test_rng_s rng = {0x2468ace1u};
  reset_filesystem();
  initialize_vfs(&vfs);
  memset(&journal, 0, sizeof(journal));
  const struct hci_le_bond_journal_ops_s *ops = hci_le_bond_vfs_ops(&vfs);
  struct hci_le_bond_journal_config_s config =
    {*ops, &vfs, key, test_rng, &rng};
  assert(!hci_le_bond_journal_initialize(&journal, &config));
  memset(&store, 0, sizeof(store));
  assert(!hci_le_bond_store_initialize(&store));
  struct hci_le_bond_record_s first = make_record(0);
  struct hci_le_bond_record_s second = make_record(1);
  assert(!hci_le_bond_store_put(&store, &first));
  assert(hci_le_bond_journal_load(&journal, &store) == -ENOENT);
  assert(!hci_le_bond_journal_save(&journal, &store));
  assert(g_fs.exists[0] && !g_fs.exists[1] &&
         g_fs.length[0] == HCI_LE_BOND_JOURNAL_SLOT_SIZE);
  assert(!hci_le_bond_store_put(&store, &second));
  assert(!hci_le_bond_journal_save(&journal, &store));
  assert(g_fs.exists[1] && g_fs.length[1] == HCI_LE_BOND_JOURNAL_SLOT_SIZE);

  g_fs.length[1] = 100;
  memset(&restored, 0, sizeof(restored));
  assert(!hci_le_bond_store_initialize(&restored));
  memset(&journal, 0, sizeof(journal));
  assert(!hci_le_bond_journal_initialize(&journal, &config));
  assert(!hci_le_bond_journal_load(&journal, &restored));
  assert(journal.generation == 1 && restored.slots[0].valid &&
         !restored.slots[1].valid);
  assert(!hci_le_bond_journal_save(&journal, &store));
  assert(!hci_le_bond_journal_clear(&journal, &restored));
  assert(!restored.slots[0].valid && !restored.slots[1].valid);
  for (unsigned int slot = 0; slot < HCI_LE_BOND_JOURNAL_SLOTS; slot++)
    {
      assert(!contains_bytes(g_fs.data[slot],
                             HCI_LE_BOND_JOURNAL_SLOT_SIZE,
                             first.ltk, sizeof(first.ltk)));
      assert(!contains_bytes(g_fs.data[slot],
                             HCI_LE_BOND_JOURNAL_SLOT_SIZE,
                             second.ltk, sizeof(second.ltk)));
    }
  memset(&journal, 0, sizeof(journal));
  assert(!hci_le_bond_journal_initialize(&journal, &config));
  assert(!hci_le_bond_journal_load(&journal, &restored));
  assert(!restored.slots[0].valid && !restored.slots[1].valid);
  assert(!hci_le_bond_journal_uninitialize(&journal));
  assert(!hci_le_bond_store_uninitialize(&store));
  assert(!hci_le_bond_store_uninitialize(&restored));
  assert(!hci_le_bond_vfs_uninitialize(&vfs));
}

int main(void)
{
  initialization_and_paths();
  file_read_write_and_short_slots();
  file_error_paths();
  compose_with_journal();
  puts("LE bond VFS adapter tests passed.");
  return 0;
}
