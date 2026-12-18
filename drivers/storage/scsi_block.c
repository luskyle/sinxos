/****************************************************************************
 * drivers/storage/scsi_block.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"
#include "sinxos/string.h"

#include "scsi_block.h"

static bool overlap(const void *a, size_t an, const void *b, size_t bn)
{
  uintptr_t ac = (uintptr_t)a, bc = (uintptr_t)b;
  return an != 0 && bn != 0 && (ac <= bc ? bc - ac < an : ac - bc < bn);
}

static int lock(struct scsi_block_s *block)
{
  if (block == NULL || block->self != block) { return -ENODEV; }
  if (block->sync_error) { return -EUCLEAN; }
  int ret = block->owner.lock(block->owner.context);
  return ret > 0 ? -EIO : ret;
}

static int unlock(struct scsi_block_s *block)
{
  int ret = block->owner.unlock(block->owner.context);
  if (ret == 0) { return 0; }
  block->sync_error = ret < 0 ? ret : -EIO;
  block->owner.quarantine(block->owner.context, block->sync_error);
  return -EUCLEAN;
}

static int finish(struct scsi_block_s *block, int ret)
{
  int sync = unlock(block);
  return sync < 0 ? sync : ret;
}

static int media(struct scsi_block_s *block)
{
  /* Do not dereference a retired transport through a late inode callback. */
  if (block->state != SCSI_BLOCK_LIVE) { return -ENODEV; }
  struct scsi_device_s *d = block->device;
  if (d == NULL || d->self != d || !d->ready) { return -ENODEV; }
  if (d->generation != block->generation || d->info.blocks != block->blocks ||
      d->info.block_size != block->block_size) { return -ESTALE; }
  return 0;
}

static struct scsi_block_s *private(struct inode *inode)
{
  return inode == NULL ? NULL : inode->i_private;
}

static int block_open(struct inode *inode)
{
  struct scsi_block_s *block = private(inode);
  int ret = lock(block);
  if (ret < 0) { return ret; }
  ret = media(block);
  if (ret == 0)
    {
      if (block->opens == (unsigned int)-1) { ret = -EOVERFLOW; }
      else { block->opens++; }
    }
  return finish(block, ret);
}

static int block_close(struct inode *inode)
{
  struct scsi_block_s *block = private(inode);
  int ret = lock(block);
  if (ret < 0) { return ret; }
  if (block->opens == 0) { ret = -EINVAL; }
  else { block->opens--; }
  return finish(block, ret);
}

static ssize_t block_read(struct inode *inode, unsigned char *buffer,
                             blkcnt_t start, unsigned int count)
{
  struct scsi_block_s *block = private(inode);
  size_t bytes = 0;
  size_t completed = 0;
  int ret = lock(block);
  if (ret < 0) { return ret; }
  ret = media(block);
  if (ret == 0 && ((start != 0 && !(start > 0)) ||
                   (count != 0 && !((ssize_t)count > 0)) ||
                   (uint64_t)(ssize_t)count != count))
    { ret = -EOVERFLOW; }
  if (ret == 0)
    {
      if ((size_t)count > SIZE_MAX / block->block_size) { ret = -EOVERFLOW; }
      else
        {
          bytes = (size_t)count * block->block_size;
          if (overlap(buffer, bytes, block, sizeof(*block))) { ret = -EINVAL; }
        }
    }
  if (ret == 0)
    { ret = scsi_read(block->device, (uint64_t)start, count, buffer, bytes, &completed); }
  block->last_read_error = ret;
  block->last_completed = completed;
  int sync = unlock(block);
  if (sync < 0) { return sync; }
  /* VFS short reads preserve exactly the validated prefix. A following
   * operation sees the invalidated medium, never an implicit retry.
   */
  return completed != 0 ? (ssize_t)completed : ret;
}

static int block_geometry(struct inode *inode, struct geometry *geometry)
{
  struct scsi_block_s *block = private(inode);
  struct geometry candidate = { 0 };
  int ret;
  if (geometry == NULL ||
      sizeof(*geometry) - 1u > UINTPTR_MAX - (uintptr_t)geometry)
    { return -EINVAL; }
  ret = lock(block);
  if (ret < 0) { return ret; }
  if (overlap(geometry, sizeof(*geometry), block, sizeof(*block)) ||
      (block->state == SCSI_BLOCK_LIVE &&
       (overlap(geometry, sizeof(*geometry), block->device, sizeof(*block->device)) ||
        overlap(geometry, sizeof(*geometry), block->device->staging, block->device->staging_size))))
    { return finish(block, -EINVAL); }
  candidate.geo_available = media(block) == 0;
  candidate.geo_mediachanged = !candidate.geo_available;
  if (candidate.geo_available)
    {
      candidate.geo_nsectors = (blkcnt_t)block->blocks;
      candidate.geo_sectorsize = (blksize_t)block->block_size;
      size_t n = sizeof(candidate.geo_model) - 1u;
      if (n > sizeof(block->model) - 1u) { n = sizeof(block->model) - 1u; }
      memcpy(candidate.geo_model, block->model, n);
    }
  ret = unlock(block);
  if (ret < 0) { return ret; }
  *geometry = candidate;
  return 0;
}

static int block_ioctl(struct inode *inode, int cmd, unsigned long arg)
{
  (void)inode; (void)cmd; (void)arg;
  return -ENOTTY;
}

#ifndef CONFIG_DISABLE_PSEUDOFS_OPERATIONS
static int block_unlink(struct inode *inode)
{
  (void)inode;
  return -EPERM;
}
#endif

