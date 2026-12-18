/****************************************************************************
 * drivers/wireless/bcmf_station.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independent station implementation. Wire layouts and event statuses
 * checked against Linux v6.12 brcmfmac fwil.h, fwil_types.h and fweh.h.
 * This API has no automatic BSP invocation.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcmf_station.h"

static uint32_t little32(const uint8_t *p)
{
  return p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write32(uint8_t *p, uint32_t value)
{
  p[0] = value;
  p[1] = value >> 8;
  p[2] = value >> 16;
  p[3] = value >> 24;
}

static bool valid_address(const uint8_t *p)
{
  unsigned int i;
  uint8_t any = 0;

  for (i = 0; i < 6; i++)
    {
      any |= p[i];
    }

  return any != 0 && (p[0] & 1u) == 0;
}

int bcmf_station_validate(const struct bcmf_station_config_s *config)
{
  static const uint8_t zero[6];
  size_t i;

  if (config == NULL || config->ssid_length == 0 ||
      config->ssid_length > sizeof(config->ssid) ||
      (memcmp(config->bssid, zero, 6) != 0 && !valid_address(config->bssid)))
    {
      return -EINVAL;
    }

  if (config->security == BCMF_STATION_OPEN)
    {
      return config->passphrase_length == 0 ? 0 : -EINVAL;
    }

  if (config->security != BCMF_STATION_WPA2_PSK ||
      config->passphrase == NULL || config->passphrase_length < 8 ||
      config->passphrase_length > 63)
    {
      return -EINVAL;
    }

  for (i = 0; i < config->passphrase_length; i++)
    {
      if (config->passphrase[i] < 32 || config->passphrase[i] > 126)
        {
          return -EINVAL;
        }
    }

  return 0;
}

static int set_integer(struct bcmf_sdpcm_s *session, uint32_t command,
                        const char *name, uint32_t value)
{
  uint8_t input[4];

  write32(input, value);
  return name != NULL ? bcmf_cdc_setvar(session, name, input, sizeof(input)) :
    bcmf_cdc_ioctl(session, command, true, input, sizeof(input),
                   NULL, 0, NULL);
}

static int station_event(void *context, const struct bcmf_event_s *event)
{
  struct bcmf_station_s *station = context;

  if (event->bsscfg == 0)
    {
      station->last_event = event->code;
      station->event_status = event->status;
      station->event_reason = event->reason;
      if (event->code == 16)
        {
          station->linked = event->status == 0 && (event->flags & 1u) != 0;
          if (!station->linked)
            {
              station->connected = false;
              station->secured = false;
              station->event_error = -ENETDOWN;
            }
        }
      else if (event->code == 46)
        {
          if (event->status == 6) /* FWSUP_COMPLETED */
            {
              station->secured = true;
            }
          else if (event->status == 7) /* FWSUP_TIMEOUT */
            {
              station->connected = false;
              station->secured = false;
              station->event_error = -EACCES;
            }
        }
      else if ((event->code == 0 && event->status != 0) ||
               event->code == 5 || event->code == 6)
        {
          station->connected = false;
          station->linked = false;
          station->secured = false;
          station->event_error = -ENETDOWN;
        }
    }

  return station->previous.event != NULL ?
    station->previous.event(station->previous.context, event) : 0;
}

static int station_data(void *context, const struct bcmf_bdc_view_s *view)
{
  struct bcmf_station_s *station = context;

  return station->connected && station->previous.data != NULL ?
    station->previous.data(station->previous.context, view) : 0;
}

int bcmf_station_leave(struct bcmf_station_s *station)
{
  uint8_t actual[32];
  size_t length = 0;
  int ret = 0;
  int cleanup;

  if (station == NULL || !station->active || station->session == NULL)
    {
      return -EINVAL;
    }

  if (station->session->busy)
    {
      return -EBUSY;
    }

  station->connected = false;
  station->cleaning = true;
  if (station->up_attempted)
    {
      /* DOWN remains mandatory even if DISASSOC fails. */
      cleanup = bcmf_cdc_ioctl(station->session, 52, true, NULL, 0,
                               NULL, 0, NULL);
      if (cleanup < 0)
        {
          ret = -EUCLEAN;
        }

      cleanup = bcmf_cdc_ioctl(station->session, 3, true, NULL, 0,
                               NULL, 0, NULL);
      station->radio_stopped = cleanup == 0;
      if (cleanup < 0)
        {
          ret = -EUCLEAN;
        }
    }

  if (station->mask_changed)
    {
      cleanup = bcmf_cdc_setvar(station->session, "event_msgs",
                                station->original_mask, 16);
      if (cleanup == 0)
        {
          cleanup = bcmf_cdc_getvar(station->session, "event_msgs",
                                    actual, sizeof(actual), &length);
        }

      station->mask_restored = cleanup == 0 && length >= 16 &&
        memcmp(actual, station->original_mask, 16) == 0;
      if (!station->mask_restored)
        {
          ret = -EUCLEAN;
        }
    }

  station->session->receive = station->previous;
  station->active = false;
  station->cleaning = false;
  station->linked = false;
  station->secured = false;
  return ret;
}

