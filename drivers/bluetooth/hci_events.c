/****************************************************************************
 * drivers/bluetooth/hci_events.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_events.h"

static uint16_t little16(const uint8_t *value)
{
  return (uint16_t)value[0] | (uint16_t)((uint16_t)value[1] << 8);
}

static int fixed_event(const struct hci_h4_event_packet_s *event,
                       uint8_t code, uint8_t length)
{
  if (event == NULL)
    {
      return -EINVAL;
    }
  if (event->event != code)
    {
      return -ENOMSG;
    }
  return event->length == length ? 0 : -EPROTO;
}

int hci_decode_connection_complete(
  const struct hci_h4_event_packet_s *event,
  struct hci_connection_complete_s *connection)
{
  if (connection == NULL)
    {
      return -EINVAL;
    }
  int ret = fixed_event(event, HCI_EVENT_CONNECTION_COMPLETE, 11u);
  if (ret < 0)
    {
      return ret;
    }
  uint16_t raw = little16(event->payload + 1);
  if ((raw & ~HCI_H4_ACL_HANDLE_MASK) != 0 ||
      event->payload[9] > 2u ||
      event->payload[10] > 1u)
    {
      return -EPROTO;
    }
  struct hci_connection_complete_s parsed;
  memset(&parsed, 0, sizeof(parsed));
  parsed.status = event->payload[0];
  parsed.handle = raw;
  memcpy(parsed.address, event->payload + 3, sizeof(parsed.address));
  parsed.link_type = event->payload[9];
  parsed.encryption_enabled = event->payload[10];
  *connection = parsed;
  return 0;
}

int hci_decode_disconnection_complete(
  const struct hci_h4_event_packet_s *event,
  struct hci_disconnection_complete_s *disconnection)
{
  if (disconnection == NULL)
    {
      return -EINVAL;
    }
  int ret = fixed_event(event, HCI_EVENT_DISCONNECTION_COMPLETE, 4u);
  if (ret < 0)
    {
      return ret;
    }
  uint16_t raw = little16(event->payload + 1);
  if ((raw & ~HCI_H4_ACL_HANDLE_MASK) != 0)
    {
      return -EPROTO;
    }
  struct hci_disconnection_complete_s parsed =
    {event->payload[0], raw, event->payload[3]};
  *disconnection = parsed;
  return 0;
}

int hci_decode_hardware_error(const struct hci_h4_event_packet_s *event,
                              uint8_t *code)
{
  if (code == NULL)
    {
      return -EINVAL;
    }
  int ret = fixed_event(event, HCI_EVENT_HARDWARE_ERROR, 1u);
  if (ret < 0)
    {
      return ret;
    }
  *code = event->payload[0];
  return 0;
}

int hci_decode_encryption_change(
  const struct hci_h4_event_packet_s *event,
  struct hci_encryption_change_s *change)
{
  if (change == NULL)
    {
      return -EINVAL;
    }
  int ret = fixed_event(event, HCI_EVENT_ENCRYPTION_CHANGE, 4u);
  if (ret < 0)
    {
      return ret;
    }
  uint16_t raw = little16(event->payload + 1);
  if ((raw & ~HCI_H4_ACL_HANDLE_MASK) != 0 ||
      event->payload[3] > 1u)
    {
      return -EPROTO;
    }
  struct hci_encryption_change_s parsed =
    {event->payload[0], raw, event->payload[3]};
  *change = parsed;
  return 0;
}

int hci_decode_le_connection_complete(
  const struct hci_h4_event_packet_s *event,
  struct hci_le_connection_complete_s *connection)
{
  if (connection == NULL)
    {
      return -EINVAL;
    }
  if (event == NULL)
    {
      return -EINVAL;
    }
  if (event->event != HCI_EVENT_LE_META ||
      event->length == 0 ||
      event->payload[0] != HCI_LE_SUBEVENT_CONNECTION_COMPLETE)
    {
      return -ENOMSG;
    }
  if (event->length != 19u)
    {
      return -EPROTO;
    }
  const uint8_t *p = event->payload;
  uint16_t raw = little16(p + 2);
  if ((raw & ~HCI_H4_ACL_HANDLE_MASK) != 0 || p[4] > 1u || p[5] > 3u)
    {
      return -EPROTO;
    }
  struct hci_le_connection_complete_s parsed;
  memset(&parsed, 0, sizeof(parsed));
  parsed.status = p[1];
  parsed.handle = raw;
  parsed.role = p[4];
  parsed.address_type = p[5];
  memcpy(parsed.address, p + 6, sizeof(parsed.address));
  parsed.interval = little16(p + 12);
  parsed.latency = little16(p + 14);
  parsed.supervision_timeout = little16(p + 16);
  parsed.master_clock_accuracy = p[18];
  *connection = parsed;
  return 0;
}

int hci_decode_le_ltk_request(const struct hci_h4_event_packet_s *event,
                              struct hci_le_ltk_request_s *request)
{
  if (event == NULL || request == NULL)
    {
      return -EINVAL;
    }
  if (event->event != HCI_EVENT_LE_META || event->length == 0 ||
      event->payload[0] != HCI_LE_SUBEVENT_LTK_REQUEST)
    {
      return -ENOMSG;
    }
  if (event->length != 13u)
    {
      return -EPROTO;
    }
  uint16_t raw = little16(event->payload + 1);
  if ((raw & ~HCI_H4_ACL_HANDLE_MASK) != 0)
    {
      return -EPROTO;
    }
  struct hci_le_ltk_request_s parsed;
  parsed.handle = raw;
  memcpy(parsed.random, event->payload + 3, sizeof(parsed.random));
  parsed.ediv = little16(event->payload + 11);
  *request = parsed;
  return 0;
}

int hci_decode_le_generate_dhkey_complete(
  const struct hci_h4_event_packet_s *event,
  struct hci_le_generate_dhkey_complete_s *complete)
{
  if (event == NULL || complete == NULL)
    {
      return -EINVAL;
    }
  if (event->event != HCI_EVENT_LE_META || event->length == 0 ||
      event->payload[0] != HCI_LE_SUBEVENT_GENERATE_DHKEY_COMPLETE)
    {
      return -ENOMSG;
    }
  if (event->length != 34u)
    {
      return -EPROTO;
    }
  struct hci_le_generate_dhkey_complete_s parsed;
  parsed.status = event->payload[1];
  memcpy(parsed.dhkey, event->payload + 2, sizeof(parsed.dhkey));
  *complete = parsed;
  return 0;
}

int hci_decode_le_advertising_reports(
  const struct hci_h4_event_packet_s *event,
  struct hci_le_advertising_report_s *reports, unsigned int capacity,
  unsigned int *report_count)
{
  if (event == NULL || reports == NULL || report_count == NULL)
    {
      return -EINVAL;
    }
  if (event->event != HCI_EVENT_LE_META || event->length == 0 ||
      event->payload[0] != HCI_LE_SUBEVENT_ADVERTISING_REPORT)
    {
      return -ENOMSG;
    }
  if (event->length < 2u)
    {
      return -EPROTO;
    }
  unsigned int expected = event->payload[1];
  if (expected == 0 || expected > HCI_LE_ADVERTISING_REPORT_MAX)
    {
      return -EPROTO;
    }

  unsigned int offset = 2;
  for (unsigned int i = 0; i < expected; i++)
    {
      if (offset > event->length || event->length - offset < 9u)
        {
          return -EPROTO;
        }
      uint8_t data_length = event->payload[offset + 8];
      if (data_length > HCI_LE_ADVERTISING_DATA_MAX ||
          event->payload[offset] > 4u || event->payload[offset + 1] > 3u ||
          event->length - offset - 9u < (unsigned int)data_length + 1u)
        {
          return -EPROTO;
        }
      offset += 10u + data_length;
    }
  if (offset != event->length)
    {
      return -EPROTO;
    }
  if (capacity < expected)
    {
      return -ENOSPC;
    }

  offset = 2;
  for (unsigned int i = 0; i < expected; i++)
    {
      const uint8_t *p = event->payload + offset;
      reports[i].event_type = p[0];
      reports[i].address_type = p[1];
      memcpy(reports[i].address, p + 2, sizeof(reports[i].address));
      reports[i].data_length = p[8];
      reports[i].data = p + 9;
      reports[i].rssi = (int8_t)p[9 + reports[i].data_length];
      offset += 10u + reports[i].data_length;
    }
  *report_count = expected;
  return 0;
}
