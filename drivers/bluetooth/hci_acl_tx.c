/****************************************************************************
 * drivers/bluetooth/hci_acl_tx.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_acl_tx.h"

static bool valid(const struct hci_acl_tx_s *tx)
{
  return tx != NULL && tx->identity == tx && tx->transport != NULL &&
         tx->transport->identity == tx->transport;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int slot_by_handle(const struct hci_acl_tx_s *tx, uint16_t handle)
{
  for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
    {
      if (tx->slots[i].active && tx->slots[i].handle == handle)
        {
          return (int)i;
        }
    }
  return -1;
}

int hci_acl_tx_initialize(struct hci_acl_tx_s *tx,
                          struct hci_transport_s *transport,
                          uint16_t mtu, uint16_t total_packets)
{
  if (tx == NULL || transport == NULL ||
      transport->identity != transport || mtu == 0 ||
      mtu > HCI_H4_ACL_MAX_PAYLOAD || total_packets == 0 ||
      tx->identity != NULL)
    {
      return -EINVAL;
    }
  if (transport->fault)
    {
      return -EUCLEAN;
    }
  memset(tx, 0, sizeof(*tx));
  tx->transport = transport;
  tx->mtu = mtu;
  tx->total_packets = total_packets;
  int ret = hci_acl_flow_initialize(&tx->flow, total_packets);
  if (ret < 0)
    {
      memset(tx, 0, sizeof(*tx));
      return ret;
    }
  tx->identity = tx;
  return 0;
}

int hci_acl_tx_queue(struct hci_acl_tx_s *tx, uint16_t handle,
                     const uint8_t *payload, size_t payload_length)
{
  if (!valid(tx) || tx->fault || tx->transport->fault)
    {
      return valid(tx) ? -EUCLEAN : -ENODEV;
    }
  if (handle > HCI_H4_ACL_HANDLE_MASK || payload == NULL ||
      payload_length == 0 || payload_length > HCI_ACL_TX_MAX_PAYLOAD)
    {
      return -EINVAL;
    }
  if (slot_by_handle(tx, handle) >= 0)
    {
      return -EBUSY;
    }
  int index = -1;
  for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
    {
      if (!tx->slots[i].active)
        {
          index = (int)i;
          break;
        }
    }
  if (index < 0)
    {
      return -ENOMEM;
    }

  struct hci_acl_tx_slot_s *slot = &tx->slots[index];
  memmove(slot->payload, payload, payload_length);
  slot->handle = handle;
  slot->length = (uint16_t)payload_length;
  slot->sent = 0;
  slot->packets_sent = 0;
  slot->packets_completed = 0;
  slot->active = true;
  return 0;
}

int hci_acl_tx_send_one(struct hci_acl_tx_s *tx, unsigned int timeout_us)
{
  if (!valid(tx))
    {
      return -ENODEV;
    }
  if (tx->fault || tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  if (tx->flow.available_packets == 0)
    {
      return 0;
    }

  for (unsigned int offset = 0; offset < HCI_ACL_TX_SLOTS; offset++)
    {
      unsigned int index = (tx->next_slot + offset) % HCI_ACL_TX_SLOTS;
      struct hci_acl_tx_slot_s *slot = &tx->slots[index];
      if (!slot->active || slot->sent == slot->length)
        {
          continue;
        }

      uint16_t remaining = (uint16_t)(slot->length - slot->sent);
      uint16_t chunk = remaining > tx->mtu ? tx->mtu : remaining;
      uint8_t pb = slot->length <= tx->mtu ? HCI_ACL_PB_COMPLETE :
                   slot->sent == 0 ? HCI_ACL_PB_FIRST_FLUSHABLE :
                   HCI_ACL_PB_CONTINUATION;
      int ret = hci_acl_flow_reserve(&tx->flow, slot->handle, 1);
      if (ret < 0)
        {
          return ret;
        }
      ret = normal(hci_transport_send_acl(tx->transport, slot->handle, pb,
                                          0, slot->payload + slot->sent,
                                          chunk, timeout_us));
      if (ret < 0)
        {
          tx->fault = true;
          return ret;
        }
      slot->sent = (uint16_t)(slot->sent + chunk);
      slot->packets_sent++;
      tx->next_slot = (uint8_t)((index + 1u) % HCI_ACL_TX_SLOTS);
      return 1;
    }
  return 0;
}

int hci_acl_tx_sent(const struct hci_acl_tx_s *tx, uint16_t handle,
                    bool *sent)
{
  if (!valid(tx))
    {
      return -ENODEV;
    }
  if (sent == NULL || handle > HCI_H4_ACL_HANDLE_MASK)
    {
      return -EINVAL;
    }
  if (tx->fault || tx->transport->fault)
    {
      return -EUCLEAN;
    }
  int index = slot_by_handle(tx, handle);
  if (index < 0)
    {
      return -ENODEV;
    }
  *sent = tx->slots[index].sent == tx->slots[index].length &&
          tx->slots[index].packets_sent != 0;
  return 0;
}

int hci_acl_tx_complete_event(struct hci_acl_tx_s *tx,
                              const struct hci_h4_event_packet_s *event,
                              unsigned int *entry_count)
{
  if (!valid(tx))
    {
      return -ENODEV;
    }
  if (tx->fault || tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (event == NULL || entry_count == NULL)
    {
      return -EINVAL;
    }
  struct hci_completed_packets_entry_s entries[HCI_ACL_FLOW_MAX_ENTRIES];
  unsigned int count;
  int ret = hci_decode_completed_packets(event, entries,
                                         HCI_ACL_FLOW_MAX_ENTRIES, &count);
  if (ret < 0)
    {
      return ret;
    }

  uint16_t completed[HCI_ACL_TX_SLOTS];
  for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
    {
      completed[i] = tx->slots[i].packets_completed;
    }
  for (unsigned int i = 0; i < count; i++)
    {
      int index = slot_by_handle(tx, entries[i].handle);
      if (index < 0)
        {
          return -ENODEV;
        }
      uint16_t outstanding =
        (uint16_t)(tx->slots[index].packets_sent - completed[index]);
      if (entries[i].count > outstanding)
        {
          return -EPROTO;
        }
      completed[index] =
        (uint16_t)(completed[index] + entries[i].count);
    }

  unsigned int flow_count;
  ret = hci_acl_flow_complete(&tx->flow, event, &flow_count);
  if (ret < 0)
    {
      return ret;
    }
  for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
    {
      struct hci_acl_tx_slot_s *slot = &tx->slots[i];
      slot->packets_completed = completed[i];
      if (slot->active && slot->sent == slot->length &&
          slot->packets_completed == slot->packets_sent)
        {
          ret = hci_acl_flow_forget(&tx->flow, slot->handle);
          if (ret < 0)
            {
              return ret;
            }
          memset(slot, 0, sizeof(*slot));
        }
    }
  *entry_count = flow_count;
  return 0;
}

struct receive_route_s
{
  struct hci_acl_tx_s *tx;
  hci_transport_event_fn callback;
  void *argument;
};

static int receive_event(void *argument,
                         const struct hci_h4_event_packet_s *event)
{
  struct receive_route_s *route = argument;
  unsigned int count;
  int ret = hci_acl_tx_complete_event(route->tx, event, &count);
  if (ret != -ENOMSG)
    {
      return ret;
    }
  if (route->callback == NULL)
    {
      return -ENOMSG;
    }
  return normal(route->callback(route->argument, event));
}

int hci_acl_tx_receive(struct hci_acl_tx_s *tx, unsigned int timeout_us,
                       hci_transport_event_fn event_callback,
                       void *event_argument,
                       hci_transport_acl_fn acl_callback,
                       void *acl_argument, bool *received)
{
  if (!valid(tx))
    {
      return -ENODEV;
    }
  if (tx->fault || tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (received == NULL || timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  struct receive_route_s route = {tx, event_callback, event_argument};
  int ret = hci_transport_poll(tx->transport, timeout_us, receive_event,
                               &route, acl_callback, acl_argument, received);
  if (ret < 0 && (ret != -ETIMEDOUT || tx->transport->fault))
    {
      tx->fault = true;
    }
  return ret;
}

static int reset_state(struct hci_acl_tx_s *tx, unsigned int *discarded)
{
  unsigned int dropped = 0;
  for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
    {
      if (tx->slots[i].active)
        {
          dropped++;
        }
    }
  struct hci_transport_s *transport = tx->transport;
  uint16_t mtu = tx->mtu;
  uint16_t total_packets = tx->total_packets;
  memset(tx, 0, sizeof(*tx));
  tx->transport = transport;
  tx->mtu = mtu;
  tx->total_packets = total_packets;
  int ret = hci_acl_flow_initialize(&tx->flow, total_packets);
  if (ret < 0)
    {
      memset(tx, 0, sizeof(*tx));
      return ret;
    }
  tx->identity = tx;
  *discarded = dropped;
  return 0;
}

int hci_acl_tx_recover(struct hci_acl_tx_s *tx, unsigned int *discarded)
{
  if (!valid(tx) || discarded == NULL)
    {
      return valid(tx) ? -EINVAL : -ENODEV;
    }
  if (!tx->fault && !tx->transport->fault)
    {
      return -EINVAL;
    }
  return reset_state(tx, discarded);
}

int hci_acl_tx_reset(struct hci_acl_tx_s *tx, unsigned int *discarded)
{
  if (!valid(tx) || discarded == NULL)
    {
      return valid(tx) ? -EINVAL : -ENODEV;
    }
  return reset_state(tx, discarded);
}

int hci_acl_tx_uninitialize(struct hci_acl_tx_s *tx)
{
  if (!valid(tx))
    {
      return -ENODEV;
    }
  if (tx->fault || tx->transport->fault)
    {
      return -EUCLEAN;
    }
  for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
    {
      if (tx->slots[i].active)
        {
          return -EBUSY;
        }
    }
  memset(tx, 0, sizeof(*tx));
  return 0;
}
