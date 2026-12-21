/****************************************************************************
 * drivers/bluetooth/gatt_client.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "gatt_client.h"

#define GATT_TRANSACTION_NONE 0u
#define GATT_TRANSACTION_MTU 1u
#define GATT_TRANSACTION_SERVICES 2u
#define GATT_TRANSACTION_CHARACTERISTICS 3u
#define GATT_TRANSACTION_DESCRIPTORS 4u
#define GATT_TRANSACTION_READ 5u
#define GATT_TRANSACTION_WRITE 6u
#define GATT_TRANSACTION_READ_BLOB 7u
#define GATT_TRANSACTION_CONFIRM 8u
#define GATT_TRANSACTION_LONG_FIRST 9u
#define GATT_TRANSACTION_LONG_BLOB 10u
#define GATT_TRANSACTION_LONG_PREPARE 11u
#define GATT_TRANSACTION_LONG_EXECUTE 12u

static uint16_t little16(const uint8_t *value)
{
  return (uint16_t)value[0] | (uint16_t)((uint16_t)value[1] << 8);
}

static bool valid(struct hci_gatt_client_s *client)
{
  return client != NULL && client->identity == client &&
         client->tx != NULL && client->tx->identity == client->tx;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int fail(struct hci_gatt_client_s *client, int error)
{
  client->long_read_active = false;
  client->long_write_active = false;
  client->long_write_execute_pending = false;
  client->long_write_cancel_pending = false;
  client->long_write_handle = 0;
  client->long_write_offset = 0;
  client->long_write_length = 0;
  client->long_write_chunk_offset = 0;
  client->long_write_chunk_length = 0;
  memset(client->long_write_value, 0, sizeof(client->long_write_value));
  client->state = HCI_GATT_CLIENT_FAULT;
  return normal(error);
}

static void reset_long_write(struct hci_gatt_client_s *client)
{
  client->long_write_active = false;
  client->long_write_execute_pending = false;
  client->long_write_cancel_pending = false;
  client->long_write_handle = 0;
  client->long_write_offset = 0;
  client->long_write_length = 0;
  client->long_write_chunk_offset = 0;
  client->long_write_chunk_length = 0;
  memset(client->long_write_value, 0, sizeof(client->long_write_value));
}

static int complete_long_read(struct hci_gatt_client_s *client)
{
  memcpy(client->value, client->long_read_value, sizeof(client->value));
  client->value_handle = client->long_read_handle;
  client->value_offset = 0;
  client->value_length = client->long_read_length;
  client->long_read_active = false;
  client->result = HCI_GATT_CLIENT_LONG_READ_COMPLETE;
  client->state = HCI_GATT_CLIENT_IDLE;
  return 0;
}

static int queue_request(struct hci_gatt_client_s *client,
                         const uint8_t *att, size_t att_length,
                         uint8_t expected_opcode, uint8_t transaction,
                         bool preserve_long)
{
  if (client->long_write_active &&
      transaction != GATT_TRANSACTION_LONG_PREPARE &&
      transaction != GATT_TRANSACTION_LONG_EXECUTE)
    {
      return -EBUSY;
    }
  uint8_t frame[L2CAP_BASIC_HEADER_SIZE + ATT_MAX_PDU];
  size_t frame_length;
  int ret = l2cap_basic_encode(ATT_CID_FIXED, att, att_length, frame,
                               sizeof(frame), &frame_length);
  if (ret < 0)
    {
      return ret;
    }
  ret = hci_acl_tx_queue(client->tx, client->handle, frame, frame_length);
  if (ret < 0)
    {
      return ret;
    }
  hci_acl_reassembly_begin(&client->reassembly);
  client->expected_opcode = expected_opcode;
  client->transaction = transaction;
  client->peer_mtu = 0;
  client->error_code = 0;
  client->service_count = 0;
  memset(client->services, 0, sizeof(client->services));
  client->characteristic_count = 0;
  memset(client->characteristics, 0, sizeof(client->characteristics));
  client->descriptor_count = 0;
  memset(client->descriptors, 0, sizeof(client->descriptors));
  client->value_handle = 0;
  client->value_offset = 0;
  client->value_length = 0;
  client->pending_read_offset = 0;
  memset(client->value, 0, sizeof(client->value));
  client->write_handle = 0;
  client->write_length = 0;
  client->pending_write_handle = 0;
  client->pending_write_length = 0;
  client->pending_subscription = false;
  client->pending_subscription_mask = 0;
  if (!preserve_long)
    {
      client->long_read_active = false;
      client->long_read_handle = 0;
      client->long_read_length = 0;
      memset(client->long_read_value, 0, sizeof(client->long_read_value));
    }
  client->result = HCI_GATT_CLIENT_NONE;
  client->state = HCI_GATT_CLIENT_SENDING;
  return 0;
}

int hci_gatt_client_initialize(struct hci_gatt_client_s *client,
                               struct hci_acl_tx_s *tx, uint16_t handle,
                               uint16_t local_mtu)
{
  if (client == NULL || tx == NULL || tx->identity != tx ||
      client->identity != NULL || handle > HCI_H4_ACL_HANDLE_MASK ||
      local_mtu < ATT_MIN_MTU || local_mtu > ATT_MAX_PDU)
    {
      return -EINVAL;
    }
  if (tx->fault || tx->transport == NULL || tx->transport->fault)
    {
      return -EUCLEAN;
    }
  memset(client, 0, sizeof(*client));
  client->tx = tx;
  client->handle = handle;
  client->local_mtu = local_mtu;
  client->mtu = ATT_MIN_MTU;
  hci_acl_reassembly_begin(&client->reassembly);
  client->identity = client;
  return 0;
}

int hci_gatt_client_exchange_mtu(struct hci_gatt_client_s *client)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE)
    {
      return -EBUSY;
    }
  uint8_t att[3];
  size_t att_length;
  int ret = att_encode_exchange_mtu(ATT_OP_EXCHANGE_MTU_REQUEST,
                                    client->local_mtu, att, sizeof(att),
                                    &att_length);
  if (ret < 0)
    {
      return ret;
    }
  return queue_request(client, att, att_length,
                       ATT_OP_EXCHANGE_MTU_REQUEST, GATT_TRANSACTION_MTU,
                       false);
}

int hci_gatt_client_discover_primary_services(
  struct hci_gatt_client_s *client, uint16_t start_handle,
  uint16_t end_handle)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE)
    {
      return -EBUSY;
    }
  if (start_handle == 0 || start_handle > end_handle)
    {
      return -EINVAL;
    }
  const uint8_t uuid[2] = {0x00, 0x28};
  uint8_t att[7];
  size_t att_length;
  int ret = att_encode_read_by_type_request(start_handle, end_handle, uuid,
                                            sizeof(uuid), att, sizeof(att),
                                            &att_length);
  if (ret < 0)
    {
      return ret;
    }
  client->request_start = start_handle;
  client->request_end = end_handle;
  ret = queue_request(client, att, att_length,
                      ATT_OP_READ_BY_TYPE_REQUEST, GATT_TRANSACTION_SERVICES,
                      false);
  if (ret < 0)
    {
      client->request_start = 0;
      client->request_end = 0;
    }
  return ret;
}

int hci_gatt_client_discover_characteristics(
  struct hci_gatt_client_s *client, uint16_t start_handle,
  uint16_t end_handle)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE)
    {
      return -EBUSY;
    }
  if (start_handle == 0 || start_handle > end_handle)
    {
      return -EINVAL;
    }
  const uint8_t uuid[2] = {0x03, 0x28};
  uint8_t att[7];
  size_t att_length;
  int ret = att_encode_read_by_type_request(start_handle, end_handle, uuid,
                                            sizeof(uuid), att, sizeof(att),
                                            &att_length);
  if (ret < 0)
    {
      return ret;
    }
  client->request_start = start_handle;
  client->request_end = end_handle;
  ret = queue_request(client, att, att_length,
                      ATT_OP_READ_BY_TYPE_REQUEST,
                      GATT_TRANSACTION_CHARACTERISTICS, false);
  if (ret < 0)
    {
      client->request_start = 0;
      client->request_end = 0;
    }
  return ret;
}

int hci_gatt_client_discover_descriptors(
  struct hci_gatt_client_s *client, uint16_t start_handle,
  uint16_t end_handle)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE)
    {
      return -EBUSY;
    }
  if (start_handle == 0 || start_handle > end_handle)
    {
      return -EINVAL;
    }
  uint8_t att[5];
  size_t att_length;
  int ret = att_encode_find_information_request(start_handle, end_handle,
                                                att, sizeof(att),
                                                &att_length);
  if (ret < 0)
    {
      return ret;
    }
  client->request_start = start_handle;
  client->request_end = end_handle;
  ret = queue_request(client, att, att_length,
                      ATT_OP_FIND_INFORMATION_REQUEST,
                      GATT_TRANSACTION_DESCRIPTORS, false);
  if (ret < 0)
    {
      client->request_start = 0;
      client->request_end = 0;
    }
  return ret;
}

int hci_gatt_client_read_attribute(struct hci_gatt_client_s *client,
                                   uint16_t handle)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE)
    {
      return -EBUSY;
    }
  if (handle == 0)
    {
      return -EINVAL;
    }
  uint8_t att[3];
  size_t att_length;
  int ret = att_encode_read_request(handle, att, sizeof(att), &att_length);
  if (ret < 0)
    {
      return ret;
    }
  ret = queue_request(client, att, att_length, ATT_OP_READ_REQUEST,
                      GATT_TRANSACTION_READ, false);
  if (ret == 0)
    {
      client->value_handle = handle;
      client->pending_read_offset = 0;
    }
  return ret;
}

int hci_gatt_client_read_blob(struct hci_gatt_client_s *client,
                              uint16_t handle, uint16_t offset)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE)
    {
      return -EBUSY;
    }
  if (handle == 0)
    {
      return -EINVAL;
    }
  uint8_t att[5];
  size_t att_length;
  int ret = att_encode_read_blob_request(handle, offset, att, sizeof(att),
                                         &att_length);
  if (ret < 0)
    {
      return ret;
    }
  ret = queue_request(client, att, att_length, ATT_OP_READ_BLOB_REQUEST,
                      GATT_TRANSACTION_READ_BLOB, false);
  if (ret == 0)
    {
      client->value_handle = handle;
      client->pending_read_offset = offset;
    }
  return ret;
}

int hci_gatt_client_read_long_start(struct hci_gatt_client_s *client,
                                    uint16_t handle)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE)
    {
      return -EBUSY;
    }
  if (handle == 0)
    {
      return -EINVAL;
    }
  uint8_t att[3];
  size_t att_length;
  int ret = att_encode_read_request(handle, att, sizeof(att), &att_length);
  if (ret < 0)
    {
      return ret;
    }
  ret = queue_request(client, att, att_length, ATT_OP_READ_REQUEST,
                      GATT_TRANSACTION_LONG_FIRST, true);
  if (ret == 0)
    {
      client->value_handle = handle;
      client->long_read_active = true;
      client->long_read_handle = handle;
      client->long_read_length = 0;
      memset(client->long_read_value, 0, sizeof(client->long_read_value));
    }
  return ret;
}

int hci_gatt_client_read_long_continue(struct hci_gatt_client_s *client)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE)
    {
      return -EBUSY;
    }
  if (!client->long_read_active ||
      client->long_read_length >= HCI_GATT_MAX_VALUE)
    {
      return -EINVAL;
    }
  uint16_t offset = client->long_read_length;
  uint8_t att[5];
  size_t att_length;
  int ret = att_encode_read_blob_request(client->long_read_handle, offset,
                                         att, sizeof(att), &att_length);
  if (ret < 0)
    {
      return ret;
    }
  ret = queue_request(client, att, att_length, ATT_OP_READ_BLOB_REQUEST,
                      GATT_TRANSACTION_LONG_BLOB, true);
  if (ret == 0)
    {
      client->pending_read_offset = offset;
    }
  return ret;
}

int hci_gatt_client_write_long_start(struct hci_gatt_client_s *client,
                                     uint16_t handle, const uint8_t *value,
                                     size_t value_length)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE ||
      client->long_read_active || client->long_write_active)
    {
      return -EBUSY;
    }
  if (handle == 0 || value == NULL || value_length == 0)
    {
      return -EINVAL;
    }
  if (value_length > HCI_GATT_MAX_VALUE)
    {
      return -ENOSPC;
    }
  size_t chunk_limit = client->mtu - 5u;
  size_t chunk_length = value_length < chunk_limit ?
    value_length : chunk_limit;
  uint8_t att[ATT_MAX_PDU];
  size_t att_length;
  int ret = att_encode_prepare_write(ATT_OP_PREPARE_WRITE_REQUEST, handle,
                                     0, value, chunk_length, att, sizeof(att),
                                     &att_length);
  if (ret < 0)
    {
      return ret;
    }
  ret = queue_request(client, att, att_length,
                      ATT_OP_PREPARE_WRITE_REQUEST,
                      GATT_TRANSACTION_LONG_PREPARE, true);
  if (ret == 0)
    {
      client->long_write_active = true;
      client->long_write_handle = handle;
      client->long_write_offset = 0;
      client->long_write_length = (uint16_t)value_length;
      client->long_write_chunk_offset = 0;
      client->long_write_chunk_length = (uint16_t)chunk_length;
      memset(client->long_write_value, 0,
             sizeof(client->long_write_value));
      memcpy(client->long_write_value, value, value_length);
    }
  return ret;
}

int hci_gatt_client_write_long_continue(struct hci_gatt_client_s *client)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE)
    {
      return -EBUSY;
    }
  if (!client->long_write_active ||
      client->long_write_execute_pending ||
      client->long_write_cancel_pending)
    {
      return -EINVAL;
    }
  uint8_t att[ATT_MAX_PDU];
  size_t att_length;
  int ret;
  if (client->long_write_offset < client->long_write_length)
    {
      size_t chunk_limit = client->mtu - 5u;
      size_t remaining = client->long_write_length -
                         client->long_write_offset;
      size_t chunk_length = remaining < chunk_limit ?
        remaining : chunk_limit;
      ret = att_encode_prepare_write(
        ATT_OP_PREPARE_WRITE_REQUEST, client->long_write_handle,
        client->long_write_offset,
        client->long_write_value + client->long_write_offset,
        chunk_length, att, sizeof(att), &att_length);
      if (ret < 0)
        {
          return ret;
        }
      ret = queue_request(client, att, att_length,
                          ATT_OP_PREPARE_WRITE_REQUEST,
                          GATT_TRANSACTION_LONG_PREPARE, true);
      if (ret == 0)
        {
          client->long_write_chunk_offset = client->long_write_offset;
          client->long_write_chunk_length = (uint16_t)chunk_length;
        }
      return ret;
    }
  if (client->long_write_offset == client->long_write_length)
    {
      ret = att_encode_execute_write_request(1, att, sizeof(att),
                                             &att_length);
      if (ret < 0)
        {
          return ret;
        }
      ret = queue_request(client, att, att_length,
                          ATT_OP_EXECUTE_WRITE_REQUEST,
                          GATT_TRANSACTION_LONG_EXECUTE, true);
      if (ret == 0)
        {
          client->long_write_execute_pending = true;
        }
      return ret;
    }
  return -EINVAL;
}

int hci_gatt_client_write_long_cancel(struct hci_gatt_client_s *client)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE)
    {
      return -EBUSY;
    }
  if (!client->long_write_active ||
      client->long_write_execute_pending ||
      client->long_write_cancel_pending)
    {
      return -EINVAL;
    }
  uint8_t att[ATT_MAX_PDU];
  size_t att_length;
  int ret = att_encode_execute_write_request(0, att, sizeof(att),
                                             &att_length);
  if (ret < 0)
    {
      return ret;
    }
  ret = queue_request(client, att, att_length,
                      ATT_OP_EXECUTE_WRITE_REQUEST,
                      GATT_TRANSACTION_LONG_EXECUTE, true);
  if (ret == 0)
    {
      client->long_write_cancel_pending = true;
    }
  return ret;
}

int hci_gatt_client_write_attribute(struct hci_gatt_client_s *client,
                                    uint16_t handle, const uint8_t *value,
                                    size_t value_length)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE)
    {
      return -EBUSY;
    }
  if (handle == 0 || (value_length != 0 && value == NULL))
    {
      return -EINVAL;
    }
  if (value_length > HCI_GATT_MAX_VALUE ||
      value_length > client->mtu - 3u)
    {
      return -ENOSPC;
    }
  uint8_t att[ATT_MAX_PDU];
  size_t att_length;
  int ret = att_encode_write(ATT_OP_WRITE_REQUEST, handle, value,
                             value_length, att, sizeof(att), &att_length);
  if (ret < 0)
    {
      return ret;
    }
  ret = queue_request(client, att, att_length, ATT_OP_WRITE_REQUEST,
                      GATT_TRANSACTION_WRITE, false);
  if (ret == 0)
    {
      client->pending_write_handle = handle;
      client->pending_write_length = (uint16_t)value_length;
    }
  return ret;
}

int hci_gatt_client_subscribe(struct hci_gatt_client_s *client,
                              uint16_t descriptor_handle,
                              bool notifications, bool indications)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (descriptor_handle == 0)
    {
      return -EINVAL;
    }
  uint16_t mask = (notifications ? 1u : 0u) | (indications ? 2u : 0u);
  uint8_t value[2] = {(uint8_t)mask, 0};
  int ret = hci_gatt_client_write_attribute(client, descriptor_handle,
                                            value, sizeof(value));
  if (ret == 0)
    {
      client->pending_subscription = true;
      client->pending_subscription_mask = mask;
    }
  return ret;
}

int hci_gatt_client_clear_notification(struct hci_gatt_client_s *client)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  client->notification_valid = false;
  memset(&client->notification, 0, sizeof(client->notification));
  return 0;
}

int hci_gatt_client_confirm_indication(struct hci_gatt_client_s *client)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE)
    {
      return -EBUSY;
    }
  if (!client->notification_valid || !client->notification.indication)
    {
      return -EINVAL;
    }
  uint8_t att[1];
  size_t att_length;
  int ret = att_encode_confirmation(att, sizeof(att), &att_length);
  if (ret < 0)
    {
      return ret;
    }
  ret = queue_request(client, att, att_length, 0, GATT_TRANSACTION_CONFIRM,
                      false);
  if (ret == 0)
    {
      client->notification_valid = false;
      memset(&client->notification, 0, sizeof(client->notification));
    }
  return ret;
}

int hci_gatt_client_pump(struct hci_gatt_client_s *client,
                         unsigned int timeout_us)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  if (client->state != HCI_GATT_CLIENT_SENDING)
    {
      return 0;
    }
  int ret = hci_acl_tx_send_one(client->tx, timeout_us);
  if (ret < 0)
    {
      return fail(client, ret);
    }
  bool sent;
  int query = hci_acl_tx_sent(client->tx, client->handle, &sent);
  if (query < 0)
    {
      return fail(client, query);
    }
  if (sent)
    {
      if (client->transaction == GATT_TRANSACTION_CONFIRM)
        {
          client->result = HCI_GATT_CLIENT_CONFIRMATION_SENT;
          client->state = HCI_GATT_CLIENT_IDLE;
        }
      else
        {
          client->state = HCI_GATT_CLIENT_WAITING;
        }
    }
  return ret;
}

static int dispatch_att(struct hci_gatt_client_s *client,
                        const struct l2cap_basic_frame_s *frame)
{
  if (frame->cid != ATT_CID_FIXED)
    {
      return fail(client, -EPROTONOSUPPORT);
    }
  struct att_pdu_s pdu;
  int ret = att_parse(frame->payload, frame->payload_length, &pdu);
  if (ret < 0)
    {
      return fail(client, ret);
    }
  if (pdu.opcode == ATT_OP_NOTIFICATION ||
      pdu.opcode == ATT_OP_INDICATION)
    {
      struct att_handle_value_s value;
      ret = att_decode_notification(&pdu, pdu.opcode, &value);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      if (value.handle == 0 || client->notification_valid ||
          (uint32_t)pdu.length + 1u > client->mtu ||
          value.value_length > HCI_GATT_MAX_VALUE)
        {
          return fail(client, client->notification_valid ? -EBUSY : -EPROTO);
        }
      struct hci_gatt_notification_s notification;
      memset(&notification, 0, sizeof(notification));
      notification.handle = value.handle;
      notification.value_length = value.value_length;
      notification.indication = pdu.opcode == ATT_OP_INDICATION;
      if (value.value_length != 0)
        {
          memcpy(notification.value, value.value, value.value_length);
        }
      client->notification = notification;
      client->notification_valid = true;
      return 0;
    }
  if (client->state != HCI_GATT_CLIENT_WAITING)
    {
      return fail(client, -EPROTO);
    }
  if (pdu.opcode == ATT_OP_ERROR_RESPONSE)
    {
      struct att_error_response_s error;
      ret = att_decode_error_response(&pdu, &error);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      if (error.request_opcode != client->expected_opcode)
        {
          return fail(client, -EPROTO);
        }
      client->error_code = error.error_code;
      client->long_read_active = false;
      if (client->long_write_active)
        {
          reset_long_write(client);
        }
      client->result = HCI_GATT_CLIENT_ERROR_RESPONSE;
      client->state = HCI_GATT_CLIENT_IDLE;
      return 0;
    }
  if (client->transaction == GATT_TRANSACTION_LONG_PREPARE &&
      pdu.opcode == ATT_OP_PREPARE_WRITE_RESPONSE)
    {
      struct att_prepare_write_s response;
      ret = att_decode_prepare_write(&pdu, ATT_OP_PREPARE_WRITE_RESPONSE,
                                     &response);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      if (!client->long_write_active ||
          client->long_write_execute_pending ||
          client->long_write_cancel_pending ||
          client->long_write_offset != client->long_write_chunk_offset ||
          client->long_write_chunk_length == 0 ||
          (uint32_t)client->long_write_chunk_offset +
            client->long_write_chunk_length > client->long_write_length ||
          response.handle != client->long_write_handle ||
          response.offset != client->long_write_chunk_offset ||
          response.value_length != client->long_write_chunk_length ||
          memcmp(response.value,
                 client->long_write_value + client->long_write_chunk_offset,
                 client->long_write_chunk_length) != 0)
        {
          return fail(client, -EPROTO);
        }
      client->long_write_offset =
        (uint16_t)(client->long_write_chunk_offset +
                   client->long_write_chunk_length);
      client->result = client->long_write_offset == client->long_write_length ?
        HCI_GATT_CLIENT_LONG_WRITE_READY_EXECUTE :
        HCI_GATT_CLIENT_LONG_WRITE_CONTINUE;
      client->state = HCI_GATT_CLIENT_IDLE;
      return 0;
    }
  if (client->transaction == GATT_TRANSACTION_LONG_EXECUTE &&
      pdu.opcode == ATT_OP_EXECUTE_WRITE_RESPONSE)
    {
      ret = att_decode_execute_write_response(&pdu);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      if (!client->long_write_active ||
          client->long_write_execute_pending ==
            client->long_write_cancel_pending)
        {
          return fail(client, -EPROTO);
        }
      if (client->long_write_execute_pending &&
          (client->long_write_offset != client->long_write_length ||
           (uint32_t)client->long_write_chunk_offset +
             client->long_write_chunk_length != client->long_write_offset))
        {
          return fail(client, -EPROTO);
        }
      uint8_t result = client->long_write_execute_pending ?
        HCI_GATT_CLIENT_LONG_WRITE_COMPLETE :
        HCI_GATT_CLIENT_LONG_WRITE_CANCELLED;
      reset_long_write(client);
      client->result = result;
      client->state = HCI_GATT_CLIENT_IDLE;
      return 0;
    }
  if (client->transaction == GATT_TRANSACTION_MTU &&
      pdu.opcode == ATT_OP_EXCHANGE_MTU_RESPONSE)
    {
      uint16_t peer;
      ret = att_decode_exchange_mtu(&pdu, ATT_OP_EXCHANGE_MTU_RESPONSE,
                                    &peer);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      client->peer_mtu = peer;
      client->mtu = peer < client->local_mtu ? peer : client->local_mtu;
      client->result = HCI_GATT_CLIENT_MTU_COMPLETE;
      client->state = HCI_GATT_CLIENT_IDLE;
      return 0;
    }
  if (client->transaction == GATT_TRANSACTION_SERVICES &&
      pdu.opcode == ATT_OP_READ_BY_TYPE_RESPONSE)
    {
      struct att_read_by_type_response_s response;
      ret = att_decode_read_by_type_response(&pdu, &response);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      if ((response.entry_length != 4 && response.entry_length != 18) ||
          response.count == 0)
        {
          return fail(client, -EPROTO);
        }
      if (response.count > HCI_GATT_MAX_SERVICES)
        {
          return fail(client, -ENOSPC);
        }
      struct hci_gatt_service_s services[HCI_GATT_MAX_SERVICES];
      memset(services, 0, sizeof(services));
      uint16_t previous = 0;
      for (unsigned int i = 0; i < response.count; i++)
        {
          const uint8_t *entry = response.entries +
                                 i * response.entry_length;
          uint16_t handle = little16(entry);
          if (handle == 0 || handle < client->request_start ||
              handle > client->request_end ||
              (i != 0 && handle <= previous))
            {
              return fail(client, -EPROTO);
            }
          services[i].start_handle = handle;
          services[i].uuid_length = (uint8_t)(response.entry_length - 2u);
          memcpy(services[i].uuid, entry + 2, services[i].uuid_length);
          previous = handle;
        }
      for (unsigned int i = 0; i < response.count; i++)
        {
          services[i].end_handle = i + 1u < response.count ?
            (uint16_t)(services[i + 1u].start_handle - 1u) :
            client->request_end;
        }
      memcpy(client->services, services, sizeof(services));
      client->service_count = (uint8_t)response.count;
      client->result = HCI_GATT_CLIENT_SERVICES_COMPLETE;
      client->state = HCI_GATT_CLIENT_IDLE;
      return 0;
    }
  if (client->transaction == GATT_TRANSACTION_CHARACTERISTICS &&
      pdu.opcode == ATT_OP_READ_BY_TYPE_RESPONSE)
    {
      struct att_read_by_type_response_s response;
      ret = att_decode_read_by_type_response(&pdu, &response);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      if ((response.entry_length != 7 && response.entry_length != 21) ||
          response.count == 0)
        {
          return fail(client, -EPROTO);
        }
      if (response.count > HCI_GATT_MAX_CHARACTERISTICS)
        {
          return fail(client, -ENOSPC);
        }
      struct hci_gatt_characteristic_s characteristics[
        HCI_GATT_MAX_CHARACTERISTICS];
      memset(characteristics, 0, sizeof(characteristics));
      uint16_t previous = 0;
      for (unsigned int i = 0; i < response.count; i++)
        {
          const uint8_t *entry = response.entries +
                                 i * response.entry_length;
          uint16_t declaration = little16(entry);
          uint16_t value = little16(entry + 3);
          if (declaration == 0 || declaration < client->request_start ||
              declaration > client->request_end ||
              (i != 0 && declaration <= previous) ||
              value != (uint16_t)(declaration + 1u) ||
              value > client->request_end)
            {
              return fail(client, -EPROTO);
            }
          characteristics[i].declaration_handle = declaration;
          characteristics[i].value_handle = value;
          characteristics[i].properties = entry[2];
          characteristics[i].uuid_length =
            (uint8_t)(response.entry_length - 5u);
          memcpy(characteristics[i].uuid, entry + 5,
                 characteristics[i].uuid_length);
          previous = declaration;
        }
      memcpy(client->characteristics, characteristics,
             sizeof(characteristics));
      client->characteristic_count = (uint8_t)response.count;
      client->result = HCI_GATT_CLIENT_CHARACTERISTICS_COMPLETE;
      client->state = HCI_GATT_CLIENT_IDLE;
      return 0;
    }
  if (client->transaction == GATT_TRANSACTION_DESCRIPTORS &&
      pdu.opcode == ATT_OP_FIND_INFORMATION_RESPONSE)
    {
      struct att_find_information_response_s response;
      ret = att_decode_find_information_response(&pdu, &response);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      if (response.count == 0)
        {
          return fail(client, -EPROTO);
        }
      if (response.count > HCI_GATT_MAX_DESCRIPTORS)
        {
          return fail(client, -ENOSPC);
        }
      struct hci_gatt_descriptor_s descriptors[HCI_GATT_MAX_DESCRIPTORS];
      memset(descriptors, 0, sizeof(descriptors));
      uint16_t previous = 0;
      for (unsigned int i = 0; i < response.count; i++)
        {
          const uint8_t *entry = response.entries + i * response.entry_size;
          uint16_t handle = little16(entry);
          if (handle == 0 || handle < client->request_start ||
              handle > client->request_end ||
              (i != 0 && handle <= previous))
            {
              return fail(client, -EPROTO);
            }
          descriptors[i].handle = handle;
          descriptors[i].uuid_length = (uint8_t)(response.entry_size - 2u);
          memcpy(descriptors[i].uuid, entry + 2, descriptors[i].uuid_length);
          previous = handle;
        }
      memcpy(client->descriptors, descriptors, sizeof(descriptors));
      client->descriptor_count = (uint8_t)response.count;
      client->result = HCI_GATT_CLIENT_DESCRIPTORS_COMPLETE;
      client->state = HCI_GATT_CLIENT_IDLE;
      return 0;
    }
  if (client->transaction == GATT_TRANSACTION_READ &&
      pdu.opcode == ATT_OP_READ_RESPONSE)
    {
      struct att_handle_value_s response;
      ret = att_decode_read_response(&pdu, &response);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      if (response.value_length > HCI_GATT_MAX_VALUE ||
          response.value_length > client->mtu - 1u)
        {
          return fail(client, -EPROTO);
        }
      uint8_t value[HCI_GATT_MAX_VALUE];
      memset(value, 0, sizeof(value));
      if (response.value_length != 0)
        {
          memcpy(value, response.value, response.value_length);
        }
      memcpy(client->value, value, sizeof(value));
      client->value_offset = 0;
      client->value_length = response.value_length;
      client->result = HCI_GATT_CLIENT_READ_COMPLETE;
      client->state = HCI_GATT_CLIENT_IDLE;
      return 0;
    }
  if (client->transaction == GATT_TRANSACTION_READ_BLOB &&
      pdu.opcode == ATT_OP_READ_BLOB_RESPONSE)
    {
      struct att_handle_value_s response;
      ret = att_decode_read_response(&pdu, &response);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      if (response.value_length > HCI_GATT_MAX_VALUE ||
          response.value_length > client->mtu - 1u)
        {
          return fail(client, -EPROTO);
        }
      uint8_t value[HCI_GATT_MAX_VALUE];
      memset(value, 0, sizeof(value));
      if (response.value_length != 0)
        {
          memcpy(value, response.value, response.value_length);
        }
      memcpy(client->value, value, sizeof(value));
      client->value_offset = client->pending_read_offset;
      client->value_length = response.value_length;
      client->result = HCI_GATT_CLIENT_READ_BLOB_COMPLETE;
      client->state = HCI_GATT_CLIENT_IDLE;
      return 0;
    }
  if ((client->transaction == GATT_TRANSACTION_LONG_FIRST &&
       pdu.opcode == ATT_OP_READ_RESPONSE) ||
      (client->transaction == GATT_TRANSACTION_LONG_BLOB &&
       pdu.opcode == ATT_OP_READ_BLOB_RESPONSE))
    {
      struct att_handle_value_s response;
      ret = att_decode_read_response(&pdu, &response);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      unsigned int limit = client->mtu - 1u;
      if (!client->long_read_active || response.value_length > limit ||
          response.value_length > HCI_GATT_MAX_VALUE)
        {
          return fail(client, -EPROTO);
        }
      if (client->transaction == GATT_TRANSACTION_LONG_BLOB &&
          client->pending_read_offset != client->long_read_length)
        {
          return fail(client, -EPROTO);
        }
      uint32_t total = (uint32_t)client->long_read_length +
                       response.value_length;
      if (total > HCI_GATT_MAX_VALUE)
        {
          return fail(client, -ENOSPC);
        }
      if (response.value_length != 0)
        {
          memcpy(client->long_read_value + client->long_read_length,
                 response.value, response.value_length);
        }
      client->long_read_length = (uint16_t)total;
      if (response.value_length < limit ||
          client->long_read_length == HCI_GATT_MAX_VALUE)
        {
          return complete_long_read(client);
        }
      client->result = HCI_GATT_CLIENT_LONG_READ_CONTINUE;
      client->state = HCI_GATT_CLIENT_IDLE;
      return 0;
    }
  if (client->transaction == GATT_TRANSACTION_WRITE &&
      pdu.opcode == ATT_OP_WRITE_RESPONSE)
    {
      ret = att_decode_write_response(&pdu);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      client->write_handle = client->pending_write_handle;
      client->write_length = client->pending_write_length;
      if (client->pending_subscription)
        {
          client->subscription_handle = client->pending_write_handle;
          client->subscription_mask = client->pending_subscription_mask;
          client->subscription_active =
            client->pending_subscription_mask != 0;
        }
      client->result = HCI_GATT_CLIENT_WRITE_COMPLETE;
      client->state = HCI_GATT_CLIENT_IDLE;
      return 0;
    }
  return fail(client, -EPROTO);
}

struct gatt_receive_s
{
  struct hci_gatt_client_s *client;
  hci_transport_event_fn callback;
  void *argument;
};

static int gatt_event(void *argument,
                      const struct hci_h4_event_packet_s *event)
{
  struct gatt_receive_s *route = argument;
  if (route->callback == NULL)
    {
      return -ENOMSG;
    }
  return normal(route->callback(route->argument, event));
}

static int gatt_acl(void *argument,
                    const struct hci_h4_acl_packet_s *packet)
{
  struct gatt_receive_s *route = argument;
  struct hci_gatt_client_s *client = route->client;
  struct hci_acl_reassembly_result_s acl;
  int ret = hci_acl_reassembly_feed(&client->reassembly, packet, &acl);
  if (ret <= 0)
    {
      return ret < 0 ? fail(client, ret) : 0;
    }
  struct l2cap_basic_frame_s frame;
  ret = l2cap_frame_from_acl(&acl, &frame);
  if (ret < 0)
    {
      return fail(client, ret);
    }
  return dispatch_att(client, &frame);
}

int hci_gatt_client_receive(
  struct hci_gatt_client_s *client, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  bool *received)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (received == NULL)
    {
      return -EINVAL;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE &&
      client->state != HCI_GATT_CLIENT_SENDING &&
      client->state != HCI_GATT_CLIENT_WAITING)
    {
      return -EINVAL;
    }
  struct gatt_receive_s route =
    {client, event_callback, event_argument};
  int ret = hci_acl_tx_receive(client->tx, timeout_us, gatt_event, &route,
                               gatt_acl, &route, received);
  if (ret < 0 && ret != -ETIMEDOUT)
    {
      return fail(client, ret);
    }
  return ret;
}

int hci_gatt_client_uninitialize(struct hci_gatt_client_s *client)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE || client->long_read_active ||
      client->long_write_active || client->notification_valid)
    {
      return -EBUSY;
    }
  memset(client, 0, sizeof(*client));
  return 0;
}
