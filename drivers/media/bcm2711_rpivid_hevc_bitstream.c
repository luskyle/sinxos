/****************************************************************************
 * drivers/media/bcm2711_rpivid_hevc_bitstream.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Bitstream FIFO control follows Linux rpi-6.6.y rpivid_h265.c: BFBASE stores
 * address>>6, BFNUM stores the byte count, BFCONTROL first stops at addr&63
 * then starts with the same offset and bit6 selecting emulation-prevention
 * bytes. This is an independent Apache-2.0 encoding and validation layer.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_hevc_bitstream.h"

static bool rpivid_bitstream_bounce_valid(
  const struct bcm2711_rpivid_bitstream_bounce_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->buffer != NULL && session->capacity != 0;
}

static int rpivid_bitstream_command_check(
  const struct bcm2711_rpivid_command_s *command)
{
  size_t maximum;

  if (command == NULL)
    {
      return -ENODEV;
    }
  if (command->identity != command || !command->ready ||
      command->ops == NULL || command->ops->flush == NULL ||
      command->buffer == NULL)
    {
      return -EINVAL;
    }
  if (command->fault)
    {
      return -EUCLEAN;
    }
  if (command->sealed)
    {
      return -EBUSY;
    }
  maximum = command->capacity / BCM2711_RPIVID_COMMAND_ENTRY_SIZE;
  if (maximum > BCM2711_RPIVID_COMMAND_MAX_COUNT)
    {
      maximum = BCM2711_RPIVID_COMMAND_MAX_COUNT;
    }
  if (command->count > maximum ||
      BCM2711_RPIVID_BITSTREAM_COMMANDS > maximum - command->count)
    {
      return -ENOSPC;
    }
  return 0;
}

static bool rpivid_bitstream_range(uint64_t address, size_t bytes)
{
  return address != 0 && address < BCM2711_RPIVID_COMMAND_DEVICE_LIMIT &&
         (uint64_t)bytes <= BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - address;
}

int bcm2711_rpivid_bitstream_bounce_initialize(
  struct bcm2711_rpivid_bitstream_bounce_s *session, uint8_t *buffer,
  uint64_t device_address, size_t capacity)
{
  struct bcm2711_rpivid_bitstream_bounce_s local;

  if (session == NULL || buffer == NULL || capacity == 0 ||
      capacity > BCM2711_RPIVID_BITSTREAM_MAX_BYTES ||
      (capacity & (BCM2711_RPIVID_BITSTREAM_ALIGNMENT - 1u)) != 0 ||
      ((uintptr_t)buffer & (BCM2711_RPIVID_BITSTREAM_ALIGNMENT - 1u)) != 0 ||
      device_address == 0 ||
      (device_address & (BCM2711_RPIVID_BITSTREAM_ALIGNMENT - 1u)) != 0 ||
      !rpivid_bitstream_range(device_address, capacity))
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  local.buffer = buffer;
  local.device_address = device_address;
  local.capacity = capacity;
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2711_rpivid_bitstream_bounce_reset(
  struct bcm2711_rpivid_bitstream_bounce_s *session)
{
  if (!rpivid_bitstream_bounce_valid(session))
    {
      return -ENODEV;
    }
  session->used = 0;
  session->last_error = 0;
  session->fault = false;
  return 0;
}

int bcm2711_rpivid_bitstream_bounce_close(
  struct bcm2711_rpivid_bitstream_bounce_s *session)
{
  if (!rpivid_bitstream_bounce_valid(session))
    {
      return -ENODEV;
    }
  if (session->used != 0)
    {
      return -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_rpivid_bitstream_append(
  struct bcm2711_rpivid_command_s *command,
  struct bcm2711_rpivid_bitstream_bounce_s *bounce,
  const struct bcm2711_rpivid_bitstream_request_s *request,
  struct bcm2711_rpivid_bitstream_snapshot_s *snapshot)
{
  struct bcm2711_rpivid_bitstream_snapshot_s local;
  struct bcm2711_rpivid_command_entry_s entries[
    BCM2711_RPIVID_BITSTREAM_COMMANDS];
  uint64_t total_bytes;
  uint64_t address;
  size_t length;
  size_t padded = 0;
  uint32_t offset;
  int ret;

  if (request == NULL)
    {
      return -EINVAL;
    }
  ret = rpivid_bitstream_command_check(command);
  if (ret < 0)
    {
      return ret;
    }
  if (request->data == NULL || request->data_size == 0 ||
      request->bit_size == 0 || request->bit_size > UINT64_MAX - 7u)
    {
      return -EINVAL;
    }
  total_bytes = (request->bit_size + 7u) / 8u;
  if (request->byte_offset >= request->data_size ||
      request->byte_offset >= total_bytes)
    {
      return -EINVAL;
    }
  length = (size_t)(total_bytes - request->byte_offset);
  if (length == 0 || length > UINT32_MAX ||
      length > request->data_size - request->byte_offset)
    {
      return -EINVAL;
    }

  if (request->dma_address != 0)
    {
      if (request->dma_address > UINT64_MAX - request->byte_offset)
        {
          return -EOVERFLOW;
        }
      address = request->dma_address + request->byte_offset;
      if (!rpivid_bitstream_range(address, length))
        {
          return -EOVERFLOW;
        }
    }
  else
    {
      if (!rpivid_bitstream_bounce_valid(bounce) || bounce->fault)
        {
          return bounce != NULL && bounce->fault ? -EUCLEAN : -EINVAL;
        }
      padded = ((length + BCM2711_RPIVID_BITSTREAM_ALIGNMENT - 1u) &
                ~(size_t)(BCM2711_RPIVID_BITSTREAM_ALIGNMENT - 1u));
      if (bounce->used > bounce->capacity ||
          padded > bounce->capacity - bounce->used)
        {
          return -ENOSPC;
        }
      address = bounce->device_address + bounce->used;
      if (!rpivid_bitstream_range(address, padded))
        {
          return -EOVERFLOW;
        }
      memcpy(bounce->buffer + bounce->used,
             request->data + request->byte_offset, length);
      if (padded > length)
        {
          memset(bounce->buffer + bounce->used + length, 0, padded - length);
        }
      ret = command->ops->flush(command->context, bounce->buffer + bounce->used,
                                padded);
      if (ret < 0)
        {
          bounce->fault = true;
          bounce->last_error = ret;
          return ret;
        }
    }

  offset = (uint32_t)(address & (BCM2711_RPIVID_BITSTREAM_ALIGNMENT - 1u));
  memset(&local, 0, sizeof(local));
  local.address = address;
  local.bytes = (uint32_t)length;
  local.offset = offset;
  local.bfbase = (uint32_t)(address >> 6);
  local.bfnum = (uint32_t)length;
  local.bfcontrol_stop = offset | BCM2711_RPIVID_BITSTREAM_STOP;
  local.bfcontrol_start =
    offset | (request->use_emulation_prevention ?
              BCM2711_RPIVID_BITSTREAM_USE_EMU : 0u);
  local.commands = BCM2711_RPIVID_BITSTREAM_COMMANDS;
  local.copied = request->dma_address == 0;

  entries[0].offset = BCM2711_RPIVID_CMD_REG_BFBASE;
  entries[0].value = local.bfbase;
  entries[1].offset = BCM2711_RPIVID_CMD_REG_BFNUM;
  entries[1].value = local.bfnum;
  entries[2].offset = BCM2711_RPIVID_CMD_REG_BFCONTROL;
  entries[2].value = local.bfcontrol_stop;
  entries[3].offset = BCM2711_RPIVID_CMD_REG_BFCONTROL;
  entries[3].value = local.bfcontrol_start;
  ret = bcm2711_rpivid_command_append_batch(command, entries,
                                             BCM2711_RPIVID_BITSTREAM_COMMANDS);
  if (ret < 0)
    {
      return ret;
    }
  if (bounce != NULL && local.copied)
    {
      bounce->used += padded;
    }
  if (snapshot != NULL)
    {
      *snapshot = local;
    }
  return 0;
}
