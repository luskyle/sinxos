/****************************************************************************
 * drivers/bluetooth/hci_le_advertiser.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_le_advertiser.h"

#define HCI_LE_CONNECTION_COMPLETE_MASK 0x01u

static bool valid(struct hci_le_advertiser_s *advertiser)
{
  return advertiser != NULL && advertiser->identity == advertiser &&
         advertiser->transport != NULL &&
         advertiser->transport->identity == advertiser->transport;
}

int hci_le_advertiser_initialize(
  struct hci_le_advertiser_s *advertiser,
  struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (advertiser == NULL || transport == NULL || policy == NULL ||
      policy->le_event_mask == NULL ||
      (policy->le_event_mask[0] & HCI_LE_CONNECTION_COMPLETE_MASK) == 0 ||
      advertiser->identity != NULL)
    {
      return -EINVAL;
    }
  struct hci_controller_info_s controller;
  int ret = hci_controller_initialize(transport, policy, &controller,
                                      timeout_us, event_callback,
                                      event_argument);
  if (ret < 0)
    {
      return ret;
    }
  memset(advertiser, 0, sizeof(*advertiser));
  advertiser->transport = transport;
  advertiser->controller = controller;
  advertiser->identity = advertiser;
  return 0;
}

int hci_le_advertiser_start(
  struct hci_le_advertiser_s *advertiser,
  const struct hci_le_advertising_parameters_s *parameters,
  const uint8_t *advertising_data, size_t advertising_length,
  const uint8_t *scan_response_data, size_t scan_response_length,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument)
{
  if (!valid(advertiser))
    {
      return -ENODEV;
    }
  if (advertiser->advertising)
    {
      return -EBUSY;
    }
  if (parameters == NULL ||
      advertising_length > HCI_LE_ADVERTISING_DATA_MAX ||
      scan_response_length > HCI_LE_ADVERTISING_DATA_MAX ||
      (advertising_length != 0 && advertising_data == NULL) ||
      (scan_response_length != 0 && scan_response_data == NULL))
    {
      return -EINVAL;
    }
  int ret = hci_controller_le_set_advertising_parameters(
    advertiser->transport, parameters, timeout_us, event_callback,
    event_argument);
  if (ret == 0)
    {
      ret = hci_controller_le_set_advertising_data(
        advertiser->transport, advertising_data, advertising_length,
        timeout_us, event_callback, event_argument);
    }
  if (ret == 0)
    {
      ret = hci_controller_le_set_scan_response_data(
        advertiser->transport, scan_response_data, scan_response_length,
        timeout_us, event_callback, event_argument);
    }
  if (ret == 0)
    {
      ret = hci_controller_le_set_advertising_enable(
        advertiser->transport, true, timeout_us, event_callback,
        event_argument);
    }
  if (ret < 0)
    {
      return ret;
    }
  advertiser->parameters = *parameters;
  memset(advertiser->advertising_data, 0,
         sizeof(advertiser->advertising_data));
  memset(advertiser->scan_response_data, 0,
         sizeof(advertiser->scan_response_data));
  if (advertising_length != 0)
    {
      memcpy(advertiser->advertising_data, advertising_data,
             advertising_length);
    }
  if (scan_response_length != 0)
    {
      memcpy(advertiser->scan_response_data, scan_response_data,
             scan_response_length);
    }
  advertiser->advertising_length = (uint8_t)advertising_length;
  advertiser->scan_response_length = (uint8_t)scan_response_length;
  advertiser->advertising = true;
  return 0;
}

struct advertiser_receive_s
{
  struct hci_le_advertiser_s *advertiser;
  hci_le_connection_complete_fn connection;
  void *connection_argument;
  hci_transport_event_fn other;
  void *other_argument;
};

static int advertising_event(
  void *argument, const struct hci_h4_event_packet_s *event)
{
  struct advertiser_receive_s *receive = argument;
  if (event->event == HCI_EVENT_LE_META && event->length == 0)
    {
      return -EPROTO;
    }
  if (event->event == HCI_EVENT_LE_META &&
      event->payload[0] == HCI_LE_SUBEVENT_CONNECTION_COMPLETE)
    {
      struct hci_le_connection_complete_s connection;
      int ret = hci_decode_le_connection_complete(event, &connection);
      if (ret < 0)
        {
          return ret;
        }
      if (connection.status == 0 &&
          connection.role != HCI_LE_ROLE_PERIPHERAL)
        {
          return -EPROTO;
        }
      receive->advertiser->advertising = false;
      return receive->connection(receive->connection_argument,
                                 &connection);
    }
  if (receive->other == NULL)
    {
      return -ENOMSG;
    }
  return receive->other(receive->other_argument, event);
}

int hci_le_advertiser_receive(
  struct hci_le_advertiser_s *advertiser, unsigned int timeout_us,
  hci_le_connection_complete_fn connection_callback,
  void *connection_argument, hci_transport_event_fn other_callback,
  void *other_argument, bool *received)
{
  if (!valid(advertiser))
    {
      return -ENODEV;
    }
  if (!advertiser->advertising)
    {
      return -EINVAL;
    }
  if (connection_callback == NULL || received == NULL)
    {
      return -EINVAL;
    }
  struct advertiser_receive_s route =
    {advertiser, connection_callback, connection_argument,
     other_callback, other_argument};
  return hci_transport_poll(advertiser->transport, timeout_us,
                            advertising_event, &route, NULL, NULL, received);
}

int hci_le_advertiser_stop(
  struct hci_le_advertiser_s *advertiser, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!valid(advertiser))
    {
      return -ENODEV;
    }
  if (!advertiser->advertising)
    {
      return 0;
    }
  int ret = hci_controller_le_set_advertising_enable(
    advertiser->transport, false, timeout_us, event_callback,
    event_argument);
  if (ret < 0)
    {
      return ret;
    }
  advertiser->advertising = false;
  return 0;
}

int hci_le_advertiser_uninitialize(
  struct hci_le_advertiser_s *advertiser)
{
  if (!valid(advertiser))
    {
      return -ENODEV;
    }
  if (advertiser->transport->fault)
    {
      return -EUCLEAN;
    }
  if (advertiser->advertising)
    {
      return -EBUSY;
    }
  memset(advertiser, 0, sizeof(*advertiser));
  return 0;
}
