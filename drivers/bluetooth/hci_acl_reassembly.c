/****************************************************************************
 * drivers/bluetooth/hci_acl_reassembly.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_acl_reassembly.h"

static struct hci_acl_reassembly_slot_s *
find_slot(struct hci_acl_reassembly_s *reassembly, uint16_t handle)
{
  for (unsigned int i = 0; i < HCI_ACL_REASSEMBLY_SLOTS; i++)
    {
      if (reassembly->slots[i].active &&
          reassembly->slots[i].handle == handle)
        {
          return &reassembly->slots[i];
        }
    }
  return NULL;
}

static struct hci_acl_reassembly_slot_s *
allocate_slot(struct hci_acl_reassembly_s *reassembly, uint16_t handle)
{
  for (unsigned int i = 0; i < HCI_ACL_REASSEMBLY_SLOTS; i++)
    {
      if (!reassembly->slots[i].active)
        {
          memset(&reassembly->slots[i], 0, sizeof(reassembly->slots[i]));
          reassembly->slots[i].active = true;
          reassembly->slots[i].handle = handle;
          return &reassembly->slots[i];
        }
    }
  return NULL;
}

static uint16_t little16(const uint8_t *value)
{
  return (uint16_t)value[0] | (uint16_t)((uint16_t)value[1] << 8);
}

static int update_total(struct hci_acl_reassembly_slot_s *slot)
{
  if (slot->total == 0 && slot->received >= 2u)
    {
      uint32_t total = (uint32_t)little16(slot->pdu) + 4u;
      if (total > HCI_ACL_REASSEMBLY_MAX_PDU)
        {
          slot->active = false;
          return -ENOSPC;
        }
      slot->total = (uint16_t)total;
      if (slot->received > slot->total)
        {
          slot->active = false;
          return -EPROTO;
        }
    }
  return 0;
}

static int publish(struct hci_acl_reassembly_slot_s *slot,
                   struct hci_acl_reassembly_result_s *result)
{
  if (slot->total < 4u || slot->received != slot->total)
    {
      slot->active = false;
      return -EPROTO;
    }
  result->handle = slot->handle;
  result->connection_channel = little16(slot->pdu + 2);
  result->payload = slot->pdu + 4;
  result->payload_length = (uint16_t)(slot->total - 4u);
  result->pdu_length = slot->total;
  slot->active = false;
  return 1;
}

void hci_acl_reassembly_begin(struct hci_acl_reassembly_s *reassembly)
{
  if (reassembly != NULL)
    {
      memset(reassembly, 0, sizeof(*reassembly));
    }
}

int hci_acl_reassembly_feed(struct hci_acl_reassembly_s *reassembly,
                            const struct hci_h4_acl_packet_s *packet,
                            struct hci_acl_reassembly_result_s *result)
{
  if (reassembly == NULL || packet == NULL || result == NULL ||
      packet->length > HCI_H4_ACL_MAX_PAYLOAD ||
      packet->length > HCI_ACL_REASSEMBLY_MAX_PDU)
    {
      return -EINVAL;
    }
  if (packet->pb > HCI_ACL_PB_COMPLETE)
    {
      return -EINVAL;
    }

  if (packet->pb == HCI_ACL_PB_CONTINUATION)
    {
      struct hci_acl_reassembly_slot_s *slot =
        find_slot(reassembly, packet->handle);
      if (packet->length == 0)
        {
          if (slot != NULL)
            {
              slot->active = false;
            }
          return -EINVAL;
        }
      if (slot == NULL ||
          (uint32_t)slot->received + packet->length >
            HCI_ACL_REASSEMBLY_MAX_PDU)
        {
          if (slot != NULL)
            {
              slot->active = false;
            }
          return -EPROTO;
        }
      memcpy(slot->pdu + slot->received, packet->payload, packet->length);
      slot->received = (uint16_t)(slot->received + packet->length);
      int ret = update_total(slot);
      if (ret < 0)
        {
          return ret;
        }
      if (slot->total != 0 && slot->received == slot->total)
        {
          return publish(slot, result);
        }
      if (slot->total != 0 && slot->received > slot->total)
        {
          slot->active = false;
          return -EPROTO;
        }
      return 0;
    }

  struct hci_acl_reassembly_slot_s *old =
    find_slot(reassembly, packet->handle);
  if (old != NULL)
    {
      old->active = false;
    }
  if (packet->length == 0 ||
      packet->length > HCI_ACL_REASSEMBLY_MAX_PDU)
    {
      return -EPROTO;
    }
  struct hci_acl_reassembly_slot_s *slot =
    allocate_slot(reassembly, packet->handle);
  if (slot == NULL)
    {
      return -ENOSPC;
    }
  memcpy(slot->pdu, packet->payload, packet->length);
  slot->received = packet->length;
  int ret = update_total(slot);
  if (ret < 0)
    {
      return ret;
    }
  if (packet->pb == HCI_ACL_PB_COMPLETE)
    {
      if (slot->total == 0 || slot->received != slot->total)
        {
          slot->active = false;
          return -EPROTO;
        }
      return publish(slot, result);
    }
  if (slot->total != 0 && slot->received == slot->total)
    {
      return publish(slot, result);
    }
  if (slot->total != 0 && slot->received > slot->total)
    {
      slot->active = false;
      return -EPROTO;
    }
  return 0;
}
