/****************************************************************************
 * drivers/storage/scsi.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independently implemented from SCSI command/parameter descriptions.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "scsi.h"

static uint64_t be(const uint8_t *p, unsigned int length)
{
  uint64_t value = 0;
  for (unsigned int i = 0; i < length; i++) { value = (value << 8) | p[i]; }
  return value;
}

static void put_be(uint8_t *p, uint64_t value, unsigned int length)
{
  for (unsigned int i = 0; i < length; i++)
    { p[length - 1u - i] = value >> (i * 8u); }
}

static bool cpu_overlap(const void *a, size_t an, const void *b, size_t bn)
{
  uintptr_t ac = (uintptr_t)a, bc = (uintptr_t)b;
  return an != 0 && bn != 0 && (ac <= bc ? bc - ac < an : ac - bc < bn);
}

int scsi_parse_sense(const void *data, size_t length, struct scsi_sense_s *sense)
{
  const uint8_t *p = data;
  struct scsi_sense_s parsed = { 0 };
  size_t total;
  unsigned int code;
  if (data == NULL || sense == NULL) { return -EINVAL; }
  if (length < 8u || length - 1u > UINTPTR_MAX - (uintptr_t)data)
    { return -EPROTO; }
  code = p[0] & 127u;
  total = 8u + p[7];
  if (total > length || total > SCSI_SENSE_MAX) { return -EPROTO; }
  if (code == 0x70u || code == 0x71u)
    {
      if (total < 18u) { return -EPROTO; }
      parsed.key = p[2] & 15u;
      parsed.asc = p[12];
      parsed.ascq = p[13];
    }
  else if (code == 0x72u || code == 0x73u)
    {
      uint8_t seen[32] = { 0 };
      if (p[0] & 128u) { return -EPROTO; }
      for (size_t offset = 8u; offset < total; )
        {
          if (total - offset < 2u || (size_t)p[offset + 1u] + 2u > total - offset)
            { return -EPROTO; }
          unsigned int type = p[offset];
          if (seen[type / 8u] & (1u << (type % 8u))) { return -EPROTO; }
          seen[type / 8u] |= 1u << (type % 8u);
          offset += (size_t)p[offset + 1u] + 2u;
        }
      parsed.descriptor = true;
      parsed.key = p[1] & 15u;
      parsed.asc = p[2];
      parsed.ascq = p[3];
    }
  else { return -EPROTO; }
  parsed.valid = true;
  parsed.deferred = code == 0x71u || code == 0x73u;
  *sense = parsed;
  return 0;
}

int scsi_initialize(struct scsi_device_s *device, const struct scsi_io_s *io,
                      void *staging, size_t staging_size)
{
  if (device == NULL || io == NULL || io->command == NULL || staging == NULL ||
      io->max_transfer < SCSI_SENSE_MAX || io->max_transfer > SCSI_READ_MAX ||
      staging_size < io->max_transfer ||
      staging_size - 1u > UINTPTR_MAX - (uintptr_t)staging ||
      cpu_overlap(device, sizeof(*device), staging, staging_size))
    { return -EINVAL; }
  if (device->self != NULL) { return -EBUSY; }
  /* io itself may be a field of an owner object; copy before clearing. */
  struct scsi_io_s copy = *io;
  memset(device, 0, sizeof(*device));
  device->self = device;
  device->io = copy;
  device->staging = staging;
  device->staging_size = staging_size;
  return 0;
}

static int sense_errno(const struct scsi_sense_s *sense)
{
  if (sense->deferred) { return -EIO; }
  if (sense->key == 2u) { return sense->asc == 0x3au ? -ENOMEDIUM : -EAGAIN; }
  if (sense->key == 6u) { return -ESTALE; }
  if (sense->key == 5u) { return -ENOTSUP; }
  if (sense->key == 7u) { return -EACCES; }
  return -EIO;
}

