/****************************************************************************
 * drivers/wireless/bcmf_sdpcm.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independent implementation; SDPCM v4/CDC wire fields checked against
 * NuttX nuttx-12.9.0 bcmf_sdpcm.c/bcmf_cdc.c. FIFO framing and abort
 * registers checked against Linux v6.12 brcmfmac sdio.c/bcmsdh.c.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcmf_sdpcm.h"

#define SDPCM_HEADER 12u
#define CDC_HEADER   16u
#define WLC_GET_VAR  262u
#define WLC_SET_VAR  263u

static uint16_t get16(const uint8_t *p)
{
  return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t get32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put16(uint8_t *p, uint16_t value)
{
  p[0] = (uint8_t)value;
  p[1] = (uint8_t)(value >> 8);
}

static void put32(uint8_t *p, uint32_t value)
{
  p[0] = (uint8_t)value;
  p[1] = (uint8_t)(value >> 8);
  p[2] = (uint8_t)(value >> 16);
  p[3] = (uint8_t)(value >> 24);
}

static int pause_session(struct bcmf_sdpcm_s *session)
{
  int ret = session->ops.keepalive(session->ops.context);

  if (ret == 0)
    {
      session->bus->host->ops.delay_us(
        session->bus->host->ops.context, 10000);
    }

  return ret;
}

static int fail_frame(struct bcmf_sdpcm_s *session, bool write, int error)
{
  struct sdhci_sdio_host_s *host = session->bus->host;
  uint8_t flags = 0;
  unsigned int attempt;

  session->failed = true;
  session->bus->window_valid = false;
  /* Do not retry a partially transferred control request: it may already
   * have executed. Best-effort abort/terminate, then require chip reset.
   */

  (void)sdhci_sdio_write_byte(host, 0, 6u, 2u, &flags);
  (void)sdhci_sdio_write_byte(host, 1, 0x1000du, write ? 2u : 1u,
                             &flags);
  for (attempt = 0; attempt < 20u; attempt++)
    {
      uint8_t high = 0xff;
      uint8_t low = 0xff;
      uint32_t address = write ? 0x10019u : 0x1001bu;
      int ret;

      flags = 0;
      ret = sdhci_sdio_read_byte(host, 1, address + 1u, &high, &flags);
      if (ret < 0 || flags != 0)
        {
          break;
        }

      ret = sdhci_sdio_read_byte(host, 1, address, &low, &flags);
      if (ret < 0 || flags != 0 || (high == 0 && low == 0))
        {
          break;
        }

      if (pause_session(session) < 0)
        {
          break;
        }
    }

  return error;
}

static int fifo(struct bcmf_sdpcm_s *session, bool write,
                 uint8_t *buffer, size_t length)
{
  struct bcmf_sdio_bus_s *bus = session->bus;
  uint32_t unused;
  size_t offset = 0;
  int ret;

  /* Select the chipcommon window using the verified register accessor.
   * Function 2 is a fixed FIFO aperture; never increment its address.
   */

  ret = bcmf_sdio_read32(bus, 0x18000000u, &unused);
  while (ret == 0 && offset < length)
    {
      size_t chunk = length - offset;
      size_t block = 0;
      uint8_t flags = 0;

      if (chunk >= 512u)
        {
          chunk &= ~(size_t)511u;
          block = 512u;
        }
      else if (chunk > 256u)
        {
          chunk = 256u;
        }

      ret = session->ops.keepalive(session->ops.context);
      if (ret == 0)
        {
          ret = write ?
            sdhci_sdio_write_extended(bus->host, 2, 0x8000u,
                                      buffer + offset, chunk, block,
                                      false, &flags) :
            sdhci_sdio_read_extended(bus->host, 2, 0x8000u,
                                     buffer + offset, chunk, block,
                                     false, &flags);
          bus->last_flags = flags;
          if (ret == 0 && flags != 0)
            {
              ret = -EIO;
            }
        }

      offset += chunk;
    }

  return ret < 0 ? fail_frame(session, write, ret) : 0;
}

