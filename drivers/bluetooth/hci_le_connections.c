/****************************************************************************
 * drivers/bluetooth/hci_le_connections.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_le_connections.h"

static bool valid(struct hci_le_connections_s *connections)
{
  return connections != NULL && connections->identity == connections &&
         connections->transport != NULL &&
         connections->transport->identity == connections->transport;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int find_slot(const struct hci_le_connections_s *connections,
                     uint16_t handle)
{
  for (unsigned int i = 0; i < HCI_LE_CONNECTION_SLOTS; i++)
    {
      if (connections->slots[i].active &&
          connections->slots[i].handle == handle)
        {
          return (int)i;
        }
    }
  return -1;
}

int hci_le_connections_initialize(struct hci_le_connections_s *connections,
                                  struct hci_transport_s *transport)
{
  if (connections == NULL || transport == NULL ||
      transport->identity != transport || connections->identity != NULL)
    {
      return -EINVAL;
    }
  if (transport->fault)
    {
      return -EUCLEAN;
    }
  memset(connections, 0, sizeof(*connections));
  connections->transport = transport;
  connections->identity = connections;
  return 0;
}

int hci_le_connections_add(
  struct hci_le_connections_s *connections,
  const struct hci_le_connection_complete_s *result)
{
  if (!valid(connections))
    {
      return -ENODEV;
    }
  if (connections->transport->fault)
    {
      return -EUCLEAN;
    }
  if (result == NULL || result->status != 0 ||
      result->handle > HCI_H4_ACL_HANDLE_MASK ||
      find_slot(connections, result->handle) >= 0)
    {
      return -EINVAL;
    }
  for (unsigned int i = 0; i < HCI_LE_CONNECTION_SLOTS; i++)
    {
      struct hci_le_connection_slot_s *slot = &connections->slots[i];
      if (!slot->active)
        {
          memset(slot, 0, sizeof(*slot));
          slot->handle = result->handle;
          slot->address_type = result->address_type;
          memcpy(slot->address, result->address, sizeof(slot->address));
          slot->active = true;
          return 0;
        }
    }
  return -ENOMEM;
}

int hci_le_connections_disconnect(
  struct hci_le_connections_s *connections, uint16_t handle, uint8_t reason,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!valid(connections))
    {
      return -ENODEV;
    }
  int index = find_slot(connections, handle);
  if (index < 0)
    {
      return -ENODEV;
    }
  if (connections->slots[index].disconnecting)
    {
      return -EBUSY;
    }
  if (reason == 0 || handle > HCI_H4_ACL_HANDLE_MASK)
    {
      return -EINVAL;
    }
  int ret = hci_controller_disconnect(
    connections->transport, handle, reason, timeout_us, event_callback,
    event_argument);
  if (ret < 0)
    {
      return ret;
    }
  connections->slots[index].disconnecting = true;
  return 0;
}

int hci_le_connections_event(
  struct hci_le_connections_s *connections,
  const struct hci_h4_event_packet_s *event, bool *handled)
{
  if (!valid(connections))
    {
      return -ENODEV;
    }
  if (event == NULL || handled == NULL)
    {
      return -EINVAL;
    }
  *handled = false;
  if (event->event == HCI_EVENT_DISCONNECTION_COMPLETE)
    {
      struct hci_disconnection_complete_s result;
      int ret = hci_decode_disconnection_complete(event, &result);
      if (ret < 0)
        {
          return ret;
        }
      int index = find_slot(connections, result.handle);
      if (index >= 0)
        {
          *handled = true;
          connections->last_disconnection = result;
          connections->last_disconnection_valid = true;
          if (result.status == 0)
            {
              memset(&connections->slots[index], 0,
                     sizeof(connections->slots[index]));
            }
          else
            {
              connections->slots[index].disconnecting = false;
            }
          return 0;
        }
    }
  return 0;
}

struct connections_event_s
{
  struct hci_le_connections_s *connections;
  hci_transport_event_fn callback;
  void *argument;
};

static int connections_event(void *argument,
                             const struct hci_h4_event_packet_s *event)
{
  struct connections_event_s *route = argument;
  bool handled;
  int ret = hci_le_connections_event(route->connections, event, &handled);
  if (ret < 0)
    {
      return ret;
    }
  if (handled)
    {
      return 0;
    }
  if (route->callback == NULL)
    {
      return -ENOMSG;
    }
  return normal(route->callback(route->argument, event));
}

int hci_le_connections_receive(
  struct hci_le_connections_s *connections, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  bool *received)
{
  if (!valid(connections))
    {
      return -ENODEV;
    }
  if (received == NULL)
    {
      return -EINVAL;
    }
  struct connections_event_s route =
    {connections, event_callback, event_argument};
  return hci_transport_poll(connections->transport, timeout_us,
                            connections_event, &route, NULL, NULL, received);
}

int hci_le_connections_uninitialize(struct hci_le_connections_s *connections)
{
  if (!valid(connections))
    {
      return -ENODEV;
    }
  if (connections->transport->fault)
    {
      return -EUCLEAN;
    }
  for (unsigned int i = 0; i < HCI_LE_CONNECTION_SLOTS; i++)
    {
      if (connections->slots[i].active)
        {
          return -EBUSY;
        }
    }
  memset(connections, 0, sizeof(*connections));
  return 0;
}
