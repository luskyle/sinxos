/****************************************************************************
 * drivers/bluetooth/hci_transport.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_transport.h"

static bool valid(struct hci_transport_s *transport)
{
  return transport != NULL && transport->identity == transport;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int fail(struct hci_transport_s *transport, int error)
{
  transport->fault = true;
  return normal(error);
}

static int remaining_us(struct hci_transport_s *transport, uint64_t start,
                        unsigned int timeout_us, unsigned int *remaining)
{
  uint64_t now = transport->ops.now_us(transport->ops.context);
  if (now < start || now - start >= timeout_us)
    {
      return -ETIMEDOUT;
    }
  uint64_t left = timeout_us - (now - start);
  if (left == 0)
    {
      return -ETIMEDOUT;
    }
  *remaining = (unsigned int)left;
  return 0;
}

int hci_transport_initialize(struct hci_transport_s *transport,
                             const struct hci_transport_ops_s *ops)
{
  if (transport == NULL || ops == NULL || !ops->write || !ops->read ||
      !ops->now_us || transport->identity != NULL)
    {
      return -EINVAL;
    }
  transport->identity = transport;
  transport->ops = *ops;
  hci_h4_event_begin(&transport->parser);
  hci_h4_acl_begin(&transport->acl_parser);
  transport->fault = false;
  return 0;
}

static int dispatch_event(const struct hci_h4_event_packet_s *packet,
                          uint16_t opcode,
                          struct hci_transport_response_s *response,
                          bool *matched,
                          hci_transport_event_fn callback, void *argument)
{
  int ret = -ENOMSG;
  if (packet->event == HCI_EVENT_COMMAND_COMPLETE)
    {
      ret = hci_h4_decode_command_complete(packet, opcode, &response->result);
      if (ret == 0)
        {
          response->complete = true;
          *matched = true;
          return 0;
        }
    }
  else if (packet->event == HCI_EVENT_COMMAND_STATUS)
    {
      ret = hci_h4_decode_command_status(packet, opcode, &response->result);
      if (ret == 0)
        {
          response->complete = false;
          *matched = true;
          return 0;
        }
    }

  if (callback == NULL)
    {
      return ret == -EAGAIN ? -EPROTO : ret;
    }
  ret = normal(callback(argument, packet));
  return ret < 0 ? ret : 0;
}

#define PACKET_EVENT 1u
#define PACKET_ACL 2u

static int read_packet(struct hci_transport_s *transport, uint64_t start,
                       unsigned int timeout_us, unsigned int allowed,
                       unsigned int *kind, bool *started)
{
  *started = false;
  unsigned int remaining;
  int ret = remaining_us(transport, start, timeout_us, &remaining);
  if (ret < 0)
    {
      return ret;
    }
  uint8_t indicator;
  ret = normal(transport->ops.read(transport->ops.context, &indicator, 1,
                                   remaining));
  if (ret < 0)
    {
      return ret;
    }
  *started = true;
  uint64_t received = transport->ops.now_us(transport->ops.context);
  if (received < start || received - start >= timeout_us)
    {
      return -ETIMEDOUT;
    }
  if (indicator == HCI_H4_EVENT_PACKET && (allowed & PACKET_EVENT) != 0)
    {
      *kind = PACKET_EVENT;
      hci_h4_event_begin(&transport->parser);
      ret = hci_h4_event_feed(&transport->parser, indicator);
    }
  else if (indicator == HCI_H4_ACL_PACKET && (allowed & PACKET_ACL) != 0)
    {
      *kind = PACKET_ACL;
      hci_h4_acl_begin(&transport->acl_parser);
      ret = hci_h4_acl_feed(&transport->acl_parser, indicator);
    }
  else
    {
      return -EPROTO;
    }
  for (;;)
    {
      ret = remaining_us(transport, start, timeout_us, &remaining);
      if (ret < 0)
        {
          return ret;
        }
      uint8_t byte;
      ret = normal(transport->ops.read(transport->ops.context, &byte, 1,
                                       remaining));
      if (ret < 0)
        {
          return ret;
        }
      received = transport->ops.now_us(transport->ops.context);
      if (received < start || received - start >= timeout_us)
        {
          return -ETIMEDOUT;
        }
      ret = *kind == PACKET_EVENT ?
        hci_h4_event_feed(&transport->parser, byte) :
        hci_h4_acl_feed(&transport->acl_parser, byte);
      if (ret < 0)
        {
          return ret;
        }
      if (ret == 1)
        {
          return 0;
        }
    }
}

int hci_transport_exchange_mux(
  struct hci_transport_s *transport, uint16_t opcode,
  const uint8_t *parameters, size_t parameter_length,
  struct hci_transport_response_s *response, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_transport_acl_fn acl_callback, void *acl_argument)
{
  if (!valid(transport))
    {
      return -ENODEV;
    }
  if (transport->fault)
    {
      return -EUCLEAN;
    }
  if (response == NULL || timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }

  uint8_t command[HCI_H4_COMMAND_HEADER_SIZE + HCI_H4_MAX_PARAMETERS];
  size_t command_length;
  int ret = hci_h4_encode_command(opcode, parameters, parameter_length,
                                  command, sizeof(command), &command_length);
  if (ret < 0)
    {
      return ret;
    }

  uint64_t start = transport->ops.now_us(transport->ops.context);
  unsigned int remaining;
  ret = remaining_us(transport, start, timeout_us, &remaining);
  if (ret == 0)
    {
      ret = normal(transport->ops.write(transport->ops.context, command,
                                        command_length, remaining));
    }
  if (ret < 0)
    {
      return fail(transport, ret);
    }

  hci_h4_event_begin(&transport->parser);
  hci_h4_acl_begin(&transport->acl_parser);
  unsigned int allowed = PACKET_EVENT |
    (acl_callback == NULL ? 0u : PACKET_ACL);
  struct hci_transport_response_s result;
  memset(&result, 0, sizeof(result));
  for (;;)
    {
      unsigned int kind;
      bool started;
      ret = read_packet(transport, start, timeout_us, allowed, &kind,
                        &started);
      if (ret < 0)
        {
          return fail(transport, ret);
        }
      if (kind == PACKET_ACL)
        {
          ret = normal(acl_callback(acl_argument, &transport->acl_parser.packet));
          if (ret < 0)
            {
              return fail(transport, ret);
            }
          hci_h4_acl_begin(&transport->acl_parser);
          continue;
        }

      bool matched = false;
      ret = dispatch_event(&transport->parser.packet, opcode,
                           &result, &matched, event_callback, event_argument);
      if (ret < 0)
        {
          return fail(transport, ret);
        }
      if (matched)
        {
          *response = result;
          return 0;
        }
      hci_h4_event_begin(&transport->parser);
    }
}

int hci_transport_exchange(struct hci_transport_s *transport,
                           uint16_t opcode, const uint8_t *parameters,
                           size_t parameter_length,
                           struct hci_transport_response_s *response,
                           unsigned int timeout_us,
                           hci_transport_event_fn event_callback,
                           void *event_argument)
{
  return hci_transport_exchange_mux(transport, opcode, parameters,
                                    parameter_length, response, timeout_us,
                                    event_callback, event_argument, NULL,
                                    NULL);
}

int hci_transport_send_acl(struct hci_transport_s *transport,
                           uint16_t handle, uint8_t pb, uint8_t bc,
                           const uint8_t *payload, size_t payload_length,
                           unsigned int timeout_us)
{
  if (!valid(transport))
    {
      return -ENODEV;
    }
  if (transport->fault)
    {
      return -EUCLEAN;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  uint8_t packet[HCI_H4_ACL_HEADER_SIZE + HCI_H4_ACL_MAX_PAYLOAD];
  size_t packet_length;
  int ret = hci_h4_encode_acl(handle, pb, bc, payload, payload_length,
                               packet, sizeof(packet), &packet_length);
  if (ret < 0)
    {
      return ret;
    }
  uint64_t start = transport->ops.now_us(transport->ops.context);
  unsigned int remaining;
  ret = remaining_us(transport, start, timeout_us, &remaining);
  if (ret == 0)
    {
      ret = normal(transport->ops.write(transport->ops.context, packet,
                                        packet_length, remaining));
    }
  return ret < 0 ? fail(transport, ret) : 0;
}

int hci_transport_poll(struct hci_transport_s *transport,
                       unsigned int timeout_us,
                       hci_transport_event_fn event_callback,
                       void *event_argument,
                       hci_transport_acl_fn acl_callback,
                       void *acl_argument, bool *received)
{
  if (!valid(transport))
    {
      return -ENODEV;
    }
  if (transport->fault)
    {
      return -EUCLEAN;
    }
  if (received == NULL || timeout_us == 0 || timeout_us > 1000000u ||
      (event_callback == NULL && acl_callback == NULL))
    {
      return -EINVAL;
    }
  *received = false;
  uint64_t start = transport->ops.now_us(transport->ops.context);
  unsigned int allowed = (event_callback == NULL ? 0u : PACKET_EVENT) |
                         (acl_callback == NULL ? 0u : PACKET_ACL);
  unsigned int kind;
  bool started;
  int ret = read_packet(transport, start, timeout_us, allowed, &kind,
                        &started);
  if (ret < 0)
    {
      return !started && ret == -ETIMEDOUT ? ret : fail(transport, ret);
    }
  if (kind == PACKET_EVENT)
    {
      ret = normal(event_callback(event_argument, &transport->parser.packet));
      if (ret == 0)
        {
          hci_h4_event_begin(&transport->parser);
        }
    }
  else
    {
      ret = normal(acl_callback(acl_argument, &transport->acl_parser.packet));
      if (ret == 0)
        {
          hci_h4_acl_begin(&transport->acl_parser);
        }
    }
  if (ret < 0)
    {
      return fail(transport, ret);
    }
  *received = true;
  return 0;
}

int hci_transport_clear_fault(struct hci_transport_s *transport)
{
  if (!valid(transport))
    {
      return -ENODEV;
    }
  hci_h4_event_begin(&transport->parser);
  hci_h4_acl_begin(&transport->acl_parser);
  transport->fault = false;
  return 0;
}

int hci_transport_uninitialize(struct hci_transport_s *transport)
{
  if (!valid(transport))
    {
      return -ENODEV;
    }
  if (transport->fault)
    {
      return -EUCLEAN;
    }
  memset(transport, 0, sizeof(*transport));
  return 0;
}
