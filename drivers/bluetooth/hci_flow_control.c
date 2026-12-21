/****************************************************************************
 * drivers/bluetooth/hci_flow_control.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_flow_control.h"

static uint16_t little16(const uint8_t *value)
{
  return (uint16_t)value[0] | (uint16_t)((uint16_t)value[1] << 8);
}

static bool valid(const struct hci_acl_flow_s *flow)
{
  return flow != NULL && flow->identity == flow && flow->ready;
}

static int slot_index(const struct hci_acl_flow_s *flow, uint16_t handle)
{
  for (unsigned int i = 0; i < HCI_ACL_FLOW_MAX_HANDLES; i++)
    {
      if (flow->slots[i].active && flow->slots[i].handle == handle)
        {
          return (int)i;
        }
    }
  return -1;
}

int hci_decode_completed_packets(
  const struct hci_h4_event_packet_s *event,
  struct hci_completed_packets_entry_s *entries,
  unsigned int capacity, unsigned int *entry_count)
{
  if (event == NULL || entries == NULL || entry_count == NULL)
    {
      return -EINVAL;
    }
  if (event->event != HCI_EVENT_NUMBER_OF_COMPLETED_PACKETS)
    {
      return -ENOMSG;
    }
  if (event->length < 1u)
    {
      return -EPROTO;
    }
  unsigned int count = event->payload[0];
  if (count == 0 || count > HCI_ACL_FLOW_MAX_ENTRIES ||
      event->length != 1u + count * 4u)
    {
      return -EPROTO;
    }
  if (capacity < count)
    {
      return -ENOSPC;
    }
  struct hci_completed_packets_entry_s parsed[HCI_ACL_FLOW_MAX_ENTRIES];
  for (unsigned int i = 0; i < count; i++)
    {
      const uint8_t *p = event->payload + 1u + i * 4u;
      uint16_t raw = little16(p);
      if ((raw & ~HCI_ACL_FLOW_HANDLE_MASK) != 0)
        {
          return -EPROTO;
        }
      parsed[i].handle = raw;
      parsed[i].count = little16(p + 2);
    }
  memcpy(entries, parsed,
         count * sizeof(struct hci_completed_packets_entry_s));
  *entry_count = count;
  return 0;
}

int hci_acl_flow_initialize(struct hci_acl_flow_s *flow,
                            uint16_t total_packets)
{
  if (flow == NULL || total_packets == 0 || flow->identity != NULL)
    {
      return -EINVAL;
    }
  memset(flow, 0, sizeof(*flow));
  flow->identity = flow;
  flow->total_packets = total_packets;
  flow->available_packets = total_packets;
  flow->ready = true;
  return 0;
}

int hci_acl_flow_reserve(struct hci_acl_flow_s *flow, uint16_t handle,
                         uint16_t count)
{
  if (!valid(flow) || handle > HCI_ACL_FLOW_HANDLE_MASK || count == 0)
    {
      return -EINVAL;
    }
  if (count > flow->available_packets)
    {
      return -ENOSPC;
    }
  int index = slot_index(flow, handle);
  bool new_slot = false;
  if (index < 0)
    {
      for (unsigned int i = 0; i < HCI_ACL_FLOW_MAX_HANDLES; i++)
        {
          if (!flow->slots[i].active)
            {
              index = (int)i;
              new_slot = true;
              break;
            }
        }
    }
  if (index < 0)
    {
      return -ENOMEM;
    }
  uint16_t pending = new_slot ? 0 : flow->slots[index].pending;
  if ((uint32_t)pending + count > UINT16_MAX)
    {
      return -EOVERFLOW;
    }
  if (new_slot)
    {
      flow->slots[index].active = true;
      flow->slots[index].handle = handle;
    }
  flow->available_packets = (uint16_t)(flow->available_packets - count);
  flow->slots[index].pending = (uint16_t)(pending + count);
  return 0;
}

int hci_acl_flow_complete(struct hci_acl_flow_s *flow,
                          const struct hci_h4_event_packet_s *event,
                          unsigned int *entry_count)
{
  if (!valid(flow) || event == NULL || entry_count == NULL)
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
  uint16_t pending[HCI_ACL_FLOW_MAX_HANDLES];
  for (unsigned int i = 0; i < HCI_ACL_FLOW_MAX_HANDLES; i++)
    {
      pending[i] = flow->slots[i].pending;
    }
  for (unsigned int i = 0; i < count; i++)
    {
      int index = slot_index(flow, entries[i].handle);
      if (index < 0)
        {
          return -ENODEV;
        }
      if (entries[i].count > pending[index])
        {
          return -EPROTO;
        }
      pending[index] = (uint16_t)(pending[index] - entries[i].count);
    }
  for (unsigned int i = 0; i < HCI_ACL_FLOW_MAX_HANDLES; i++)
    {
      flow->slots[i].pending = pending[i];
    }
  for (unsigned int i = 0; i < count; i++)
    {
      uint32_t available = (uint32_t)flow->available_packets +
                           entries[i].count;
      flow->available_packets = available > flow->total_packets ?
        flow->total_packets : (uint16_t)available;
    }
  *entry_count = count;
  return 0;
}

int hci_acl_flow_pending(const struct hci_acl_flow_s *flow, uint16_t handle,
                         uint16_t *pending)
{
  if (!valid(flow) || pending == NULL ||
      handle > HCI_ACL_FLOW_HANDLE_MASK)
    {
      return -EINVAL;
    }
  int index = slot_index(flow, handle);
  if (index < 0)
    {
      return -ENODEV;
    }
  *pending = flow->slots[index].pending;
  return 0;
}

int hci_acl_flow_forget(struct hci_acl_flow_s *flow, uint16_t handle)
{
  if (!valid(flow) || handle > HCI_ACL_FLOW_HANDLE_MASK)
    {
      return -EINVAL;
    }
  int index = slot_index(flow, handle);
  if (index < 0)
    {
      return -ENODEV;
    }
  if (flow->slots[index].pending != 0)
    {
      return -EBUSY;
    }
  memset(&flow->slots[index], 0, sizeof(flow->slots[index]));
  return 0;
}