static int receive_frame(struct bcmf_sdpcm_s *session, size_t *length)
{
  uint8_t *p = session->rx;
  size_t remaining;
  unsigned int channel;
  uint16_t size;
  uint8_t available;
  int ret;

  *length = 0;
  ret = fifo(session, false, p, 4);
  if (ret < 0)
    {
      return ret;
    }

  if (get32(p) == 0)
    {
      return -EAGAIN;
    }

  size = get16(p);
  if ((uint16_t)(get16(p + 2) ^ size) != 0xffffu ||
      size < SDPCM_HEADER || size > BCMF_SDPCM_FRAME_MAX)
    {
      return fail_frame(session, false, -EPROTO);
    }

  remaining = size - 4u;
  /* Large frames round the remainder to Function 2 blocks. Small frames
   * are rounded to four bytes. Padding is never exposed as CDC payload.
   */

  remaining = remaining > 512u ? (remaining + 511u) & ~(size_t)511u :
                                (remaining + 3u) & ~(size_t)3u;
  ret = fifo(session, false, p + 4, remaining);
  if (ret < 0)
    {
      return ret;
    }

  channel = p[5] & 0x0fu;
  available = (uint8_t)(p[9] - session->tx_sequence);
  if (p[7] < SDPCM_HEADER || p[7] > size || channel > 2u ||
      (p[5] & 0x80u) != 0 || p[4] != session->rx_sequence ||
      available > 64u)
    {
      return fail_frame(session, false, -EPROTO);
    }

  session->rx_sequence++;
  session->credit = p[9];
  session->flow = p[8];
  session->rx_frames++;
  if (size == SDPCM_HEADER)
    {
      return -EAGAIN;
    }

  if (channel != 0)
    {
      struct bcmf_bdc_view_s view;

      session->event_frames += channel == 1u;
      session->data_frames += channel == 2u;
      if ((channel == 1u && session->receive.event != NULL) ||
          (channel == 2u && session->receive.data != NULL))
        {
          ret = bcmf_bdc_decode(p + p[7], size - p[7], &view);
          if (ret == 0 && channel == 1u)
            {
              struct bcmf_event_s event;

              ret = bcmf_event_decode(view.frame, view.length, &event);
              if (ret == 0)
                {
                  ret = session->receive.event(session->receive.context,
                                                &event);
                }
            }
          else if (ret == 0)
            {
              ret = session->receive.data(session->receive.context, &view);
            }

          if (ret < 0)
            {
              session->rx_body_errors++;
              return ret;
            }
        }

      return -EAGAIN;
    }

  *length = size;
  return 0;
}

int bcmf_sdpcm_initialize(struct bcmf_sdpcm_s *session,
                          struct bcmf_sdio_bus_s *bus,
                          const struct bcmf_firmware_ops_s *ops)
{
  uint8_t fbr[2];
  unsigned int i;

  if (session == NULL || bus == NULL || !bus->active ||
      bus->host == NULL || bus->host->ops.delay_us == NULL || ops == NULL ||
      ops->keepalive == NULL)
    {
      return -EINVAL;
    }

  memset(session, 0, sizeof(*session));
  for (i = 2; i <= 3; i++)
    {
      uint8_t value = 0;
      uint8_t flags = 0;
      int ret = sdhci_sdio_read_byte(bus->host, 0, i, &value, &flags);

      if (ret < 0 || flags != 0)
        {
          return ret < 0 ? ret : -EIO;
        }

      if ((value & 4u) == 0)
        {
          return -ENODEV;
        }
    }

  for (i = 0; i < 2; i++)
    {
      uint8_t flags = 0;
      int ret = sdhci_sdio_read_byte(bus->host, 0, 0x210u + i,
                                     &fbr[i], &flags);
      if (ret < 0 || flags != 0)
        {
          return ret < 0 ? ret : -EIO;
        }
    }

  if (((unsigned int)fbr[0] | ((unsigned int)fbr[1] << 8)) != 512u)
    {
      return -ENOTSUP;
    }

  session->bus = bus;
  session->ops = *ops;
  session->credit = 1;
  return 0;
}

