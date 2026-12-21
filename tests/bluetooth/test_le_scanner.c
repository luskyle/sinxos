/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_le_scanner.h"

struct model_s
{
  uint8_t input[512], output[16];
  size_t input_length, input_offset, output_length;
  uint16_t opcodes[32];
  unsigned int writes;
  uint64_t now;
};

static struct model_s model;

static int mwrite(void *context, const uint8_t *bytes, size_t count,
                  unsigned int timeout_us)
{
  assert(context == &model && timeout_us >= 1 && timeout_us <= 1000000 &&
         count <= sizeof(model.output));
  if (model.writes < sizeof(model.opcodes) / sizeof(model.opcodes[0]))
    {
      model.opcodes[model.writes] =
        (uint16_t)bytes[1] | (uint16_t)((uint16_t)bytes[2] << 8);
    }
  model.writes++;
  memcpy(model.output, bytes, count);
  model.output_length = count;
  return 0;
}

static int mread(void *context, uint8_t *bytes, size_t count,
                 unsigned int timeout_us)
{
  assert(context == &model && count == 1 && timeout_us >= 1 &&
         timeout_us <= 1000000);
  if (model.input_offset == model.input_length)
    {
      return -ETIMEDOUT;
    }
  *bytes = model.input[model.input_offset++];
  model.now++;
  return 0;
}

static uint64_t mnow(void *context)
{
  assert(context == &model);
  return model.now;
}

static const struct hci_transport_ops_s ops = {mwrite, mread, mnow, &model};

static size_t append(uint8_t *output, size_t offset,
                     const uint8_t *packet, size_t length)
{
  memcpy(output + offset, packet, length);
  return offset + length;
}