static const struct block_operations operations =
{
  .open = block_open,
  .close = block_close,
  .read = block_read,
  .geometry = block_geometry,
  .ioctl = block_ioctl,
#ifndef CONFIG_DISABLE_PSEUDOFS_OPERATIONS
  .unlink = block_unlink,
#endif
};

static int geometry_fits(const struct scsi_info_s *info)
{
  blkcnt_t blocks = (blkcnt_t)info->blocks;
  blksize_t size = (blksize_t)info->block_size;
  if (!(blocks > 0) || (uint64_t)blocks != info->blocks ||
      !(size > 0) || (uint64_t)size != info->block_size ||
      info->blocks > UINT64_MAX / info->block_size)
    { return -EOVERFLOW; }
  /* fs_stat and block proxies expose total bytes through off_t. */
  uint64_t bytes = info->blocks * info->block_size;
  off_t offset = (off_t)bytes;
  if (!(offset > 0) || (uint64_t)offset != bytes) { return -EOVERFLOW; }
  return 0;
}

static void model_text(char *out, const struct scsi_info_s *info)
{
  const char *fields[] = { info->vendor, info->product, info->revision };
  const size_t limits[] = { 8u, 16u, 4u };
  size_t used = 0;
  for (unsigned int f = 0; f < 3u; f++)
    {
      if (fields[f][0] == 0) { continue; }
      if (used != 0) { out[used++] = ' '; }
      for (size_t i = 0; i < limits[f] && fields[f][i] != 0; i++)
        { out[used++] = fields[f][i]; }
    }
  out[used] = 0;
}

int scsi_block_register(struct scsi_block_s *block, struct scsi_device_s *device,
                          const struct scsi_block_owner_s *owner, const char *path)
{
  char saved_path[SCSI_BLOCK_PATH_MAX];
  size_t length = 0;
  int ret;
  if (block == NULL || device == NULL || owner == NULL || path == NULL ||
      owner->lock == NULL || owner->unlock == NULL || owner->quarantine == NULL)
    { return -EINVAL; }
  if (block->self != NULL) { return -EBUSY; }
  while (length < sizeof(saved_path) && path[length] != 0)
    { saved_path[length] = path[length]; length++; }
  if (length <= 5u || length == sizeof(saved_path) ||
      memcmp(saved_path, "/dev/", 5u) != 0)
    { return -EINVAL; }
  saved_path[length] = 0;
  for (size_t i = 5u; i < length; i++)
    if (saved_path[i] == '/') { return -EINVAL; }
  if ((length == 6u && saved_path[5] == '.') ||
      (length == 7u && saved_path[5] == '.' && saved_path[6] == '.'))
    { return -EINVAL; }
  struct scsi_block_owner_s saved_owner = *owner;
  ret = saved_owner.lock(saved_owner.context);
  if (ret != 0) { return ret < 0 ? ret : -EIO; }
  if (block->self != NULL) { ret = -EBUSY; }
  else if (device->self != device || !device->ready || device->busy ||
      device->generation == 0) { ret = -ENODEV; }
  else if (overlap(block, sizeof(*block), device, sizeof(*device)) ||
           overlap(block, sizeof(*block), device->staging, device->staging_size))
    { ret = -EINVAL; }
  else { ret = geometry_fits(&device->info); }
  /* From here on even failed publication retains the object and owner. */
  if (ret == 0)
    {
      memset(block, 0, sizeof(*block));
      block->self = block;
      block->owner = saved_owner;
      block->device = device;
      block->generation = device->generation;
      block->blocks = device->info.blocks;
      block->block_size = device->info.block_size;
      memcpy(block->path, saved_path, length + 1u);
      model_text(block->model, &device->info);
      /* No client can pass owner.lock until final state is published. */
      ret = register_blockdriver(block->path, &operations, 0444, block);
      if (ret > 0) { ret = -EIO; }
      block->namespace_error = ret;
      block->registered = ret == 0;
      block->state = ret == 0 ? SCSI_BLOCK_LIVE : SCSI_BLOCK_RETIRED;
      return finish(block, ret);
    }
  /* No publication occurred. Do not write a rejected object that may alias
   * staging; the shared owner must quarantine every controller user.
   */
  int sync = saved_owner.unlock(saved_owner.context);
  if (sync != 0)
    {
      saved_owner.quarantine(saved_owner.context, sync < 0 ? sync : -EIO);
      return -EUCLEAN;
    }
  return ret;
}

int scsi_block_offline(struct scsi_block_s *block)
{
  int ret = lock(block);
  if (ret < 0) { return ret; }
  if (block->state != SCSI_BLOCK_LIVE && block->state != SCSI_BLOCK_OFFLINE)
    { ret = -ENODEV; }
  else
    {
      block->state = SCSI_BLOCK_OFFLINE;
      block->device = NULL;
    }
  return finish(block, ret);
}

int scsi_block_detach(struct scsi_block_s *block)
{
  int ret = lock(block);
  if (ret < 0) { return ret; }
  if (block->state == SCSI_BLOCK_RETIRED) { return finish(block, -EALREADY); }
  if (block->state != SCSI_BLOCK_OFFLINE || block->opens != 0)
    { return finish(block, -EBUSY); }
  ret = unregister_blockdriver(block->path);
  if (ret > 0) { ret = -EIO; }
  block->namespace_error = ret;
  if (ret == 0 || ret == -EBUSY || ret == -ENOENT) { block->registered = false; }
  block->state = SCSI_BLOCK_RETIRED;
  return finish(block, ret);
}