static int cdc_exchange_internal(struct bcmf_sdpcm_s *session, uint32_t command,
                         const char *name,
                         bool set, const void *input, size_t input_length,
                         void *output, size_t capacity, size_t *length)
{
  size_t name_length = 0;
  size_t prefix = 0;
  size_t data_length;
  size_t payload_length;
  size_t frame_length;
  size_t transfer;
  unsigned int attempt;
  uint16_t id;
  int ret = 0;

  if (length == NULL)
    {
      return -EINVAL;
    }

  *length = 0;
  if (session == NULL || session->bus == NULL || !session->bus->active ||
      session->failed || (input == NULL && input_length != 0) ||
      input_length > BCMF_CDC_DATA_MAX ||
      (!set && (output == NULL || capacity == 0 ||
                capacity > BCMF_CDC_DATA_MAX)) ||
      (set && (output != NULL || capacity != 0)))
    {
      return -EINVAL;
    }

  if (name != NULL)
    {
      while (name_length < 128u && name[name_length] != '\0')
        {
          name_length++;
        }

      if (name_length == 0 || name_length == 128u)
        {
          return -EINVAL;
        }

      prefix = name_length + 1u;
    }

  /* Both GET and SET can carry an input argument. Iovars prepend their
   * NUL-terminated name; a raw ioctl has no prefix.
   */

  data_length = prefix + input_length;
  if (!set && data_length < capacity)
    {
      data_length = capacity;
    }
  if (data_length > BCMF_CDC_DATA_MAX)
    {
      return -EMSGSIZE;
    }

  /* BCDC advertises the full GET reply capacity, but transmits at most
   * 1518 bytes including its own header (Linux bcdc.c txctl limit).
   * Zero output padding may be shortened; real input must never be silently
   * truncated. This is essential for an 8 KiB SCAN_RESULTS query.
   */

  if (prefix + input_length > BCMF_CDC_TX_MAX - CDC_HEADER)
    {
      return -EMSGSIZE;
    }

  payload_length = data_length;
  if (payload_length > BCMF_CDC_TX_MAX - CDC_HEADER)
    {
      payload_length = BCMF_CDC_TX_MAX - CDC_HEADER;
    }

  frame_length = SDPCM_HEADER + CDC_HEADER + payload_length;
  transfer = frame_length > 512u ? (frame_length + 511u) & ~(size_t)511u :
                                 (frame_length + 3u) & ~(size_t)3u;
  session->stage = 1;
  for (attempt = 0; attempt < 200u; attempt++)
    {
      uint8_t credit = (uint8_t)(session->credit - session->tx_sequence);
      size_t received;

      if (credit != 0 && credit < 128u)
        {
          break;
        }

      ret = receive_frame(session, &received);
      if (ret != 0 && ret != -EAGAIN)
        {
          return ret;
        }

      /* A previous control reply is stale before the next send. */

      session->stale_frames += ret == 0;
      ret = pause_session(session);
      if (ret < 0)
        {
          return ret;
        }
    }

  if (attempt == 200u)
    {
      return -ETIMEDOUT;
    }

  id = ++session->request_id;
  memset(session->tx, 0, transfer);
  put16(session->tx, (uint16_t)frame_length);
  put16(session->tx + 2, (uint16_t)~frame_length);
  session->tx[4] = session->tx_sequence;
  session->tx[7] = SDPCM_HEADER;
  put32(session->tx + SDPCM_HEADER, command);
  put32(session->tx + SDPCM_HEADER + 4, (uint32_t)data_length);
  put32(session->tx + SDPCM_HEADER + 8, ((uint32_t)id << 16) |
                                       (set ? 2u : 0));
  if (name_length != 0)
    {
      memcpy(session->tx + SDPCM_HEADER + CDC_HEADER, name, name_length);
    }

  if (input_length != 0)
    {
      memcpy(session->tx + SDPCM_HEADER + CDC_HEADER + prefix,
             input, input_length);
    }
  session->stage = 2;
  ret = fifo(session, true, session->tx, transfer);
  if (ret < 0)
    {
      return ret;
    }

  session->tx_sequence++;
  session->tx_frames++;
  session->stage = 3;
  for (attempt = 0; attempt < 200u; attempt++)
    {
      size_t received;

      ret = receive_frame(session, &received);
      if (ret == 0)
        {
          const uint8_t *cdc = session->rx + session->rx[7];
          size_t payload = received - session->rx[7];
          uint32_t flags;
          uint32_t reply_length;

          if (payload < CDC_HEADER)
            {
              return fail_frame(session, false, -EPROTO);
            }

          flags = get32(cdc + 8);
          /* CDC len packs output buflen in the low 16 bits and input
           * buflen in the high 16 bits; it is not a 32-bit payload length.
           */
          reply_length = get32(cdc + 4) & 0xffffu;
          if ((uint16_t)(flags >> 16) != id)
            {
              session->stale_frames++;
            }
          else
            {
              session->reply_size = get32(cdc + 4);
              session->reply_command = get32(cdc);
              session->reply_flags = flags;
              session->reply_payload = payload - CDC_HEADER;
              if (get32(cdc) != command || (flags & 0xf000u) != 0 ||
                  (!set && reply_length > payload - CDC_HEADER))
                {
                  return fail_frame(session, false, -EPROTO);
                }

              session->firmware_status = get32(cdc + 12);
              if ((flags & 1u) != 0 || session->firmware_status != 0)
                {
                  return -EIO;
                }

              if (set)
                {
                  session->stage = 4;
                  return 0;
                }

              if (reply_length > capacity)
                {
                  return -EMSGSIZE;
                }

              memcpy(output, cdc + CDC_HEADER, reply_length);
              *length = reply_length;
              session->stage = 4;
              return 0;
            }
        }
      else if (ret != -EAGAIN)
        {
          return ret;
        }

      ret = pause_session(session);
      if (ret < 0)
        {
          return ret;
        }
    }

  return -ETIMEDOUT;
}

