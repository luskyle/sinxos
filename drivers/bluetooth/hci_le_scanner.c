/****************************************************************************
 * drivers/bluetooth/hci_le_scanner.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "hci_le_scanner.h"

#define HCI_LE_ADVERTISING_REPORT_MASK 0x02u

static bool valid(struct hci_le_scanner_s *scanner)
{
  return scanner != NULL && scanner->identity == scanner &&
         scanner->transport != NULL &&
         scanner->transport->identity == scanner->transport;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

int hci_le_scanner_initialize(
  struct hci_le_scanner_s *scanner, struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (scanner == NULL || transport == NULL || policy == NULL ||
      policy->le_event_mask == NULL ||
      (policy->le_event_mask[0] & HCI_LE_ADVERTISING_REPORT_MASK) == 0 ||
      scanner->identity != NULL)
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
  if (!controller.le_supported)
    {
      return -ENOTSUP;
    }
  memset(scanner, 0, sizeof(*scanner));
  scanner->transport = transport;
  scanner->controller = controller;
  scanner->identity = scanner;
  return 0;
}

int hci_le_scanner_start(
  struct hci_le_scanner_s *scanner,
  const struct hci_le_scan_parameters_s *parameters,
  bool filter_duplicates, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!valid(scanner))
    {
      return -ENODEV;
    }
  if (scanner->scanning)
    {
      return -EBUSY;
    }
  if (parameters == NULL)
    {
      return -EINVAL;
    }
  int ret = hci_controller_le_set_scan_parameters(
    scanner->transport, parameters, timeout_us, event_callback,
    event_argument);
  if (ret < 0)
    {
      return ret;
    }
  ret = hci_controller_le_set_scan_enable(
    scanner->transport, true, filter_duplicates, timeout_us, event_callback,
    event_argument);
  if (ret < 0)
    {
      return ret;
    }
  scanner->parameters = *parameters;
  scanner->scanning = true;
  return 0;
}

struct scanner_receive_s
{
  struct hci_le_scanner_s *scanner;
  hci_le_scan_reports_fn reports;
  void *report_argument;
  hci_transport_event_fn other;
  void *other_argument;
};

static int scan_event(void *argument,
                      const struct hci_h4_event_packet_s *event)
{
  struct scanner_receive_s *receive = argument;
  if (event->event == HCI_EVENT_LE_META && event->length == 0)
    {
      return -EPROTO;
    }
  if (event->event == HCI_EVENT_LE_META &&
      event->payload[0] == HCI_LE_SUBEVENT_ADVERTISING_REPORT)
    {
      struct hci_le_advertising_report_s reports[
        HCI_LE_ADVERTISING_REPORT_MAX];
      unsigned int count;
      int ret = hci_decode_le_advertising_reports(event, reports,
                                                  HCI_LE_ADVERTISING_REPORT_MAX,
                                                  &count);
      if (ret < 0)
        {
          return ret;
        }
      return normal(receive->reports(receive->report_argument, reports,
                                    count));
    }
  if (receive->other == NULL)
    {
      return -ENOMSG;
    }
  return normal(receive->other(receive->other_argument, event));
}

int hci_le_scanner_receive(
  struct hci_le_scanner_s *scanner, unsigned int timeout_us,
  hci_le_scan_reports_fn report_callback, void *report_argument,
  hci_transport_event_fn event_callback, void *event_argument,
  bool *received)
{
  if (!valid(scanner))
    {
      return -ENODEV;
    }
  if (!scanner->scanning)
    {
      return -EINVAL;
    }
  if (report_callback == NULL || received == NULL)
    {
      return -EINVAL;
    }
  struct scanner_receive_s route =
    {scanner, report_callback, report_argument, event_callback,
     event_argument};
  return hci_transport_poll(scanner->transport, timeout_us, scan_event,
                            &route, NULL, NULL, received);
}

int hci_le_scanner_stop(
  struct hci_le_scanner_s *scanner, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument)
{
  if (!valid(scanner))
    {
      return -ENODEV;
    }
  if (!scanner->scanning)
    {
      return 0;
    }
  int ret = hci_controller_le_set_scan_enable(
    scanner->transport, false, false, timeout_us, event_callback,
    event_argument);
  if (ret < 0)
    {
      return ret;
    }
  scanner->scanning = false;
  return 0;
}

int hci_le_scanner_uninitialize(struct hci_le_scanner_s *scanner)
{
  if (!valid(scanner))
    {
      return -ENODEV;
    }
  if (scanner->transport->fault)
    {
      return -EUCLEAN;
    }
  if (scanner->scanning)
    {
      return -EBUSY;
    }
  memset(scanner, 0, sizeof(*scanner));
  return 0;
}
