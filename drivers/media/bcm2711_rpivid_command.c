/****************************************************************************
 * drivers/media/bcm2711_rpivid_command.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_rpivid_command.h"

static bool rpivid_command_valid(
  const struct bcm2711_rpivid_command_s *session)
{
  return session != NULL && session->identity == session &&
         session->ready && session->ops != NULL && session->buffer != NULL;
}

static bool rpivid_command_register_allowed(uint32_t offset)
{
  switch (offset)
    {
    case BCM2711_RPIVID_CMD_REG_SPS0:
    case BCM2711_RPIVID_CMD_REG_SPS1:
    case BCM2711_RPIVID_CMD_REG_PPS:
    case BCM2711_RPIVID_CMD_REG_SLICE:
    case BCM2711_RPIVID_CMD_REG_TILESTART:
    case BCM2711_RPIVID_CMD_REG_TILEEND:
    case BCM2711_RPIVID_CMD_REG_SLICESTART:
    case BCM2711_RPIVID_CMD_REG_MODE:
    case BCM2711_RPIVID_CMD_REG_QP:
    case BCM2711_RPIVID_CMD_REG_CONTROL:
    case BCM2711_RPIVID_CMD_REG_STATUS:
    case BCM2711_RPIVID_CMD_REG_BFBASE:
    case BCM2711_RPIVID_CMD_REG_BFNUM:
    case BCM2711_RPIVID_CMD_REG_BFCONTROL:
    case BCM2711_RPIVID_CMD_REG_SLICECMDS:
    case BCM2711_RPIVID_CMD_REG_BEGINTILEEND:
    case BCM2711_RPIVID_CMD_REG_TRANSFER:
      return true;

    default:
      return false;
    }
}

static bool rpivid_command_offset_allowed(uint32_t offset)
{
  if ((offset & 3u) != 0)
    {
      return false;
    }
  if (rpivid_command_register_allowed(offset))
    {
      return true;
    }
  return (offset >= BCM2711_RPIVID_CMD_PROB_FIRST &&
          offset <= BCM2711_RPIVID_CMD_PROB_LAST) ||
         (offset >= BCM2711_RPIVID_CMD_SCALING_FIRST &&
          offset <= BCM2711_RPIVID_CMD_SCALING_LAST) ||
         (offset >= BCM2711_RPIVID_CMD_SLICE_MSG_FIRST &&
          offset <= BCM2711_RPIVID_CMD_SLICE_MSG_LAST);
}

static void rpivid_command_store_word(uint8_t *destination, uint32_t value)
{
  destination[0] = (uint8_t)value;
  destination[1] = (uint8_t)(value >> 8);
  destination[2] = (uint8_t)(value >> 16);
  destination[3] = (uint8_t)(value >> 24);
}

int bcm2711_rpivid_command_initialize(
  struct bcm2711_rpivid_command_s *session,
  const struct bcm2711_rpivid_command_ops_s *ops, void *context,
  uint8_t *buffer, uint64_t device_address, size_t capacity)
{
  struct bcm2711_rpivid_command_s local;

  if (session == NULL || ops == NULL || ops->flush == NULL)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }
  if (buffer == NULL ||
      ((uintptr_t)buffer & (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) != 0 ||
      (device_address & (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) != 0 ||
      capacity == 0 ||
      (capacity & (BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u)) != 0 ||
      capacity > (size_t)BCM2711_RPIVID_COMMAND_MAX_COUNT *
                   BCM2711_RPIVID_COMMAND_ENTRY_SIZE ||
      device_address == 0 ||
      device_address >= BCM2711_RPIVID_COMMAND_DEVICE_LIMIT ||
      (uint64_t)capacity >
        BCM2711_RPIVID_COMMAND_DEVICE_LIMIT - device_address)
    {
      return -EINVAL;
    }

  memset(&local, 0, sizeof(local));
  local.ops = ops;
  local.context = context;
  local.buffer = buffer;
  local.device_address = device_address;
  local.capacity = capacity;
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2711_rpivid_command_append(
  struct bcm2711_rpivid_command_s *session, uint32_t offset, uint32_t value)
{
  size_t entry;

  if (!rpivid_command_valid(session))
    {
      return -ENODEV;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->sealed)
    {
      return -EBUSY;
    }
  if (!rpivid_command_offset_allowed(offset))
    {
      return -EINVAL;
    }
  if (session->count >= BCM2711_RPIVID_COMMAND_MAX_COUNT ||
      (size_t)session->count >=
        session->capacity / BCM2711_RPIVID_COMMAND_ENTRY_SIZE)
    {
      return -ENOSPC;
    }

  entry = (size_t)session->count * BCM2711_RPIVID_COMMAND_ENTRY_SIZE;
  rpivid_command_store_word(session->buffer + entry, offset);
  rpivid_command_store_word(session->buffer + entry + 4u, value);
  session->count++;
  return 0;
}

int bcm2711_rpivid_command_append_batch(
  struct bcm2711_rpivid_command_s *session,
  const struct bcm2711_rpivid_command_entry_s *entries, uint32_t count)
{
  size_t maximum;
  uint32_t index;

  if (!rpivid_command_valid(session))
    {
      return -ENODEV;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->sealed)
    {
      return -EBUSY;
    }
  if (entries == NULL || count == 0)
    {
      return -EINVAL;
    }

  maximum = session->capacity / BCM2711_RPIVID_COMMAND_ENTRY_SIZE;
  if (maximum > BCM2711_RPIVID_COMMAND_MAX_COUNT)
    {
      maximum = BCM2711_RPIVID_COMMAND_MAX_COUNT;
    }
  if (session->count > maximum || count > maximum - session->count)
    {
      return -ENOSPC;
    }
  for (index = 0; index < count; index++)
    {
      if (!rpivid_command_offset_allowed(entries[index].offset))
        {
          return -EINVAL;
        }
    }

  for (index = 0; index < count; index++)
    {
      size_t entry = (size_t)(session->count + index) *
                     BCM2711_RPIVID_COMMAND_ENTRY_SIZE;

      rpivid_command_store_word(session->buffer + entry,
                                entries[index].offset);
      rpivid_command_store_word(session->buffer + entry + 4u,
                                entries[index].value);
    }
  session->count += count;
  return 0;
}

int bcm2711_rpivid_command_seal(
  struct bcm2711_rpivid_command_s *session)
{
  size_t used;
  size_t padded;
  int ret;

  if (!rpivid_command_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->sealed)
    {
      return -EBUSY;
    }
  if (session->count == 0)
    {
      return -ENODATA;
    }

  used = (size_t)session->count * BCM2711_RPIVID_COMMAND_ENTRY_SIZE;
  padded = (used + BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u) &
           ~(size_t)(BCM2711_RPIVID_COMMAND_ALIGNMENT - 1u);
  if (padded > session->capacity)
    {
      return -ENOSPC;
    }
  if (padded > used)
    {
      memset(session->buffer + used, 0, padded - used);
    }

  ret = session->ops->flush(session->context, session->buffer, padded);
  if (ret < 0)
    {
      session->fault = true;
      session->last_error = ret;
      return ret;
    }
  session->padded_bytes = (uint32_t)padded;
  session->sealed = true;
  return 0;
}

int bcm2711_rpivid_command_reset(
  struct bcm2711_rpivid_command_s *session)
{
  if (!rpivid_command_valid(session))
    {
      return -ENODEV;
    }
  session->count = 0;
  session->padded_bytes = 0;
  session->last_error = 0;
  session->sealed = false;
  session->fault = false;
  return 0;
}

int bcm2711_rpivid_command_close(
  struct bcm2711_rpivid_command_s *session)
{
  if (!rpivid_command_valid(session))
    {
      return -ENODEV;
    }
  if (session->sealed)
    {
      return -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
