/****************************************************************************
 * drivers/wireless/bcmf_scan.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independent implementation; classic passive scan commands/structures
 * checked against Linux v6.12 brcmfmac fwil.h and fwil_types.h.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcmf_scan.h"

static uint16_t little16(const uint8_t *p)
{
  return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t little32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write32(uint8_t *p, uint32_t value)
{
  p[0] = (uint8_t)value;
  p[1] = (uint8_t)(value >> 8);
  p[2] = (uint8_t)(value >> 16);
  p[3] = (uint8_t)(value >> 24);
}

int bcmf_scan_build_passive(const uint16_t *channels, size_t count,
                            void *output, size_t capacity, size_t *length)
{
  uint8_t *p = output;
  size_t size;
  size_t i;

  if (length == NULL)
    {
      return -EINVAL;
    }

  *length = 0;
  if (channels == NULL || p == NULL || count == 0 ||
      count > BCMF_SCAN_CHANNEL_MAX)
    {
      return -EINVAL;
    }

  size = (64u + count * 2u + 3u) & ~(size_t)3u;
  if (capacity < size)
    {
      return -EMSGSIZE;
    }

  for (i = 0; i < count; i++)
    {
      size_t j;

      if (channels[i] == 0 || channels[i] > 196u)
        {
          return -EINVAL;
        }

      for (j = 0; j < i; j++)
        {
          if (channels[i] == channels[j])
            {
              return -EINVAL;
            }
        }
    }

  memset(p, 0, size);
  memset(p + 36, 0xff, 6);  /* wildcard BSSID */
  p[42] = 2;                /* any BSS type */
  p[43] = 1;                /* passive; nprobes stays zero */
  write32(p + 48, UINT32_MAX);
  write32(p + 52, 60u);      /* passive dwell in milliseconds */
  write32(p + 60, (uint32_t)count);
  for (i = 0; i < count; i++)
    {
      /* Firmware ioctl v2 uses D11AC chanspecs, including band and 20 MHz
       * width. A channel number alone is not a valid scan chanspec.
       */

      uint16_t chanspec = channels[i] |
        (channels[i] <= 14u ? 0x1000u : 0xd000u);

      p[64u + i * 2u] = (uint8_t)chanspec;
      p[65u + i * 2u] = (uint8_t)(chanspec >> 8);
    }

  *length = size;
  return 0;
}

static int validate_bss(const uint8_t *p, size_t remaining)
{
  uint32_t size;
  uint16_t ie_offset;
  uint32_t ie_length;
  uint16_t channel;

  if (remaining < 128u || little32(p) != 109u)
    {
      return -EPROTO;
    }

  size = little32(p + 4);
  if (size < 128u || size > remaining || p[18] > 32u)
    {
      return -EPROTO;
    }

  ie_offset = little16(p + 116);
  ie_length = little32(p + 120);
  if (ie_offset < 128u || ie_offset > size || ie_length > size - ie_offset)
    {
      return -EPROTO;
    }

  channel = p[88] != 0 ? p[88] : little16(p + 72) & 0xffu;
  if (channel == 0 || channel > 196u)
    {
      return -EPROTO;
    }

  return 0;
}

int bcmf_scan_decode(const void *buffer, size_t length,
                     struct bcmf_scan_bss_s *records, size_t capacity,
                     size_t *count)
{
  const uint8_t *p = buffer;
  size_t declared;
  size_t n;
  size_t offset = 12;
  size_t i;

  if (count == NULL)
    {
      return -EINVAL;
    }

  *count = 0;
  if (p == NULL || (records == NULL && capacity != 0))
    {
      return -EINVAL;
    }

  if (length < 12u || little32(p + 4) != 109u)
    {
      return -EPROTO;
    }

  declared = little32(p);
  n = little32(p + 8);
  if (declared < 12u || declared > length || n > (declared - 12u) / 128u)
    {
      return -EPROTO;
    }

  if (records != NULL && n > capacity)
    {
      return -EMSGSIZE;
    }

  for (i = 0; i < n; i++)
    {
      int ret = validate_bss(p + offset, declared - offset);

      if (ret < 0)
        {
          return ret;
        }

      offset += little32(p + offset + 4);
    }

  offset = 12;
  for (i = 0; records != NULL && i < n; i++)
    {
      struct bcmf_scan_bss_s local = { 0 };
      const uint8_t *bss = p + offset;

      memcpy(local.address, bss + 8, sizeof(local.address));
      local.ssid_length = bss[18];
      memcpy(local.ssid, bss + 19, local.ssid_length);
      local.capability = little16(bss + 16);
      local.chanspec = little16(bss + 72);
      local.channel = bss[88] != 0 ? bss[88] : local.chanspec & 0xffu;
      local.rssi = (int16_t)little16(bss + 78);
      records[i] = local;
      offset += little32(bss + 4);
    }

  *count = n;
  return 0;
}

struct scan_context_s
{
  struct bcmf_sdpcm_rx_ops_s previous;
  struct bcmf_scan_result_s *result;
  bool cleanup;
};

static int scan_event(void *context, const struct bcmf_event_s *event)
{
  struct scan_context_s *scan = context;

  if (event->code == 26u && !scan->result->event_received)
    {
      scan->result->event_received = true;
      scan->result->event_status = event->status;
      scan->result->event_reason = event->reason;
      scan->result->event_late = scan->cleanup;
    }

  return scan->previous.event != NULL ?
    scan->previous.event(scan->previous.context, event) : 0;
}