static size_t initialization(uint8_t *output, unsigned int write_limit)
{
  const uint8_t reset[] =
    {0x04, 0x0e, 0x04, 0x01, 0x03, 0x0c, 0x00};
  const uint8_t version[] =
    {0x04, 0x0e, 0x0c, 0x01, 0x01, 0x10, 0x00,
     0x09, 0x34, 0x12, 0x09, 0x0f, 0x00, 0x56, 0x78};
  uint8_t commands[71];
  memset(commands, 0, sizeof(commands));
  commands[0] = 4; commands[1] = 0x0e; commands[2] = 68;
  commands[3] = 1; commands[4] = 2; commands[5] = 0x10; commands[6] = 0;
  uint8_t features[] =
    {4, 0x0e, 12, 1, 3, 0x10, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  features[7 + 4] = write_limit >= 40 ? 0x20 : 0x40;
  const uint8_t buffer[] =
    {4, 0x0e, 11, 1, 5, 0x10, 0, 0xfd, 0x03, 0, 8, 0, 0, 0};
  const uint8_t address[] =
    {4, 0x0e, 10, 1, 9, 0x10, 0, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
  const uint8_t set_mask[] =
    {4, 0x0e, 4, 1, 1, 0x0c, 0};
  const uint8_t le_mask[] =
    {4, 0x0e, 4, 1, 1, 0x20, 0};
  const uint8_t le_host[] =
    {4, 0x0e, 4, 1, 0x6d, 0x0c, 0};
  const uint8_t scan_params[] =
    {4, 0x0e, 4, 1, 0x0b, 0x20, 0};
  const uint8_t scan_enable[] =
    {4, 0x0e, 4, 1, 0x0c, 0x20, 0};
  size_t length = 0;
  length = append(output, length, reset, sizeof(reset));
  length = append(output, length, version, sizeof(version));
  length = append(output, length, commands, sizeof(commands));
  length = append(output, length, features, sizeof(features));
  length = append(output, length, buffer, sizeof(buffer));
  length = append(output, length, address, sizeof(address));
  length = append(output, length, set_mask, sizeof(set_mask));
  length = append(output, length, le_mask, sizeof(le_mask));
  if (write_limit >= 40)
    {
      return length;
    }
  length = append(output, length, le_host, sizeof(le_host));
  length = append(output, length, scan_params, sizeof(scan_params));
  return append(output, length, scan_enable, sizeof(scan_enable));
}

static const uint8_t event_mask[8] = {0x14, 0, 4, 2, 0, 0, 0, 0x20};
static const uint8_t le_event_mask[8] = {0x02, 0, 0, 0, 0, 0, 0, 0};
static const struct hci_controller_policy_s policy =
  {event_mask, le_event_mask, HCI_LE_HOST_SIMULTANEOUS};
static const struct hci_le_scan_parameters_s scan_parameters =
  {.interval = 0x10, .window = 8, .scan_type = HCI_LE_SCAN_TYPE_ACTIVE,
   .address_type = HCI_LE_ADDRESS_PUBLIC,
   .filter_policy = HCI_LE_SCAN_FILTER_ACCEPT_ALL};

static void setup(struct hci_transport_s *transport,
                  struct hci_le_scanner_s *scanner,
                  const uint8_t *input, size_t length)
{
  memset(&model, 0, sizeof(model));
  assert(length <= sizeof(model.input));
  memcpy(model.input, input, length);
  model.input_length = length;
  memset(transport, 0, sizeof(*transport));
  memset(scanner, 0, sizeof(*scanner));
  assert(!hci_transport_initialize(transport, &ops));
}

static unsigned int report_calls, report_count_value;
static int report_result;

static int reports_callback(void *argument,
                            const struct hci_le_advertising_report_s *reports,
                            unsigned int count)
{
  assert(argument == &model && reports != NULL);
  report_calls++;
  report_count_value = count;
  assert(reports[0].event_type == 0 && reports[0].data_length == 3 &&
         reports[0].data[0] == 0xaa && reports[0].rssi == -48);
  assert(reports[1].event_type == 4 && reports[1].data_length == 0 &&
         reports[1].rssi == 127);
  return report_result;
}

static unsigned int other_calls;
static uint8_t other_event;
static bool other_fail;

static int other_callback(void *argument,
                          const struct hci_h4_event_packet_s *event)
{
  assert(argument == &model);
  other_calls++;
  other_event = event->event;
  return other_fail ? -EIO : 0;
}

static size_t append_advertising(uint8_t *input, size_t length)
{
  uint8_t event[3 + 25] = {4, 0x3e, 25, 2, 2, 0, 1, 1, 2, 3, 4, 5, 6, 3,
                           0xaa, 0xbb, 0xcc, 0xd0, 4, 3, 7, 8, 9, 10, 11,
                           12, 0, 0x7f};
  return append(input, length, event, sizeof(event));
}

static void scan_lifecycle(void)
{
  uint8_t input[512];
  struct hci_transport_s transport;
  struct hci_le_scanner_s scanner;
  bool received = true;
  size_t length = initialization(input, 30);
  const uint8_t error_event[] = {4, 0x10, 1, 0x42};
  const uint8_t stop_reply[] = {4, 0x0e, 4, 1, 0x0c, 0x20, 0};
  length = append_advertising(input, length);
  length = append(input, length, error_event, sizeof(error_event));
  length = append(input, length, stop_reply, sizeof(stop_reply));
  setup(&transport, &scanner, input, length);
  report_calls = 0;
  assert(!hci_le_scanner_initialize(&scanner, &transport, &policy, 1000,
                                    NULL, NULL));
  assert(!scanner.scanning && model.writes == 9);
  assert(hci_le_scanner_receive(&scanner, 100, reports_callback, &model,
                                other_callback, &model, &received) == -EINVAL);
  assert(!hci_le_scanner_start(&scanner, &scan_parameters, true, 1000,
                               NULL, NULL));
  assert(scanner.scanning && model.writes == 11 &&
         model.opcodes[9] == HCI_OP_LE_SET_SCAN_PARAMETERS &&
         model.opcodes[10] == HCI_OP_LE_SET_SCAN_ENABLE &&
         model.output[4] == 1 && model.output[5] == 1);
  assert(hci_le_scanner_start(&scanner, &scan_parameters, true, 1000, NULL,
                              NULL) == -EBUSY && model.writes == 11);
  assert(!hci_le_scanner_receive(&scanner, 1000, reports_callback, &model,
                                 other_callback, &model, &received));
  assert(received && report_calls == 1 && report_count_value == 2);
  assert(!hci_le_scanner_receive(&scanner, 1000, reports_callback, &model,
                                 other_callback, &model, &received));
  assert(received && other_calls == 1 && other_event == 0x10);
  assert(hci_le_scanner_uninitialize(&scanner) == -EBUSY);
  assert(!hci_le_scanner_stop(&scanner, 1000, NULL, NULL));
  assert(!scanner.scanning && model.opcodes[11] ==
         HCI_OP_LE_SET_SCAN_ENABLE && model.output[4] == 0 &&
         model.output[5] == 0);
  unsigned int writes = model.writes;
  assert(!hci_le_scanner_stop(&scanner, 1000, NULL, NULL) &&
         model.writes == writes);
  assert(!hci_le_scanner_uninitialize(&scanner) &&
         scanner.identity == NULL);
}

static void timeout_and_stop_failure(void)
{
  uint8_t input[512];
  struct hci_transport_s transport;
  struct hci_le_scanner_s scanner;
  bool received = true;
  size_t length = initialization(input, 30);
  setup(&transport, &scanner, input, length);
  assert(!hci_le_scanner_initialize(&scanner, &transport, &policy, 1000,
                                    NULL, NULL));
  assert(!hci_le_scanner_start(&scanner, &scan_parameters, false, 1000,
                               NULL, NULL));
  assert(hci_le_scanner_receive(&scanner, 100, reports_callback, &model,
                                other_callback, &model, &received) ==
         -ETIMEDOUT && !received && scanner.scanning && !transport.fault);

  const uint8_t failed_stop[] = {4, 0x0e, 4, 1, 0x0c, 0x20, 0x0c};
  memcpy(model.input, failed_stop, sizeof(failed_stop));
  model.input_length = sizeof(failed_stop);
  model.input_offset = 0;
  assert(hci_le_scanner_stop(&scanner, 1000, NULL, NULL) == -EIO &&
         scanner.scanning && !transport.fault);
  const uint8_t stop_ok[] = {4, 0x0e, 4, 1, 0x0c, 0x20, 0};
  memcpy(model.input, stop_ok, sizeof(stop_ok));
  model.input_length = sizeof(stop_ok);
  model.input_offset = 0;
  assert(!hci_le_scanner_stop(&scanner, 1000, NULL, NULL) &&
         !scanner.scanning);
}

static void start_failures(void)
{
  uint8_t input[512];
  struct hci_transport_s transport;
  struct hci_le_scanner_s scanner;
  size_t length = initialization(input, 30);
  input[length - 1] = 0x0c;
  setup(&transport, &scanner, input, length);
  assert(!hci_le_scanner_initialize(&scanner, &transport, &policy, 1000,
                                    NULL, NULL));
  unsigned int writes = model.writes;
  assert(hci_le_scanner_start(&scanner, NULL, false, 1000, NULL, NULL) ==
         -EINVAL && !scanner.scanning && model.writes == writes);
  struct hci_le_scan_parameters_s bad = scan_parameters;
  bad.window = bad.interval + 1;
  assert(hci_le_scanner_start(&scanner, &bad, false, 1000, NULL, NULL) ==
         -EINVAL && !scanner.scanning && model.writes == writes);
  assert(hci_le_scanner_start(&scanner, &scan_parameters, false, 1000,
                              NULL, NULL) == -EIO && !scanner.scanning &&
         model.writes == writes + 2 && !transport.fault);
}

static void receive_faults(void)
{
  uint8_t input[512];
  struct hci_transport_s transport;
  struct hci_le_scanner_s scanner;
  bool received = true;
  size_t length = initialization(input, 30);
  length = append_advertising(input, length);
  setup(&transport, &scanner, input, length);
  assert(!hci_le_scanner_initialize(&scanner, &transport, &policy, 1000,
                                    NULL, NULL));
  assert(!hci_le_scanner_start(&scanner, &scan_parameters, false, 1000,
                               NULL, NULL));
  report_result = -EIO;
  assert(hci_le_scanner_receive(&scanner, 1000, reports_callback, &model,
                                other_callback, &model, &received) == -EIO &&
         transport.fault && scanner.scanning);
  report_result = 0;
  assert(hci_le_scanner_uninitialize(&scanner) == -EUCLEAN);

  const uint8_t malformed[] =
    {4, 0x3e, 4, 2, 1, 0, 1, 0};
  length = initialization(input, 30);
  length = append(input, length, malformed, sizeof(malformed));
  setup(&transport, &scanner, input, length);
  assert(!hci_le_scanner_initialize(&scanner, &transport, &policy, 1000,
                                    NULL, NULL));
  assert(!hci_le_scanner_start(&scanner, &scan_parameters, false, 1000,
                               NULL, NULL));
  assert(hci_le_scanner_receive(&scanner, 1000, reports_callback, &model,
                                other_callback, &model, &received) == -EPROTO &&
         transport.fault);

  const uint8_t empty_meta[] = {4, 0x3e, 0};
  length = initialization(input, 30);
  length = append(input, length, empty_meta, sizeof(empty_meta));
  setup(&transport, &scanner, input, length);
  assert(!hci_le_scanner_initialize(&scanner, &transport, &policy, 1000,
                                    NULL, NULL));
  assert(!hci_le_scanner_start(&scanner, &scan_parameters, false, 1000,
                               NULL, NULL));
  assert(hci_le_scanner_receive(&scanner, 1000, reports_callback, &model,
                                other_callback, &model, &received) == -EPROTO &&
         transport.fault);

  const uint8_t unknown_meta[] = {4, 0x3e, 2, 0x7f, 0};
  length = initialization(input, 30);
  length = append(input, length, unknown_meta, sizeof(unknown_meta));
  setup(&transport, &scanner, input, length);
  assert(!hci_le_scanner_initialize(&scanner, &transport, &policy, 1000,
                                    NULL, NULL));
  assert(!hci_le_scanner_start(&scanner, &scan_parameters, false, 1000,
                               NULL, NULL));
  assert(hci_le_scanner_receive(&scanner, 1000, reports_callback, &model,
                                NULL, NULL, &received) == -ENOMSG &&
         transport.fault);
  assert(hci_le_scanner_receive(&scanner, 1000, NULL, NULL, NULL, NULL,
                                &received) == -EINVAL);
}

static void initialization_validation(void)
{
  uint8_t input[512];
  struct hci_transport_s transport;
  struct hci_le_scanner_s scanner;
  size_t length = initialization(input, 30);
  setup(&transport, &scanner, input, length);
  struct hci_controller_policy_s invalid = policy;
  invalid.le_event_mask = NULL;
  assert(hci_le_scanner_initialize(&scanner, &transport, &invalid, 1000,
                                    NULL, NULL) == -EINVAL && model.writes == 0);
  const uint8_t connection_only[8] = {0x01, 0, 0, 0, 0, 0, 0, 0};
  invalid = policy;
  invalid.le_event_mask = connection_only;
  assert(hci_le_scanner_initialize(&scanner, &transport, &invalid, 1000,
                                    NULL, NULL) == -EINVAL && model.writes == 0);

  length = initialization(input, 40);
  setup(&transport, &scanner, input, length);
  assert(hci_le_scanner_initialize(&scanner, &transport, &policy, 1000,
                                    NULL, NULL) == -ENOTSUP && model.writes == 6 &&
         scanner.identity == NULL);

  length = initialization(input, 30);
  setup(&transport, &scanner, input, length);
  assert(!hci_le_scanner_initialize(&scanner, &transport, &policy, 1000,
                                    NULL, NULL));
  unsigned int writes = model.writes;
  assert(hci_le_scanner_initialize(&scanner, &transport, &policy, 1000,
                                    NULL, NULL) == -EINVAL &&
         model.writes == writes);
  assert(hci_le_scanner_initialize(NULL, &transport, &policy, 1000, NULL,
                                    NULL) == -EINVAL);
  assert(hci_le_scanner_initialize(&scanner, NULL, &policy, 1000, NULL,
                                    NULL) == -EINVAL);
  assert(hci_le_scanner_receive(NULL, 1, reports_callback, NULL, NULL, NULL,
                                 NULL) == -ENODEV);
  assert(hci_le_scanner_uninitialize(NULL) == -ENODEV);
  assert(!hci_le_scanner_uninitialize(&scanner));
}

int main(void)
{
  scan_lifecycle();
  timeout_and_stop_failure();
  start_failures();
  receive_faults();
  initialization_validation();
  puts("HCI LE scanner tests passed.");
  return 0;
}