static int execute(struct scsi_device_s *device, const uint8_t *cdb,
                      size_t cdb_length, size_t length, size_t *received)
{
  struct scsi_command_result_s result = { 0 };
  int ret;
  device->last_error.opcode = cdb[0];
  ret = device->io.command(device->io.context, cdb, cdb_length,
                             length ? device->staging : NULL, length, &result);
  if (ret != 0) { ret = ret < 0 ? ret : -EIO; goto failure; }
  if (result.status > 1u || result.relevant > length) { ret = -EPROTO; goto failure; }
  if (result.status == 0)
    {
      *received = result.relevant;
      return 0;
    }
  device->last_error.command_error = -EIO;
  uint8_t sense_cdb[6] = { 3u, 0, 0, 0, SCSI_SENSE_MAX, 0 };
  memset(&result, 0, sizeof(result));
  ret = device->io.command(device->io.context, sense_cdb, sizeof(sense_cdb),
                             device->staging, SCSI_SENSE_MAX, &result);
  if (ret > 0) { ret = -EIO; }
  if (ret == 0 && (result.status != 0 || result.relevant > SCSI_SENSE_MAX))
    { ret = -EIO; }
  if (ret == 0)
    { ret = scsi_parse_sense(device->staging, result.relevant, &device->last_error.sense); }
  device->last_error.sense_error = ret;
  device->ready = false;
  return ret == 0 ? sense_errno(&device->last_error.sense) : ret;
failure:
  device->last_error.command_error = ret;
  device->ready = false;
  return ret;
}

static void text(char *out, const uint8_t *in, size_t length)
{
  for (size_t i = 0; i < length; i++)
    { out[i] = in[i] >= 32u && in[i] <= 126u ? in[i] : '?'; }
  while (length != 0 && out[length - 1u] == ' ') { length--; }
  out[length] = 0;
}

int scsi_probe(struct scsi_device_s *device)
{
  struct scsi_info_s candidate = { 0 };
  uint8_t cdb[16] = { 0x12u, 0, 0, 0, 36u, 0 };
  uint8_t *p;
  size_t received;
  uint64_t last;
  uint32_t block_size;
  bool protect;
  int ret;
  if (device == NULL || device->self != device) { return -ENODEV; }
  if (device->busy) { return -EBUSY; }
  device->busy = true;
  device->ready = false;
  memset(&device->last_error, 0, sizeof(device->last_error));
  ret = execute(device, cdb, 6u, 36u, &received);
  if (ret < 0) { goto out; }
  p = device->staging;
  if (received != 36u || p[4] < 31u || (p[3] & 15u) > 2u)
    { ret = -EPROTO; goto out; }
  if ((p[0] >> 5) != 0 || (p[0] & 31u) == 31u) { ret = -ENODEV; goto out; }
  if ((p[0] & 31u) != 0) { ret = -ENOTSUP; goto out; }
  candidate.removable = (p[1] & 128u) != 0;
  candidate.version = p[2];
  protect = (p[5] & 1u) != 0;
  text(candidate.vendor, p + 8, 8u);
  text(candidate.product, p + 16, 16u);
  text(candidate.revision, p + 32, 4u);
  memset(cdb, 0, sizeof(cdb));
  ret = execute(device, cdb, 6u, 0, &received); /* TEST UNIT READY. */
  if (ret < 0) { goto out; }
  memset(cdb, 0, sizeof(cdb));
  cdb[0] = 0x25u;
  ret = execute(device, cdb, 10u, 8u, &received);
  if (ret < 0) { goto out; }
  if (received != 8u) { ret = -EPROTO; goto out; }
  last = be(p, 4u);
  block_size = be(p + 4, 4u);
  if (block_size == 0) { ret = -EPROTO; goto out; }
  if (last == UINT32_MAX || protect)
    {
      uint64_t previous_last = last;
      memset(cdb, 0, sizeof(cdb));
      cdb[0] = 0x9eu;
      cdb[1] = 0x10u;
      cdb[13] = 32u;
      ret = execute(device, cdb, 16u, 32u, &received);
      if (ret < 0) { goto out; }
      if (received != 32u) { ret = -EPROTO; goto out; }
      last = be(p, 8u);
      if (be(p + 8, 4u) != block_size ||
          (previous_last != UINT32_MAX && previous_last != last))
        { ret = -ESTALE; goto out; }
      candidate.capacity16 = true;
      candidate.capacity_basis = (p[12] >> 4) & 3u;
      candidate.protection_enabled = (p[12] & 1u) != 0;
      candidate.protection_type = (p[12] >> 1) & 7u;
      if (candidate.capacity_basis > 1u ||
          (candidate.protection_enabled && candidate.protection_type > 2u))
        { ret = -EPROTO; goto out; }
    }
  if (last == UINT64_MAX) { ret = -EOVERFLOW; goto out; }
  if (block_size > device->io.max_transfer) { ret = -ENOTSUP; goto out; }
  candidate.blocks = last + 1u;
  candidate.block_size = block_size;
  device->info = candidate;
  device->generation++;
  if (device->generation == 0) { device->generation = 1u; }
  device->ready = true;
out:
  if (ret < 0 && device->last_error.command_error == 0)
    { device->last_error.command_error = ret; }
  device->busy = false;
  return ret;
}