int bcmf_station_join(struct bcmf_station_s *station,
                       struct bcmf_sdpcm_s *session,
                       const struct bcmf_station_config_s *config)
{
  struct bcmf_sdpcm_rx_ops_s receive = {
    .event = station_event, .data = station_data, .context = station };
  uint8_t output[64];
  uint8_t mask[16];
  uint8_t join[48] = { 0 };
  uint8_t pmk[132] = { 0 };
  static const uint8_t zero[6];
  size_t length;
  bool wpa2;
  int ret;

  if (station == NULL || session == NULL || station->active ||
      session->bus == NULL || !session->bus->active ||
      session->bus->host == NULL ||
      session->bus->host->ops.delay_us == NULL ||
      session->ops.keepalive == NULL || session->failed)
    {
      return -EINVAL;
    }

  ret = bcmf_station_validate(config);
  if (ret < 0)
    {
      return ret;
    }

  memset(station, 0, sizeof(*station));
  station->session = session;
  station->previous = session->receive;
  ret = bcmf_sdpcm_set_receive(session, &receive);
  if (ret < 0)
    {
      return ret;
    }

  station->active = true;
  station->stage = 1;
  wpa2 = config->security == BCMF_STATION_WPA2_PSK;
  ret = bcmf_cdc_getvar(session, "event_msgs", output, 32, &length);
  if (ret == 0 && length < 16)
    {
      ret = -EPROTO;
    }

  if (ret == 0)
    {
      memcpy(station->original_mask, output, 16);
      memcpy(mask, output, 16);
      mask[0] |= 1u | (1u << 5) | (1u << 6);
      mask[2] |= 1u;
      mask[5] |= 1u << 6;
      station->mask_changed = true;
      ret = bcmf_cdc_setvar(session, "event_msgs", mask, 16);
    }

  if (ret == 0)
    {
      ret = bcmf_cdc_getvar(session, "event_msgs", output, 32, &length);
      if (ret == 0 && (length < 16 || memcmp(output, mask, 16) != 0))
        {
          ret = -EPROTO;
        }
    }

  if (ret == 0)
    {
      station->stage = 2;
      ret = set_integer(session, 20, NULL, 1); /* Infrastructure */
    }

  if (ret == 0)
    {
      ret = set_integer(session, 22, NULL, 0); /* Open authentication */
    }

  if (ret == 0)
    {
      ret = set_integer(session, 134, NULL, wpa2 ? 4 : 0); /* AES */
    }

  if (ret == 0)
    {
      ret = set_integer(session, 0, "wpa_auth", wpa2 ? 128 : 0);
    }

  if (ret == 0)
    {
      ret = set_integer(session, 0, "sup_wpa", wpa2 ? 1 : 0);
    }

  if (ret == 0 && wpa2)
    {
      pmk[0] = (uint8_t)config->passphrase_length;
      pmk[2] = 1; /* WSEC_PASSPHRASE */
      memcpy(pmk + 4, config->passphrase, config->passphrase_length);
      ret = bcmf_cdc_ioctl(session, 268, true, pmk, sizeof(pmk),
                           NULL, 0, NULL);
    }

  /* Do not retain a passphrase or its echoed ACK in host buffers. */
  {
    volatile uint8_t *p = pmk;
    size_t i;

    for (i = 0; i < sizeof(pmk); i++)
      {
        p[i] = 0;
      }

    for (i = 0; wpa2 && i < sizeof(session->tx); i++)
      {
        ((volatile uint8_t *)session->tx)[i] = 0;
      }

    for (i = 0; wpa2 && i < sizeof(session->rx); i++)
      {
        ((volatile uint8_t *)session->rx)[i] = 0;
      }
  }

  if (ret == 0)
    {
      station->stage = 3;
      station->up_attempted = true;
      ret = bcmf_cdc_ioctl(session, 2, true, NULL, 0, NULL, 0, NULL);
    }

  if (ret == 0)
    {
      station->stage = 4;
      station->event_error = 0;
      station->linked = false;
      station->secured = false;
      write32(join, (uint32_t)config->ssid_length);
      memcpy(join + 4, config->ssid, config->ssid_length);
      memcpy(join + 36, config->bssid, 6);
      ret = bcmf_cdc_ioctl(session, 26, true, join, sizeof(join),
                           NULL, 0, NULL);
    }

  while (ret == 0 && station->event_error == 0 &&
         !(station->linked && (!wpa2 || station->secured)) &&
         station->polls < 2000)
    {
      ret = bcmf_sdpcm_poll(session);
      station->polls++;
      if (ret == -EAGAIN)
        {
          ret = 0;
        }

      if (ret == 0 && station->event_error == 0 &&
          !(station->linked && (!wpa2 || station->secured)))
        {
          ret = session->ops.keepalive(session->ops.context);
          if (ret == 0)
            {
              session->bus->host->ops.delay_us(
                session->bus->host->ops.context, 10000);
            }
        }
    }

  if (ret == 0)
    {
      ret = station->event_error != 0 ? station->event_error :
        station->linked && (!wpa2 || station->secured) ? 0 : -ETIMEDOUT;
    }

  if (ret == 0)
    {
      station->stage = 5;
      ret = bcmf_cdc_ioctl(session, 23, false, NULL, 0,
                           output, 32, &length);
      if (ret == 0 && (length < 6 || !valid_address(output) ||
          (memcmp(config->bssid, zero, 6) != 0 &&
           memcmp(output, config->bssid, 6) != 0)))
        {
          ret = -EPROTO;
        }

      if (ret == 0)
        {
          memcpy(station->bssid, output, 6);
          ret = bcmf_cdc_ioctl(session, 25, false, NULL, 0,
                               output, sizeof(output), &length);
          if (ret == 0 && (length < 36 ||
              little32(output) != config->ssid_length ||
              memcmp(output + 4, config->ssid, config->ssid_length) != 0))
            {
              ret = -EPROTO;
            }
        }
    }

  if (ret == 0 && station->event_error == 0 &&
      station->linked && (!wpa2 || station->secured))
    {
      station->connected = true;
      station->stage = 6;
      return 0;
    }

  if (ret == 0)
    {
      ret = -ENETDOWN;
    }

  return bcmf_station_leave(station) < 0 ? -EUCLEAN : ret;
}
