/****************************************************************************
 * drivers/bluetooth/hci_le_initiator.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_le_initiator.h"

static bool valid(struct hci_le_initiator_s *initiator)
{
  return initiator != NULL && initiator->identity == initiator &&
         initiator->transport != NULL &&
         initiator->transport->identity == initiator->transport;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

int hci_le_initiator_initialize(struct hci_le_initiator_s *initiator,
                                struct hci_transport_s *transport)
{
  if (initiator == NULL || transport == NULL ||
      transport->identity != transport || initiator->identity != NULL)
    {
      return -EINVAL;
    }
  if (transport->fault)
    {
      return -EUCLEAN;
    }
  memset(initiator, 0, sizeof(*initiator));
  initiator->transport = transport;
  initiator->identity = initiator;
  return 0;
}

int hci_le_initiator_start(
  struct hci_le_initiator_s *initiator,
  const struct hci_le_connection_parameters_s *parameters,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!valid(initiator))
    {
      return -ENODEV;
    }
  if (initiator->state != HCI_LE_INITIATOR_IDLE)
    {
      return -EBUSY;
    }
  if (parameters == NULL)
    {
      return -EINVAL;
    }
  int ret = hci_controller_le_create_connection(
    initiator->transport, parameters, timeout_us, event_callback,
    event_argument);
  if (ret < 0)
    {
      return ret;
    }
  initiator->state = HCI_LE_INITIATOR_PENDING;
  initiator->result_valid = false;
  initiator->connected = false;
  memset(&initiator->result, 0, sizeof(initiator->result));
  return 0;
}

int hci_le_initiator_cancel(
  struct hci_le_initiator_s *initiator, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!valid(initiator))
    {
      return -ENODEV;
    }
  if (initiator->state != HCI_LE_INITIATOR_PENDING)
    {
      return 0;
    }
  int ret = hci_controller_le_create_connection_cancel(
    initiator->transport, timeout_us, event_callback, event_argument);
  if (ret < 0)
    {
      return ret;
    }
  initiator->state = HCI_LE_INITIATOR_CANCELLING;
  return 0;
}

struct initiator_event_s
{
  struct hci_le_initiator_s *initiator;
  hci_transport_event_fn callback;
  void *argument;
};

static int initiator_event(void *argument,
                           const struct hci_h4_event_packet_s *event)
{
  struct initiator_event_s *route = argument;
  struct hci_le_initiator_s *initiator = route->initiator;
  if (initiator->state != HCI_LE_INITIATOR_IDLE &&
      event->event == HCI_EVENT_LE_META && event->length != 0 &&
      event->payload[0] == HCI_LE_SUBEVENT_CONNECTION_COMPLETE)
    {
      struct hci_le_connection_complete_s result;
      int ret = hci_decode_le_connection_complete(event, &result);
      if (ret < 0)
        {
          return ret;
        }
      initiator->result = result;
      initiator->result_valid = true;
      initiator->connected = result.status == 0;
      initiator->state = HCI_LE_INITIATOR_IDLE;
      return 0;
    }
  if (route->callback == NULL)
    {
      return -ENOMSG;
    }
  return normal(route->callback(route->argument, event));
}

int hci_le_initiator_receive(
  struct hci_le_initiator_s *initiator, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  bool *received)
{
  if (!valid(initiator))
    {
      return -ENODEV;
    }
  if (received == NULL)
    {
      return -EINVAL;
    }
  struct initiator_event_s route =
    {initiator, event_callback, event_argument};
  return hci_transport_poll(initiator->transport, timeout_us,
                            initiator_event, &route, NULL, NULL, received);
}

int hci_le_initiator_uninitialize(struct hci_le_initiator_s *initiator)
{
  if (!valid(initiator))
    {
      return -ENODEV;
    }
  if (initiator->transport->fault)
    {
      return -EUCLEAN;
    }
  if (initiator->state != HCI_LE_INITIATOR_IDLE)
    {
      return -EBUSY;
    }
  memset(initiator, 0, sizeof(*initiator));
  return 0;
}
