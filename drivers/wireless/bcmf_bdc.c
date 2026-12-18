/****************************************************************************
 * drivers/wireless/bcmf_bdc.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independent implementation; BDC v2 checked against Linux v6.12 bcdc.c.
 * Event wire layout checked against fweh.h and NuttX nuttx-12.9.0 bcmf_bdc.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcmf_bdc.h"

static uint16_t big16(const uint8_t *p)
{
  return ((uint16_t)p[0] << 8) | p[1];
}

static uint32_t big32(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | p[3];
}

int bcmf_bdc_decode(const void *payload, size_t length,
                    struct bcmf_bdc_view_s *view)
{
  const uint8_t *p = payload;
  struct bcmf_bdc_view_s local;
  size_t offset;

  if (p == NULL || view == NULL)
    {
      return -EINVAL;
    }

  if (length < 4u || (p[0] & 0xf0u) != 0x20u)
    {
      return -EPROTO;
    }

  if ((p[2] & 0x0fu) != 0)
    {
      return -ENOTSUP;
    }

  offset = 4u + (size_t)p[3] * 4u;
  if (offset > length || length - offset < 14u)
    {
      return -EPROTO;
    }

  local.frame = p + offset;
  local.length = length - offset;
  local.priority = p[1] & 7u;
  local.interface = p[2] & 0x0fu;
  local.checksum_good = (p[0] & 4u) != 0;
  *view = local;
  return 0;
}

int bcmf_event_decode(const void *frame, size_t length,
                      struct bcmf_event_s *event)
{
  const uint8_t *p = frame;
  const uint8_t *msg;
  struct bcmf_event_s local = { 0 };

  if (p == NULL || event == NULL)
    {
      return -EINVAL;
    }

  if (length < 72u || big16(p + 12) != 0x886cu ||
      big16(p + 14) != 32769u ||
      memcmp(p + 19, "\x00\x10\x18", 3) != 0 ||
      big16(p + 22) != 1u)
    {
      return -EPROTO;
    }

  msg = p + 24;
  local.version = big16(msg);
  if (local.version != 1u && local.version != 2u)
    {
      return -EPROTO;
    }

  local.data_length = big32(msg + 20);
  if (local.data_length > length - 72u)
    {
      return -EPROTO;
    }

  local.interface = msg[46];
  local.bsscfg = msg[47];
  if (local.interface != 0)
    {
      return -ENOTSUP;
    }

  local.flags = big16(msg + 2);
  local.code = big32(msg + 4);
  local.status = big32(msg + 8);
  local.reason = big32(msg + 12);
  local.auth_type = big32(msg + 16);
  memcpy(local.address, msg + 24, sizeof(local.address));
  memcpy(local.interface_name, msg + 30, 16);
  local.data = p + 72;
  *event = local;
  return 0;
}

int bcmf_bdc_encode(const void *frame, size_t frame_length,
                    unsigned int priority, void *output, size_t capacity,
                    size_t *length)
{
  uint8_t *p = output;

  if (length == NULL)
    {
      return -EINVAL;
    }

  *length = 0;
  if (frame == NULL || p == NULL || frame_length < 14u ||
      frame_length > BCMF_ETH_FRAME_MAX || priority > 7u)
    {
      return -EINVAL;
    }

  if (capacity < frame_length + 4u)
    {
      return -EMSGSIZE;
    }

  memmove(p + 4, frame, frame_length);
  p[0] = 0x20;
  p[1] = (uint8_t)priority;
  p[2] = 0;
  p[3] = 0;
  *length = frame_length + 4u;
  return 0;
}