static int scan_data(void *context, const struct bcmf_bdc_view_s *view)
{
  struct scan_context_s *scan = context;

  return scan->previous.data != NULL ?
    scan->previous.data(scan->previous.context, view) : 0;
}

int bcmf_scan_passive(struct bcmf_sdpcm_s *session,
                      const uint16_t *channels, size_t channel_count,
                      void *scratch, size_t scratch_size,
                      struct bcmf_scan_bss_s *records, size_t capacity,
                      struct bcmf_scan_result_s *result)
{
  uint8_t params[64u + BCMF_SCAN_CHANNEL_MAX * 2u];
  uint8_t original[16];
  uint8_t modified[16];
  uint8_t *output = scratch;
  struct scan_context_s context;
  struct bcmf_sdpcm_rx_ops_s receive = {
    .event = scan_event, .data = scan_data, .context = &context };
  size_t length;
  bool changed = false;
  bool up_attempted = false;
  int ret;

  if (result == NULL)
    {
      return -EINVAL;
    }

  memset(result, 0, sizeof(*result));
  if (session == NULL || session->bus == NULL || session->failed ||
      scratch == NULL || scratch_size < 8192u ||
      scratch_size > BCMF_CDC_DATA_MAX ||
      (records == NULL && capacity != 0))
    {
      return -EINVAL;
    }

  ret = bcmf_scan_build_passive(channels, channel_count, params,
                                sizeof(params), &length);
  if (ret < 0)
    {
      return ret;
    }

  context.previous = session->receive;
  context.result = result;
  context.cleanup = false;
  ret = bcmf_sdpcm_set_receive(session, &receive);
  if (ret < 0)
    {
      return ret;
    }

  result->stage = 1;
  ret = bcmf_cdc_getvar(session, "event_msgs", output, 32, &length);
  if (ret == 0 && length < sizeof(original))
    {
      ret = -EPROTO;
    }

  if (ret == 0)
    {
      memcpy(original, output, sizeof(original));
      memcpy(modified, original, sizeof(modified));
      modified[2] |= 1u;     /* LINK */
      modified[3] |= 4u;     /* SCAN_COMPLETE */
      changed = true;
      ret = bcmf_cdc_setvar(session, "event_msgs", modified, sizeof(modified));
    }

  if (ret == 0)
    {
      ret = bcmf_cdc_getvar(session, "event_msgs", output, 32, &length);
      if (ret == 0 && (length < sizeof(modified) ||
          memcmp(output, modified, sizeof(modified)) != 0))
        {
          ret = -EPROTO;
        }
    }

  if (ret == 0)
    {
      result->stage = 2;
      up_attempted = true;
      ret = bcmf_cdc_ioctl(session, 2, true, NULL, 0, NULL, 0, NULL);
      result->radio_started = ret == 0;
    }

  if (ret == 0)
    {
      result->stage = 3;
      /* Only a completion for the scan about to be submitted is relevant. */
      result->event_received = false;
      result->event_status = 0;
      result->event_reason = 0;
      ret = bcmf_scan_build_passive(channels, channel_count, params,
                                    sizeof(params), &length);
      if (ret == 0)
        {
          ret = bcmf_cdc_ioctl(session, 50, true, params, length,
                               NULL, 0, NULL);
        }
    }

  while (ret == 0 && !result->event_received && result->polls < 1500u)
    {
      ret = bcmf_sdpcm_poll(session);
      result->polls++;
      if (ret == -EAGAIN)
        {
          ret = 0;
        }

      if (ret == 0 && !result->event_received)
        {
          ret = session->ops.keepalive(session->ops.context);
          if (ret == 0)
            {
              session->bus->host->ops.delay_us(
                session->bus->host->ops.context, 10000);
            }
        }
    }

  if (ret == 0 && (!result->event_received || result->event_status != 0))
    {
      ret = !result->event_received ? -ETIMEDOUT : -EIO;
    }

  if (ret == 0)
    {
      result->stage = 4;
      write32(output, (uint32_t)scratch_size);
      ret = bcmf_cdc_ioctl(session, 51, false, output, 4, output, scratch_size,
                           &length);
      if (ret == 0)
        {
          ret = bcmf_scan_decode(output, length, records, capacity,
                                 &result->count);
        }
    }

  context.cleanup = true;
  if (up_attempted)
    {
      int cleanup = bcmf_cdc_ioctl(session, 3, true, NULL, 0, NULL, 0, NULL);

      result->radio_stopped = cleanup == 0;
      if (cleanup < 0)
        {
          ret = -EUCLEAN;
        }
    }

  if (changed)
    {
      int cleanup = bcmf_cdc_setvar(session, "event_msgs", original,
                                    sizeof(original));

      if (cleanup == 0)
        {
          cleanup = bcmf_cdc_getvar(session, "event_msgs", output, 32, &length);
        }

      result->mask_restored = cleanup == 0 &&
        length >= sizeof(original) &&
        memcmp(output, original, sizeof(original)) == 0;
      if (!result->mask_restored)
        {
          ret = -EUCLEAN;
        }
    }

  /* No callback may retain the stack context, including a failed session. */
  session->receive = context.previous;
  result->complete = ret == 0 && result->event_received &&
    result->radio_stopped && result->mask_restored;
  if (result->complete)
    {
      result->stage = 5;
    }

  return ret;
}