int scsi_read(struct scsi_device_s *device, uint64_t lba, size_t blocks,
                void *buffer, size_t capacity, size_t *completed)
{
  size_t bytes;
  size_t done = 0;
  int ret = 0;
  if (completed == NULL ||
      sizeof(*completed) - 1u > UINTPTR_MAX - (uintptr_t)completed)
    { return -EINVAL; }
  if (device == NULL || device->self != device) { return -ENODEV; }
  if (device->busy) { return -EBUSY; }
  if (!device->ready) { return -ENODEV; }
  if (lba > device->info.blocks || (uint64_t)blocks > device->info.blocks - lba)
    { return -ERANGE; }
  if (blocks > SIZE_MAX / device->info.block_size) { return -EOVERFLOW; }
  bytes = blocks * device->info.block_size;
  if ((bytes != 0 && (buffer == NULL || bytes - 1u > UINTPTR_MAX - (uintptr_t)buffer)) ||
      bytes > capacity ||
      cpu_overlap(buffer, bytes, device->staging, device->staging_size) ||
      cpu_overlap(buffer, bytes, device, sizeof(*device)) ||
      cpu_overlap(buffer, bytes, completed, sizeof(*completed)) ||
      cpu_overlap(completed, sizeof(*completed), device, sizeof(*device)) ||
      cpu_overlap(completed, sizeof(*completed), device->staging, device->staging_size))
    { return -EINVAL; }
  *completed = 0;
  if (blocks == 0) { return 0; }
  memset(&device->last_error, 0, sizeof(device->last_error));
  device->busy = true;
  while (done < blocks)
    {
      uint8_t cdb[16] = { 0 };
      size_t chunk = device->io.max_transfer / device->info.block_size;
      size_t received;
      size_t cdb_length;
      if (chunk > blocks - done) { chunk = blocks - done; }
      if (lba <= UINT32_MAX)
        {
          if (chunk > 65535u) { chunk = 65535u; }
          if ((uint64_t)chunk > (uint64_t)UINT32_MAX - lba + 1u)
            { chunk = (size_t)((uint64_t)UINT32_MAX - lba + 1u); }
          cdb[0] = 0x28u;
          put_be(cdb + 2, lba, 4u);
          put_be(cdb + 7, chunk, 2u);
          cdb_length = 10u;
        }
      else
        {
          cdb[0] = 0x88u;
          put_be(cdb + 2, lba, 8u);
          put_be(cdb + 10, chunk, 4u);
          cdb_length = 16u;
        }
      size_t count_bytes = chunk * device->info.block_size;
      ret = execute(device, cdb, cdb_length, count_bytes, &received);
      if (ret < 0) { break; }
      if (received != count_bytes)
        {
          ret = -EPROTO;
          device->last_error.command_error = ret;
          device->ready = false;
          break;
        }
      memcpy((uint8_t *)buffer + done * device->info.block_size,
             device->staging, count_bytes);
      done += chunk;
      lba += chunk;
      *completed = done;
    }
  device->busy = false;
  return ret;
}
