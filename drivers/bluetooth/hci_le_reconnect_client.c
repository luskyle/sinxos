/****************************************************************************
 * drivers/bluetooth/hci_le_reconnect_client.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_le_reconnect_client.h"
#include "hci_events.h"

#define LTK_REPLY_NONE 0u
#define LTK_REPLY_POSITIVE 1u
#define LTK_REPLY_NEGATIVE 2u

static bool valid(const struct hci_le_reconnect_client_s *client)
{
  return client != NULL && client->identity == client &&
         client->transport != NULL &&
         client->transport->identity == client->transport &&
         client->bond_store != NULL &&
         client->bond_store->identity == client->bond_store;
}

static bool healthy(const struct hci_le_reconnect_client_s *client)
{
  return valid(client) && client->state != HCI_LE_RECONNECT_FAULT &&
         !client->transport->fault;
}

static void secure_zero(void *buffer, size_t length)
{
  volatile uint8_t *bytes = buffer;
  while (length-- != 0)
    {
      *bytes++ = 0;
    }
}

static bool all_zero(const uint8_t *bytes, size_t length)
{
  uint8_t value = 0;
  for (size_t i = 0; i < length; i++)
    {
      value |= bytes[i];
    }
  return value == 0;
}

static bool method_supports_mitm(uint8_t method)
{
  return method == HCI_LE_BOND_PAIRING_NUMERIC_COMPARISON ||
         method == HCI_LE_BOND_PAIRING_PASSKEY_DISPLAY ||
         method == HCI_LE_BOND_PAIRING_PASSKEY_ENTRY;
}

static void erase_bond(struct hci_le_reconnect_client_s *client)
{
  secure_zero(&client->bond, sizeof(client->bond));
  client->ltk_reply = LTK_REPLY_NONE;
}

static int fail(struct hci_le_reconnect_client_s *client, int error)
{
  erase_bond(client);
  client->state = HCI_LE_RECONNECT_FAULT;
  return error;
}

int hci_le_reconnect_client_initialize(
  struct hci_le_reconnect_client_s *client, struct hci_transport_s *transport,
  const struct hci_le_bond_store_s *bond_store, uint16_t handle,
  uint8_t peer_address_type, const uint8_t peer_address[6],
  uint8_t min_key_size, bool require_mitm)
{
  if (client == NULL || client->identity != NULL || transport == NULL ||
      transport->identity != transport || transport->fault ||
      bond_store == NULL || bond_store->identity != bond_store ||
      handle > HCI_H4_ACL_HANDLE_MASK || peer_address_type > 1 ||
      peer_address == NULL ||
      min_key_size < SMP_MIN_ENCRYPTION_KEY_SIZE ||
      min_key_size > SMP_MAX_ENCRYPTION_KEY_SIZE)
    {
      return -EINVAL;
    }
  memset(client, 0, sizeof(*client));
  client->transport = transport;
  client->bond_store = bond_store;
  client->handle = handle;
  client->peer_address_type = peer_address_type;
  memcpy(client->peer_address, peer_address, sizeof(client->peer_address));
  client->min_key_size = min_key_size;
  client->require_mitm = require_mitm ? 1u : 0u;
  client->state = HCI_LE_RECONNECT_IDLE;
  client->identity = client;
  return 0;
}

int hci_le_reconnect_client_start(
  struct hci_le_reconnect_client_s *client, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (!healthy(client))
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_LE_RECONNECT_IDLE)
    {
      return -EBUSY;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  struct hci_le_bond_record_s record;
  memset(&record, 0, sizeof(record));
  int ret = hci_le_bond_store_find(
    client->bond_store, client->peer_address_type, client->peer_address,
    &record);
  if (ret < 0)
    {
      secure_zero(&record, sizeof(record));
      return ret;
    }
  if (record.encryption_key_size < client->min_key_size ||
      (client->require_mitm != 0 &&
       !method_supports_mitm(record.pairing_method)))
    {
      secure_zero(&record, sizeof(record));
      return -EACCES;
    }
  client->bond = record;
  secure_zero(&record, sizeof(record));
  client->timeout_us = timeout_us;
  client->event_callback = event_callback;
  client->event_argument = event_argument;
  const uint8_t zero[8] = {0};
  ret = hci_controller_le_start_encryption(
    client->transport, client->handle, zero, 0, client->bond.ltk,
    timeout_us, event_callback, event_argument);
  if (ret < 0)
    {
      erase_bond(client);
      return ret;
    }
  client->state = HCI_LE_RECONNECT_WAIT_ENCRYPTION;
  return 0;
}

struct reconnect_event_s
{
  struct hci_le_reconnect_client_s *client;
  hci_transport_event_fn callback;
  void *argument;
};

static int reconnect_event(void *argument,
                           const struct hci_h4_event_packet_s *event)
{
  struct reconnect_event_s *route = argument;
  struct hci_le_reconnect_client_s *client = route->client;
  if (event->event == HCI_EVENT_ENCRYPTION_CHANGE)
    {
      struct hci_encryption_change_s change;
      int ret = hci_decode_encryption_change(event, &change);
      if (ret < 0)
        {
          return ret;
        }
      if (change.handle == client->handle)
        {
          if (change.status == 0 && change.encryption_enabled == 1)
            {
              client->state = HCI_LE_RECONNECT_ENCRYPTED;
            }
          else
            {
              erase_bond(client);
              client->state = HCI_LE_RECONNECT_FAILED;
            }
          return 0;
        }
    }
  if (event->event == HCI_EVENT_LE_META)
    {
      if (event->length == 0)
        {
          return -EPROTO;
        }
      if (event->payload[0] == HCI_LE_SUBEVENT_LTK_REQUEST)
        {
          struct hci_le_ltk_request_s request;
          int ret = hci_decode_le_ltk_request(event, &request);
          if (ret < 0)
            {
              return ret;
            }
          if (request.handle == client->handle)
            {
              if (client->ltk_reply != LTK_REPLY_NONE)
                {
                  return -EPROTO;
                }
              client->ltk_reply = request.ediv == 0 &&
                all_zero(request.random, sizeof(request.random)) ?
                LTK_REPLY_POSITIVE : LTK_REPLY_NEGATIVE;
              return 0;
            }
        }
    }
  if (event->event == HCI_EVENT_DISCONNECTION_COMPLETE)
    {
      struct hci_disconnection_complete_s disconnected;
      int ret = hci_decode_disconnection_complete(event, &disconnected);
      if (ret < 0)
        {
          return ret;
        }
      if (disconnected.handle == client->handle)
        {
          if (route->callback != NULL)
            {
              ret = route->callback(route->argument, event);
              if (ret != 0)
                {
                  return ret > 0 ? -EIO : ret;
                }
            }
          erase_bond(client);
          client->state = HCI_LE_RECONNECT_FAILED;
          return 0;
        }
    }
  if (route->callback == NULL)
    {
      return -ENOMSG;
    }
  int ret = route->callback(route->argument, event);
  return ret > 0 ? -EIO : ret;
}

static int step_inner(
  struct hci_le_reconnect_client_s *client, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (!healthy(client))
    {
      return -EUCLEAN;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  if (client->state == HCI_LE_RECONNECT_IDLE ||
      client->state == HCI_LE_RECONNECT_ENCRYPTED ||
      client->state == HCI_LE_RECONNECT_FAILED)
    {
      return HCI_LE_RECONNECT_WAIT;
    }
  client->timeout_us = timeout_us;
  client->event_callback = event_callback;
  client->event_argument = event_argument;
  struct reconnect_event_s route = {client, event_callback, event_argument};
  bool received;
  int ret = hci_transport_poll(client->transport, timeout_us, reconnect_event,
                               &route, NULL, NULL, &received);
  if (ret < 0 && ret != -ETIMEDOUT)
    {
      return fail(client, ret);
    }
  if (client->ltk_reply != LTK_REPLY_NONE)
    {
      uint8_t reply = client->ltk_reply;
      client->ltk_reply = LTK_REPLY_NONE;
      if (reply == LTK_REPLY_POSITIVE)
        {
          ret = hci_controller_le_ltk_request_reply(
            client->transport, client->handle, client->bond.ltk, timeout_us,
            reconnect_event, &route);
        }
      else
        {
          ret = hci_controller_le_ltk_request_negative_reply(
            client->transport, client->handle, timeout_us, reconnect_event,
            &route);
        }
      if (ret < 0)
        {
          return fail(client, ret);
        }
    }
  if (client->state == HCI_LE_RECONNECT_ENCRYPTED)
    {
      return HCI_LE_RECONNECT_ENCRYPTED_ACTION;
    }
  if (client->state == HCI_LE_RECONNECT_FAILED)
    {
      return HCI_LE_RECONNECT_FAILED_ACTION;
    }
  return HCI_LE_RECONNECT_WAIT;
}

int hci_le_reconnect_client_step(
  struct hci_le_reconnect_client_s *client, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->stepping)
    {
      return -EBUSY;
    }
  client->stepping = true;
  int ret = step_inner(client, timeout_us, event_callback, event_argument);
  client->stepping = false;
  return ret;
}

int hci_le_reconnect_client_uninitialize(
  struct hci_le_reconnect_client_s *client)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  secure_zero(client, sizeof(*client));
  return 0;
}