static int cdc_exchange(struct bcmf_sdpcm_s *session, uint32_t command,
                         const char *name, bool set, const void *input,
                         size_t input_length, void *output, size_t capacity,
                         size_t *length)
{
  int ret;

  if (session != NULL && session->busy)
    {
      if (length != NULL)
        {
          *length = 0;
        }

      return -EBUSY;
    }

  if (session != NULL)
    {
      session->busy = true;
    }

  ret = cdc_exchange_internal(session, command, name, set, input,
                              input_length, output, capacity, length);
  if (session != NULL)
    {
      session->busy = false;
    }

  return ret;
}

int bcmf_cdc_getvar(struct bcmf_sdpcm_s *session, const char *name,
                    void *output, size_t capacity, size_t *length)
{
  if (name == NULL)
    {
      if (length != NULL)
        {
          *length = 0;
        }

      return -EINVAL;
    }

  return cdc_exchange(session, WLC_GET_VAR, name, false, NULL, 0,
                       output, capacity, length);
}

int bcmf_cdc_setvar(struct bcmf_sdpcm_s *session, const char *name,
                    const void *input, size_t length)
{
  size_t unused;

  if (name == NULL)
    {
      return -EINVAL;
    }

  return cdc_exchange(session, WLC_SET_VAR, name, true, input, length,
                       NULL, 0, &unused);
}

int bcmf_cdc_ioctl(struct bcmf_sdpcm_s *session, uint32_t command, bool set,
                   const void *input, size_t input_length,
                   void *output, size_t capacity, size_t *length)
{
  size_t unused;

  return cdc_exchange(session, command, NULL, set, input, input_length,
                       output, capacity, set && length == NULL ?
                       &unused : length);
}

int bcmf_sdpcm_set_receive(struct bcmf_sdpcm_s *session,
                           const struct bcmf_sdpcm_rx_ops_s *ops)
{
  if (session == NULL || session->bus == NULL || !session->bus->active ||
      session->failed)
    {
      return -EINVAL;
    }

  if (session->busy)
    {
      return -EBUSY;
    }

  if (ops == NULL)
    {
      memset(&session->receive, 0, sizeof(session->receive));
    }
  else
    {
      session->receive = *ops;
    }

  return 0;
}

int bcmf_sdpcm_poll(struct bcmf_sdpcm_s *session)
{
  unsigned int before;
  size_t length;
  int ret;

  if (session == NULL || session->bus == NULL || !session->bus->active ||
      session->failed)
    {
      return -EINVAL;
    }

  if (session->busy)
    {
      return -EBUSY;
    }

  session->busy = true;
  before = session->rx_frames;
  ret = receive_frame(session, &length);
  session->busy = false;
  if (ret == 0)
    {
      session->stale_frames++;
    }

  if (ret == -EAGAIN && before != session->rx_frames)
    {
      ret = 0;
    }

  return ret;
}

int bcmf_sdpcm_send_data(struct bcmf_sdpcm_s *session, const void *frame,
                         size_t length, unsigned int priority)
{
  size_t frame_length;
  size_t transfer;
  size_t encoded;
  uint8_t credit;
  int ret;

  if (session == NULL || session->bus == NULL || !session->bus->active ||
      session->failed || frame == NULL || length < 14u ||
      length > BCMF_ETH_FRAME_MAX || priority > 7u)
    {
      return -EINVAL;
    }

  if (session->busy)
    {
      return -EBUSY;
    }

  credit = (uint8_t)(session->credit - session->tx_sequence);
  if (credit == 0 || credit >= 128u ||
      (session->flow & (1u << priority)) != 0)
    {
      return -EAGAIN;
    }

  frame_length = 14u + 4u + length;
  transfer = frame_length > 512u ? (frame_length + 511u) & ~(size_t)511u :
                                 (frame_length + 3u) & ~(size_t)3u;
  memset(session->tx, 0, transfer);
  ret = bcmf_bdc_encode(frame, length, priority, session->tx + 14u,
                        sizeof(session->tx) - 14u, &encoded);
  if (ret < 0)
    {
      return ret;
    }

  put16(session->tx, (uint16_t)frame_length);
  put16(session->tx + 2, (uint16_t)~frame_length);
  session->tx[4] = session->tx_sequence;
  session->tx[5] = 2;
  session->tx[7] = 14;
  session->busy = true;
  ret = fifo(session, true, session->tx, transfer);
  session->busy = false;
  if (ret == 0)
    {
      session->tx_sequence++;
      session->tx_frames++;
      session->tx_data_frames++;
    }

  return ret;
}
