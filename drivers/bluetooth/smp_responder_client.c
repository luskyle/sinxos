/****************************************************************************
 * drivers/bluetooth/smp_responder_client.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "smp_responder_client.h"
#include "hci_events.h"

static bool valid(const struct hci_smp_responder_client_s *client)
{
  return client != NULL && client->identity == client && client->tx != NULL &&
         client->tx->identity == client->tx &&
         client->tx->transport != NULL &&
         client->tx->transport->identity == client->tx->transport;
}

static bool healthy(const struct hci_smp_responder_client_s *client)
{
  return valid(client) && client->state != HCI_SMP_RESPONDER_CLIENT_FAULT &&
         !client->tx->fault && !client->tx->transport->fault;
}

static bool tx_slot_active(const struct hci_smp_responder_client_s *client,
                           uint16_t handle)
{
  for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
    {
      if (client->tx->slots[i].active &&
          client->tx->slots[i].handle == handle)
        {
          return true;
        }
    }
  return false;
}

static bool tx_has_free_slot(const struct hci_smp_responder_client_s *client)
{
  for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
    {
      if (!client->tx->slots[i].active)
        {
          return true;
        }
    }
  return false;
}

static void erase_distribution(struct hci_smp_responder_client_s *client)
{
  client->identity_irk_received = false;
  client->received_key_mask = 0;
  client->peer_identity_address_type = 0;
  memset(client->peer_identity_address, 0,
         sizeof(client->peer_identity_address));
  memset(client->peer_irk, 0, sizeof(client->peer_irk));
  memset(client->peer_csrk, 0, sizeof(client->peer_csrk));
  client->distribution_length = 0;
  memset(client->distribution_input, 0, sizeof(client->distribution_input));
  client->local_distribution_active = false;
  client->complete_after_local_send = false;
  client->receive_after_local_send = false;
  client->local_distribution_mask = 0;
  client->local_distribution_stage = 0;
}

static int fail(struct hci_smp_responder_client_s *client, int error)
{
  erase_distribution(client);
  client->state = HCI_SMP_RESPONDER_CLIENT_FAULT;
  return error;
}

static int client_rng(void *argument, uint8_t *output, size_t length)
{
  struct hci_smp_responder_client_s *client = argument;
  size_t offset = 0;
  while (offset < length)
    {
      uint8_t random[8];
      int ret = hci_controller_le_rand(
        client->tx->transport, random, client->timeout_us,
        client->event_callback, client->event_argument);
      if (ret < 0)
        {
          return ret;
        }
      size_t copy = length - offset < sizeof(random) ?
        length - offset : sizeof(random);
      memcpy(output + offset, random, copy);
      offset += copy;
    }
  return 0;
}

int hci_smp_responder_client_initialize(
  struct hci_smp_responder_client_s *client, struct hci_acl_tx_s *tx,
  uint16_t handle,
  const struct hci_smp_responder_client_config_s *config)
{
  if (client == NULL || tx == NULL || config == NULL ||
      tx->identity != tx || client->identity != NULL ||
      handle > HCI_H4_ACL_HANDLE_MASK)
    {
      return -EINVAL;
    }
  if (tx->fault || tx->transport == NULL || tx->transport->identity !=
      tx->transport || tx->transport->fault)
    {
      return -EUCLEAN;
    }
  for (unsigned int i = 0; i < HCI_ACL_TX_SLOTS; i++)
    {
      if (tx->slots[i].active && tx->slots[i].handle == handle)
        {
          return -EBUSY;
        }
    }
  struct hci_smp_responder_config_s responder_config =
    {config->local_address, config->peer_address, config->io_capability,
     config->auth_req, config->initiator_key_distribution, client_rng, client,
     config->passkey_available, config->passkey,
     config->responder_key_distribution, config->local_irk,
     config->local_csrk};
  memset(client, 0, sizeof(*client));
  client->tx = tx;
  client->handle = handle;
  client->identity = client;
  int ret = hci_smp_responder_initialize(&client->responder,
                                         &responder_config);
  if (ret < 0)
    {
      memset(client, 0, sizeof(*client));
      return ret;
    }
  hci_acl_reassembly_begin(&client->reassembly);
  client->state = HCI_SMP_RESPONDER_CLIENT_IDLE;
  return 0;
}

static int queue_smp(struct hci_smp_responder_client_s *client,
                     const uint8_t *pdu, size_t length, bool terminal)
{
  uint8_t frame[L2CAP_BASIC_HEADER_SIZE + SMP_MAX_PDU];
  size_t frame_length;
  int ret = l2cap_basic_encode(SMP_CID_FIXED, pdu, length, frame,
                               sizeof(frame), &frame_length);
  if (ret < 0)
    {
      return fail(client, ret);
    }
  ret = hci_acl_tx_queue(client->tx, client->handle, frame, frame_length);
  if (ret < 0)
    {
      return ret == -EBUSY || ret == -ENOMEM ? ret : fail(client, ret);
    }
  hci_acl_reassembly_begin(&client->reassembly);
  client->terminal_after_send = terminal;
  client->wait_encryption_after_send = false;
  client->state = HCI_SMP_RESPONDER_CLIENT_SENDING;
  return 0;
}

static void begin_local_distribution(
  struct hci_smp_responder_client_s *client, uint8_t mask,
  bool receive_after)
{
  client->local_distribution_mask = mask;
  client->local_distribution_stage = 0;
  client->local_distribution_active = mask != 0;
  client->complete_after_local_send = mask != 0 && !receive_after;
  client->receive_after_local_send = mask != 0 && receive_after;
}

static int next_local_distribution(
  struct hci_smp_responder_client_s *client, uint8_t *output,
  size_t capacity, size_t *length, bool *last)
{
  uint8_t stage = client->local_distribution_stage;
  uint8_t mask = client->local_distribution_mask;
  if (stage == 0 && (mask & SMP_DIST_IDENTITY_KEY) == 0)
    {
      stage = 2;
    }
  switch (stage)
    {
      case 0:
        {
          int ret = smp_encode_identity_information(
            client->responder.config.local_irk, output, capacity, length);
          *last = false;
          client->local_distribution_stage = 1;
          return ret;
        }
      case 1:
        {
          int ret = smp_encode_identity_address(
            client->responder.config.local_address.type,
            client->responder.config.local_address.address, output,
            capacity, length);
          *last = (mask & SMP_DIST_SIGNING_KEY) == 0;
          client->local_distribution_stage = 2;
          return ret;
        }
      case 2:
        if ((mask & SMP_DIST_SIGNING_KEY) != 0)
          {
            int ret = smp_encode_signing_information(
              client->responder.config.local_csrk, output, capacity, length);
            client->local_distribution_stage = 3;
            *last = true;
            return ret;
          }
        return -ENOENT;
      default:
        return -EINVAL;
    }
}

static int queue_local_distribution(
  struct hci_smp_responder_client_s *client)
{
  uint8_t pdu[SMP_MAX_PDU];
  size_t length;
  bool last;
  uint8_t stage = client->local_distribution_stage;
  int ret = next_local_distribution(client, pdu, sizeof(pdu), &length,
                                    &last);
  if (ret < 0)
    {
      client->local_distribution_stage = stage;
      return fail(client, ret);
    }
  ret = queue_smp(client, pdu, length, false);
  if (ret < 0)
    {
      client->local_distribution_stage = stage;
      return ret;
    }
  if (last)
    {
      client->local_distribution_active = false;
    }
  return HCI_SMP_RESPONDER_CLIENT_SEND_PDU;
}

int hci_smp_responder_client_start(struct hci_smp_responder_client_s *client,
                         unsigned int timeout_us,
                         hci_transport_event_fn event_callback,
                         void *event_argument)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (!healthy(client))
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_SMP_RESPONDER_CLIENT_IDLE ||
      timeout_us == 0 || timeout_us > 1000000u)
    {
      return client->state != HCI_SMP_RESPONDER_CLIENT_IDLE ? -EBUSY : -EINVAL;
    }
  if (tx_slot_active(client, client->handle) ||
      !tx_has_free_slot(client))
    {
      return -EBUSY;
    }
  client->timeout_us = timeout_us;
  client->event_callback = event_callback;
  client->event_argument = event_argument;
  int ret = hci_smp_responder_start(&client->responder);
  if (ret < 0)
    {
      return ret;
    }
  client->state = HCI_SMP_RESPONDER_CLIENT_WAITING;
  return 0;
}

struct smp_event_s
{
  struct hci_smp_responder_client_s *client;
  hci_transport_event_fn callback;
  void *argument;
};

static int client_event(void *argument,
                        const struct hci_h4_event_packet_s *event)
{
  struct smp_event_s *route = argument;
  struct hci_smp_responder_client_s *client = route->client;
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
          if (client->state != HCI_SMP_RESPONDER_CLIENT_WAIT_ENCRYPTION)
            {
              return -EPROTO;
            }
          client->encryption_status = change.status;
          client->encryption_enabled = change.encryption_enabled;
          if (change.status == 0 && change.encryption_enabled)
            {
              uint8_t send_mask = client->responder.local_pairing
                .responder_key_distribution;
              uint8_t receive_mask = client->responder.local_pairing
                .initiator_key_distribution;
              if (send_mask != 0)
                {
                  begin_local_distribution(client, send_mask, receive_mask != 0);
                  client->state = HCI_SMP_RESPONDER_CLIENT_WAITING;
                }
              else if (receive_mask != 0)
                {
                  client->state = HCI_SMP_RESPONDER_CLIENT_DISTRIBUTING;
                }
              else
                {
                  client->state = HCI_SMP_RESPONDER_CLIENT_ENCRYPTED;
                }
            }
          else
            {
              erase_distribution(client);
              client->state = HCI_SMP_RESPONDER_CLIENT_FAILED;
            }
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

static int client_acl(void *argument,
                      const struct hci_h4_acl_packet_s *packet)
{
  struct smp_event_s *route = argument;
  struct hci_smp_responder_client_s *client = route->client;
  struct hci_acl_reassembly_result_s acl;
  int ret = hci_acl_reassembly_feed(&client->reassembly, packet, &acl);
  if (ret <= 0)
    {
      return ret;
    }
  struct l2cap_basic_frame_s frame;
  ret = l2cap_frame_from_acl(&acl, &frame);
  if (ret < 0)
    {
      return ret;
    }
  if (frame.cid != SMP_CID_FIXED)
    {
      return -EPROTONOSUPPORT;
    }
  if (client->state == HCI_SMP_RESPONDER_CLIENT_DISTRIBUTING)
    {
      if (frame.payload_length > SMP_MAX_PDU)
        {
          return -EPROTO;
        }
      memcpy(client->distribution_input, frame.payload,
             frame.payload_length);
      client->distribution_length = frame.payload_length;
      client->input_received = true;
      return 0;
    }
  if (client->state != HCI_SMP_RESPONDER_CLIENT_WAITING)
    {
      return -EPROTO;
    }
  ret = hci_smp_responder_submit(&client->responder, frame.payload,
                                 frame.payload_length);
  if (ret < 0)
    {
      return ret;
    }
  client->input_received = true;
  return 0;
}

static bool distribution_complete(
  const struct hci_smp_responder_client_s *client)
{
  uint8_t requested = client->responder.local_pairing
    .initiator_key_distribution;
  return (client->received_key_mask & requested) == requested;
}

static int distribution_fail(struct hci_smp_responder_client_s *client,
                             uint8_t reason)
{
  erase_distribution(client);
  uint8_t failed[2];
  size_t length;
  int ret = smp_encode_pairing_failed(reason, failed, sizeof(failed),
                                      &length);
  if (ret < 0)
    {
      return fail(client, ret);
    }
  client->failure_reason = reason;
  ret = queue_smp(client, failed, length, true);
  return ret < 0 ? ret : HCI_SMP_RESPONDER_CLIENT_SEND_PDU;
}

static int process_distribution(struct hci_smp_responder_client_s *client)
{
  struct smp_pdu_s pdu;
  int ret = smp_parse(client->distribution_input,
                      client->distribution_length, &pdu);
  if (ret < 0)
    {
      return distribution_fail(client, SMP_ERROR_INVALID_PARAMETERS);
    }
  if (pdu.code == SMP_OP_PAIRING_FAILED)
    {
      struct smp_pairing_failed_s failed;
      if (smp_decode_pairing_failed(&pdu, &failed) < 0)
        {
          return distribution_fail(client, SMP_ERROR_INVALID_PARAMETERS);
        }
      erase_distribution(client);
      client->failure_reason = failed.reason;
      client->state = HCI_SMP_RESPONDER_CLIENT_FAILED;
      return HCI_SMP_RESPONDER_CLIENT_FAILED_ACTION;
    }
  uint8_t requested = client->responder.local_pairing
    .initiator_key_distribution;
  if ((requested & SMP_DIST_IDENTITY_KEY) != 0 &&
      !client->identity_irk_received)
    {
      const uint8_t *irk;
      if (pdu.code != SMP_OP_IDENTITY_INFORMATION)
        {
          return distribution_fail(client, SMP_ERROR_COMMAND_NOT_SUPPORTED);
        }
      if (smp_decode_identity_information(&pdu, &irk) < 0)
        {
          return distribution_fail(client, SMP_ERROR_INVALID_PARAMETERS);
        }
      memcpy(client->peer_irk, irk, sizeof(client->peer_irk));
      client->identity_irk_received = true;
    }
  else if ((requested & SMP_DIST_IDENTITY_KEY) != 0 &&
           (client->received_key_mask & SMP_DIST_IDENTITY_KEY) == 0)
    {
      struct smp_identity_address_s address;
      if (pdu.code != SMP_OP_IDENTITY_ADDRESS_INFORMATION)
        {
          return distribution_fail(client, SMP_ERROR_COMMAND_NOT_SUPPORTED);
        }
      if (smp_decode_identity_address(&pdu, &address) < 0)
        {
          return distribution_fail(client, SMP_ERROR_INVALID_PARAMETERS);
        }
      client->peer_identity_address_type = address.type;
      memcpy(client->peer_identity_address, address.address,
             sizeof(client->peer_identity_address));
      client->received_key_mask |= SMP_DIST_IDENTITY_KEY;
    }
  else if ((requested & SMP_DIST_SIGNING_KEY) != 0 &&
           (client->received_key_mask & SMP_DIST_SIGNING_KEY) == 0)
    {
      const uint8_t *csrk;
      if (pdu.code != SMP_OP_SIGNING_INFORMATION)
        {
          return distribution_fail(client, SMP_ERROR_COMMAND_NOT_SUPPORTED);
        }
      if (smp_decode_signing_information(&pdu, &csrk) < 0)
        {
          return distribution_fail(client, SMP_ERROR_INVALID_PARAMETERS);
        }
      memcpy(client->peer_csrk, csrk, sizeof(client->peer_csrk));
      client->received_key_mask |= SMP_DIST_SIGNING_KEY;
    }
  else
    {
      return distribution_fail(client, SMP_ERROR_COMMAND_NOT_SUPPORTED);
    }
  if (distribution_complete(client))
    {
      client->state = HCI_SMP_RESPONDER_CLIENT_ENCRYPTED;
      return HCI_SMP_RESPONDER_CLIENT_ENCRYPTED_ACTION;
    }
  return HCI_SMP_RESPONDER_CLIENT_WAIT;
}

static int process_engine(struct hci_smp_responder_client_s *client)
{
  uint8_t output[SMP_MAX_PDU];
  size_t length;
  int action = hci_smp_responder_step(&client->responder, output,
                                      sizeof(output), &length);
  if (action < 0)
    {
      return fail(client, action);
    }
  switch (action)
    {
      case HCI_SMP_RESPONDER_SEND_PDU:
        {
          bool pairing_complete = client->responder.state ==
            HCI_SMP_RESPONDER_COMPLETE;
          int ret = queue_smp(client, output, length, false);
          if (ret < 0)
            {
              return ret;
            }
          client->wait_encryption_after_send = pairing_complete;
          return HCI_SMP_RESPONDER_CLIENT_SEND_PDU;
        }

      case HCI_SMP_RESPONDER_CONFIRM_NUMERIC:
        client->state = HCI_SMP_RESPONDER_CLIENT_WAIT_NUMERIC;
        return HCI_SMP_RESPONDER_CLIENT_CONFIRM_NUMERIC;

      case HCI_SMP_RESPONDER_FAILED_ACTION:
        client->failure_reason = client->responder.failure_reason;
        if (length != 0)
          {
            int ret = queue_smp(client, output, length, true);
            if (ret < 0)
              {
                return ret;
              }
            return HCI_SMP_RESPONDER_CLIENT_SEND_PDU;
          }
        client->state = HCI_SMP_RESPONDER_CLIENT_FAILED;
        return HCI_SMP_RESPONDER_CLIENT_FAILED_ACTION;

      case HCI_SMP_RESPONDER_WAIT:
        client->state = HCI_SMP_RESPONDER_CLIENT_WAITING;
        return HCI_SMP_RESPONDER_CLIENT_WAIT;

      default:
        return fail(client, -EPROTO);
    }
}

static int step_inner(struct hci_smp_responder_client_s *client,
                      unsigned int timeout_us,
                      hci_transport_event_fn event_callback,
                      void *event_argument)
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
  client->timeout_us = timeout_us;
  client->event_callback = event_callback;
  client->event_argument = event_argument;
  if (client->state == HCI_SMP_RESPONDER_CLIENT_ENCRYPTED ||
      client->state == HCI_SMP_RESPONDER_CLIENT_FAILED)
    {
      return HCI_SMP_RESPONDER_CLIENT_WAIT;
    }
  if (client->state == HCI_SMP_RESPONDER_CLIENT_IDLE)
    {
      return HCI_SMP_RESPONDER_CLIENT_WAIT;
    }
  if (client->state == HCI_SMP_RESPONDER_CLIENT_WAIT_NUMERIC)
    {
      if (!client->responder.numeric_decided)
        {
          return HCI_SMP_RESPONDER_CLIENT_WAIT;
        }
      return process_engine(client);
    }
  if (client->state == HCI_SMP_RESPONDER_CLIENT_WAITING &&
      client->responder.state == HCI_SMP_RESPONDER_WAIT_NUMERIC &&
      !client->responder.numeric_prompted &&
      !tx_slot_active(client, client->handle))
    {
      return process_engine(client);
    }
  if (client->state == HCI_SMP_RESPONDER_CLIENT_SENDING)
    {
      int ret = hci_acl_tx_send_one(client->tx, timeout_us);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      if (ret == 0)
        {
          return HCI_SMP_RESPONDER_CLIENT_WAIT;
        }
      bool sent;
      ret = hci_acl_tx_sent(client->tx, client->handle, &sent);
      if (ret < 0)
        {
          return fail(client, ret);
        }
      if (sent)
        {
          bool terminal = client->terminal_after_send;
          bool wait_encryption = client->wait_encryption_after_send;
          bool last_local = !client->local_distribution_active;
          bool complete_local = last_local &&
            client->complete_after_local_send;
          bool receive_local = last_local &&
            client->receive_after_local_send;
          client->terminal_after_send = false;
          client->wait_encryption_after_send = false;
          if (last_local)
            {
              client->complete_after_local_send = false;
              client->receive_after_local_send = false;
            }
          if (terminal)
            {
              client->state = HCI_SMP_RESPONDER_CLIENT_FAILED;
              return HCI_SMP_RESPONDER_CLIENT_FAILED_ACTION;
            }
          else if (wait_encryption)
            {
              client->state = HCI_SMP_RESPONDER_CLIENT_WAIT_ENCRYPTION;
            }
          else if (complete_local)
            {
              client->state = HCI_SMP_RESPONDER_CLIENT_ENCRYPTED;
              return HCI_SMP_RESPONDER_CLIENT_ENCRYPTED_ACTION;
            }
          else if (receive_local)
            {
              client->state = HCI_SMP_RESPONDER_CLIENT_DISTRIBUTING;
            }
          else
            {
              client->state = HCI_SMP_RESPONDER_CLIENT_WAITING;
            }
        }
      return HCI_SMP_RESPONDER_CLIENT_WAIT;
    }
  if (client->state == HCI_SMP_RESPONDER_CLIENT_WAITING &&
      client->local_distribution_active &&
      !tx_slot_active(client, client->handle))
    {
      return queue_local_distribution(client);
    }
  struct smp_event_s route = {client, event_callback, event_argument};
  bool received;
  int ret = hci_acl_tx_receive(client->tx, timeout_us, client_event, &route,
                               client_acl, &route, &received);
  if (ret < 0 && ret != -ETIMEDOUT)
    {
      return fail(client, ret);
    }
  if (client->state == HCI_SMP_RESPONDER_CLIENT_ENCRYPTED)
    {
      return HCI_SMP_RESPONDER_CLIENT_ENCRYPTED_ACTION;
    }
  if (client->state == HCI_SMP_RESPONDER_CLIENT_FAILED)
    {
      return HCI_SMP_RESPONDER_CLIENT_FAILED_ACTION;
    }
  if (client->input_received && !tx_slot_active(client, client->handle))
    {
      client->input_received = false;
      return client->state == HCI_SMP_RESPONDER_CLIENT_DISTRIBUTING ?
        process_distribution(client) : process_engine(client);
    }
  return HCI_SMP_RESPONDER_CLIENT_WAIT;
}

int hci_smp_responder_client_step(struct hci_smp_responder_client_s *client,
                        unsigned int timeout_us,
                        hci_transport_event_fn event_callback,
                        void *event_argument)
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

int hci_smp_responder_client_numeric_confirm(
  struct hci_smp_responder_client_s *client, bool accepted)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  if (client->state != HCI_SMP_RESPONDER_CLIENT_WAIT_NUMERIC)
    {
      return -EINVAL;
    }
  return hci_smp_responder_numeric_confirm(&client->responder, accepted);
}

int hci_smp_responder_client_uninitialize(
  struct hci_smp_responder_client_s *client)
{
  if (!valid(client))
    {
      return -ENODEV;
    }
  (void)hci_smp_responder_uninitialize(&client->responder);
  memset(client, 0, sizeof(*client));
  return 0;
}
