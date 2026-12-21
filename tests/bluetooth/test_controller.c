/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_controller.h"

struct model_s
{
  uint8_t input[256], output[300];
  size_t input_length, input_offset, output_length;
  uint16_t opcodes[16];
  unsigned int writes;
  uint64_t now;
  bool write_fail;
};

static struct model_s model;

static int mwrite(void *context, const uint8_t *bytes, size_t count,
                  unsigned int timeout_us)
{
  assert(context == &model && timeout_us > 0 && count <= sizeof(model.output));
  if (model.writes < sizeof(model.opcodes) / sizeof(model.opcodes[0]) &&
      count >= 3)
    {
      model.opcodes[model.writes] =
        (uint16_t)bytes[1] | (uint16_t)((uint16_t)bytes[2] << 8);
    }
  model.writes++;
  if (model.write_fail)
    return -EIO;
  memcpy(model.output, bytes, count);
  model.output_length = count;
  return 0;
}

static int mread(void *context, uint8_t *bytes, size_t count,
                 unsigned int timeout_us)
{
  assert(context == &model && count == 1 && timeout_us > 0);
  if (model.input_offset == model.input_length)
    return -ETIMEDOUT;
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

static void setup(struct hci_transport_s *transport, const uint8_t *packet,
                  size_t length)
{
  memset(&model, 0, sizeof(model));
  assert(length <= sizeof(model.input));
  memcpy(model.input, packet, length);
  model.input_length = length;
  memset(transport, 0, sizeof(*transport));
  assert(!hci_transport_initialize(transport, &ops));
}

static unsigned int callback_calls;

static int async_event(void *argument,
                       const struct hci_h4_event_packet_s *event)
{
  (void)argument;
  assert(event != NULL);
  callback_calls++;
  return 0;
}

static void discovery(void)
{
  const uint8_t reset[] =
    {0x04, 0x0e, 0x04, 0x01, 0x03, 0x0c, 0x00};
  struct hci_transport_s transport;
  setup(&transport, reset, sizeof(reset));
  assert(!hci_controller_reset(&transport, 1000, NULL, NULL));
  assert(model.output_length == 4 && model.output[0] == 1 &&
         model.output[1] == 0x03 && model.output[2] == 0x0c &&
         model.output[3] == 0);

  const uint8_t version[] =
    {0x04, 0x0e, 0x0c,
     0x01, 0x01, 0x10, 0x00,
     0x09, 0x34, 0x12, 0x09, 0x0f, 0x00, 0x56, 0x78};
  struct hci_local_version_s info =
    {.hci_version = 0xff,.hci_revision = 0xffff,.lmp_version = 0xff,
     .manufacturer = 0xffff,.lmp_subversion = 0xffff};
  setup(&transport, version, sizeof(version));
  assert(!hci_controller_read_local_version(&transport, &info, 1000,
                                            NULL, NULL));
  assert(info.hci_version == 9 && info.hci_revision == 0x1234 &&
         info.lmp_version == 9 && info.manufacturer == 15 &&
         info.lmp_subversion == 0x7856);
  assert(model.output_length == 4 && model.output[1] == 0x01 &&
         model.output[2] == 0x10);

  const uint8_t address[] =
    {0x04, 0x0e, 0x0a,
     0x01, 0x09, 0x10, 0x00,
     0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
  struct hci_bd_addr_s bd;
  memset(&bd, 0, sizeof(bd));
  setup(&transport, address, sizeof(address));
  assert(!hci_controller_read_bd_addr(&transport, &bd, 1000, NULL, NULL));
  assert(bd.bytes[0] == 0x66 && bd.bytes[1] == 0x55 &&
         bd.bytes[2] == 0x44 && bd.bytes[3] == 0x33 &&
         bd.bytes[4] == 0x22 && bd.bytes[5] == 0x11);
  assert(model.output_length == 4 && model.output[1] == 0x09 &&
         model.output[2] == 0x10);
}

static void responses_and_faults(void)
{
  const uint8_t version[] =
    {0x04, 0x0e, 0x0c,
     0x01, 0x01, 0x10, 0x00,
     0x09, 0x34, 0x12, 0x09, 0x0f, 0x00, 0x56, 0x78};
  struct hci_transport_s transport;
  struct hci_local_version_s info, sentinel;
  memset(&sentinel, 0xa5, sizeof(sentinel));
  info = sentinel;

  uint8_t nonzero[] =
    {0x04, 0x0e, 0x0c,
     0x01, 0x01, 0x10, 0x0c,
     0x09, 0x34, 0x12, 0x09, 0x0f, 0x00, 0x56, 0x78};
  setup(&transport, nonzero, sizeof(nonzero));
  assert(hci_controller_read_local_version(&transport, &info, 1000, NULL,
                                            NULL) == -EIO);
  assert(!memcmp(&info, &sentinel, sizeof(info)) && !transport.fault);

  uint8_t short_version[] =
    {0x04, 0x0e, 0x0b,
     0x01, 0x01, 0x10, 0x00,
     0x09, 0x34, 0x12, 0x09, 0x0f, 0x00, 0x56};
  setup(&transport, short_version, sizeof(short_version));
  assert(hci_controller_read_local_version(&transport, &info, 1000, NULL,
                                            NULL) == -EPROTO);
  assert(!memcmp(&info, &sentinel, sizeof(info)) && !transport.fault);

  uint8_t long_version[] =
    {0x04, 0x0e, 0x0d,
     0x01, 0x01, 0x10, 0x00,
     0x09, 0x34, 0x12, 0x09, 0x0f, 0x00, 0x56, 0x78, 0x99};
  setup(&transport, long_version, sizeof(long_version));
  assert(hci_controller_read_local_version(&transport, &info, 1000, NULL,
                                            NULL) == -EPROTO);
  assert(!memcmp(&info, &sentinel, sizeof(info)) && !transport.fault);

  uint8_t status[] =
    {0x04, 0x0f, 0x04, 0x00, 0x01, 0x01, 0x10};
  setup(&transport, status, sizeof(status));
  assert(hci_controller_read_local_version(&transport, &info, 1000, NULL,
                                            NULL) == -EPROTO);
  assert(!memcmp(&info, &sentinel, sizeof(info)) && !transport.fault);

  const uint8_t reset_status[] =
    {0x04, 0x0f, 0x04, 0x00, 0x01, 0x03, 0x0c};
  setup(&transport, reset_status, sizeof(reset_status));
  assert(hci_controller_reset(&transport, 1000, NULL, NULL) == -EPROTO &&
         !transport.fault);

  const uint8_t wrong[] =
    {0x04, 0x0e, 0x04, 0x01, 0x01, 0x10, 0x00};
  setup(&transport, wrong, sizeof(wrong));
  assert(hci_controller_reset(&transport, 1000, NULL, NULL) == -EPROTO &&
         transport.fault);

  const uint8_t extra_reset[] =
    {0x04, 0x0e, 0x05, 0x01, 0x03, 0x0c, 0x00, 0xaa};
  setup(&transport, extra_reset, sizeof(extra_reset));
  assert(hci_controller_reset(&transport, 1000, NULL, NULL) == -EPROTO &&
         !transport.fault);

  const uint8_t short_address[] =
    {0x04, 0x0e, 0x09,
     0x01, 0x09, 0x10, 0x00,
     0x66, 0x55, 0x44, 0x33, 0x22};
  struct hci_bd_addr_s sentinel_bd, bd_result;
  memset(&sentinel_bd, 0xa5, sizeof(sentinel_bd));
  bd_result = sentinel_bd;
  setup(&transport, short_address, sizeof(short_address));
  assert(hci_controller_read_bd_addr(&transport, &bd_result, 1000, NULL,
                                     NULL) == -EPROTO);
  assert(!memcmp(&bd_result, &sentinel_bd, sizeof(bd_result)) &&
         !transport.fault);

  uint8_t async_version[sizeof(version) + 7];
  const uint8_t unrelated[] =
    {0x04, 0x0e, 0x04, 0x01, 0x03, 0x0c, 0x00};
  memcpy(async_version, unrelated, sizeof(unrelated));
  memcpy(async_version + sizeof(unrelated), version, sizeof(version));
  callback_calls = 0;
  setup(&transport, async_version, sizeof(async_version));
  assert(!hci_controller_read_local_version(&transport, &info, 1000,
                                            async_event, NULL));
  assert(callback_calls == 1 && info.manufacturer == 15);

  setup(&transport, version, sizeof(version));
  model.write_fail = true;
  assert(hci_controller_read_local_version(&transport, &info, 1000, NULL,
                                            NULL) == -EIO && transport.fault);
  assert(hci_controller_read_local_version(NULL, &info, 1000, NULL, NULL) ==
         -ENODEV);
  assert(hci_controller_read_local_version(&transport, NULL, 1000, NULL,
                                            NULL) == -EINVAL);
  struct hci_bd_addr_s bd;
  assert(hci_controller_read_bd_addr(&transport, NULL, 1000, NULL, NULL) ==
         -EINVAL);
  assert(hci_controller_read_bd_addr(NULL, &bd, 1000, NULL, NULL) ==
         -ENODEV);
}

static void capabilities(void)
{
  struct hci_transport_s transport;
  struct hci_supported_commands_s commands, commands_sentinel;
  struct hci_local_features_s features, features_sentinel;
  struct hci_buffer_size_s buffer, buffer_sentinel;
  uint8_t packet[71];

  memset(packet, 0, sizeof(packet));
  packet[0] = 0x04; packet[1] = 0x0e; packet[2] = 68; packet[3] = 1;
  packet[4] = 0x02; packet[5] = 0x10; packet[6] = 0;
  for (unsigned int i = 0; i < 64; i++) packet[7 + i] = (uint8_t)(i ^ 0x5a);
  memset(&commands_sentinel, 0xa5, sizeof(commands_sentinel));
  commands = commands_sentinel;
  setup(&transport, packet, sizeof(packet));
  assert(!hci_controller_read_local_commands(&transport, &commands, 1000,
                                             NULL, NULL));
  assert(!memcmp(commands.bytes, packet + 7, 64) &&
         model.output_length == 4 && model.output[1] == 0x02 &&
         model.output[2] == 0x10);

  const uint8_t feature_packet[] =
    {0x04, 0x0e, 0x0c, 0x01, 0x03, 0x10, 0x00,
     0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88};
  memset(&features_sentinel, 0xa5, sizeof(features_sentinel));
  features = features_sentinel;
  setup(&transport, feature_packet, sizeof(feature_packet));
  assert(!hci_controller_read_local_features(&transport, &features, 1000,
                                             NULL, NULL));
  assert(!memcmp(features.bytes, feature_packet + 7, 8) &&
         model.output[1] == 0x03 && model.output[2] == 0x10);

  const uint8_t buffer_packet[] =
    {0x04, 0x0e, 0x0b, 0x01, 0x05, 0x10, 0x00,
     0x34, 0x12, 0x56, 0x9a, 0x78, 0xde, 0xbc};
  memset(&buffer_sentinel, 0xa5, sizeof(buffer_sentinel));
  buffer = buffer_sentinel;
  setup(&transport, buffer_packet, sizeof(buffer_packet));
  assert(!hci_controller_read_buffer_size(&transport, &buffer, 1000,
                                          NULL, NULL));
  assert(buffer.acl_mtu == 0x1234 && buffer.sco_mtu == 0x56 &&
         buffer.acl_max_packets == 0x789a && buffer.sco_max_packets == 0xbcde);
  assert(model.output[1] == 0x05 && model.output[2] == 0x10);

  uint8_t short_commands[70];
  memcpy(short_commands, packet, 70);
  short_commands[2] = 67;
  commands = commands_sentinel;
  setup(&transport, short_commands, sizeof(short_commands));
  assert(hci_controller_read_local_commands(&transport, &commands, 1000,
                                            NULL, NULL) == -EPROTO);
  assert(!memcmp(&commands, &commands_sentinel, sizeof(commands)));

  uint8_t short_features[] =
    {0x04, 0x0e, 0x0b, 0x01, 0x03, 0x10, 0x00,
     0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77};
  features = features_sentinel;
  setup(&transport, short_features, sizeof(short_features));
  assert(hci_controller_read_local_features(&transport, &features, 1000,
                                            NULL, NULL) == -EPROTO);
  assert(!memcmp(&features, &features_sentinel, sizeof(features)));

  uint8_t long_buffer[] =
    {0x04, 0x0e, 0x0c, 0x01, 0x05, 0x10, 0x00,
     0x34, 0x12, 0x56, 0x9a, 0x78, 0xde, 0xbc, 0x00};
  buffer = buffer_sentinel;
  setup(&transport, long_buffer, sizeof(long_buffer));
  assert(hci_controller_read_buffer_size(&transport, &buffer, 1000, NULL,
                                         NULL) == -EPROTO);
  assert(!memcmp(&buffer, &buffer_sentinel, sizeof(buffer)));

  assert(hci_controller_read_local_commands(NULL, &commands, 1000, NULL,
                                            NULL) == -ENODEV);
  assert(hci_controller_read_local_commands(&transport, NULL, 1000, NULL,
                                            NULL) == -EINVAL);
  assert(hci_controller_read_local_features(&transport, NULL, 1000, NULL,
                                            NULL) == -EINVAL);
  assert(hci_controller_read_buffer_size(&transport, NULL, 1000, NULL,
                                         NULL) == -EINVAL);
}

static void configuration_commands(void)
{
  struct hci_transport_s transport;
  const uint8_t event_mask[8] =
    {0x14, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x20};
  const uint8_t le_event_mask[8] =
    {0x1f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  const uint8_t set_mask_reply[] =
    {0x04, 0x0e, 0x04, 0x01, 0x01, 0x0c, 0x00};
  const uint8_t le_mask_reply[] =
    {0x04, 0x0e, 0x04, 0x01, 0x01, 0x20, 0x00};
  const uint8_t scan_enable_reply[] =
    {0x04, 0x0e, 0x04, 0x01, 0x1a, 0x0c, 0x00};
  const uint8_t le_host_reply[] =
    {0x04, 0x0e, 0x04, 0x01, 0x6d, 0x0c, 0x00};
  const uint8_t scan_parameters_reply[] =
    {0x04, 0x0e, 0x04, 0x01, 0x0b, 0x20, 0x00};
  const uint8_t scan_enable_le_reply[] =
    {0x04, 0x0e, 0x04, 0x01, 0x0c, 0x20, 0x00};

  setup(&transport, set_mask_reply, sizeof(set_mask_reply));
  assert(!hci_controller_set_event_mask(&transport, event_mask, 1000,
                                        NULL, NULL));
  assert(model.output_length == 12 && model.output[0] == 1 &&
         model.output[1] == 0x01 && model.output[2] == 0x0c &&
         model.output[3] == 8 && !memcmp(model.output + 4, event_mask, 8));

  setup(&transport, le_mask_reply, sizeof(le_mask_reply));
  assert(!hci_controller_le_set_event_mask(&transport, le_event_mask, 1000,
                                           NULL, NULL));
  assert(model.output_length == 12 && model.output[1] == 0x01 &&
         model.output[2] == 0x20 && model.output[3] == 8 &&
         !memcmp(model.output + 4, le_event_mask, 8));

  setup(&transport, scan_enable_reply, sizeof(scan_enable_reply));
  assert(!hci_controller_write_scan_enable(
           &transport, HCI_SCAN_ENABLE_INQUIRY | HCI_SCAN_ENABLE_PAGE,
           1000, NULL, NULL));
  assert(model.output_length == 5 && model.output[1] == 0x1a &&
         model.output[2] == 0x0c && model.output[3] == 1 &&
         model.output[4] == 3);

  setup(&transport, le_host_reply, sizeof(le_host_reply));
  assert(!hci_controller_write_le_host_support(&transport, true, true,
                                               1000, NULL, NULL));
  assert(model.output_length == 6 && model.output[1] == 0x6d &&
         model.output[2] == 0x0c && model.output[3] == 2 &&
         model.output[4] == 1 && model.output[5] == 1);

  const struct hci_le_scan_parameters_s scan =
    {.interval = 0x0010, .window = 0x0008,
     .scan_type = HCI_LE_SCAN_TYPE_ACTIVE,
     .address_type = HCI_LE_ADDRESS_RANDOM,
     .filter_policy = HCI_LE_SCAN_FILTER_WHITELIST};
  setup(&transport, scan_parameters_reply, sizeof(scan_parameters_reply));
  assert(!hci_controller_le_set_scan_parameters(&transport, &scan, 1000,
                                                NULL, NULL));
  const uint8_t scan_command[] =
    {1, 0x0b, 0x20, 7, 1, 0x10, 0, 0x08, 0, 1, 1};
  assert(model.output_length == sizeof(scan_command) &&
         !memcmp(model.output, scan_command, sizeof(scan_command)));

  setup(&transport, scan_enable_le_reply, sizeof(scan_enable_le_reply));
  assert(!hci_controller_le_set_scan_enable(&transport, true, true, 1000,
                                            NULL, NULL));
  assert(model.output_length == 6 && model.output[1] == 0x0c &&
         model.output[2] == 0x20 && model.output[3] == 2 &&
         model.output[4] == 1 && model.output[5] == 1);

  uint8_t rejected[7] =
    {0x04, 0x0e, 0x04, 0x01, 0x01, 0x0c, 0x0c};
  setup(&transport, rejected, sizeof(rejected));
  assert(hci_controller_set_event_mask(&transport, event_mask, 1000, NULL,
                                        NULL) == -EIO && !transport.fault);
  uint8_t command_status[] =
    {0x04, 0x0f, 0x04, 0x00, 0x01, 0x01, 0x0c};
  setup(&transport, command_status, sizeof(command_status));
  assert(hci_controller_set_event_mask(&transport, event_mask, 1000, NULL,
                                        NULL) == -EPROTO && !transport.fault);
  uint8_t extra[] =
    {0x04, 0x0e, 0x05, 0x01, 0x01, 0x0c, 0x00, 0xaa};
  setup(&transport, extra, sizeof(extra));
  assert(hci_controller_set_event_mask(&transport, event_mask, 1000, NULL,
                                        NULL) == -EPROTO && !transport.fault);

  setup(&transport, set_mask_reply, sizeof(set_mask_reply));
  assert(hci_controller_set_event_mask(NULL, event_mask, 1000, NULL, NULL) ==
         -ENODEV);
  assert(hci_controller_set_event_mask(&transport, NULL, 1000, NULL, NULL) ==
         -EINVAL);
  assert(hci_controller_le_set_event_mask(NULL, le_event_mask, 1000, NULL,
                                          NULL) == -ENODEV);
  assert(hci_controller_le_set_event_mask(&transport, NULL, 1000, NULL,
                                          NULL) == -EINVAL);
  assert(hci_controller_write_scan_enable(&transport, 4, 1000, NULL, NULL) ==
         -EINVAL);
  assert(hci_controller_write_le_host_support(&transport, false, true, 1000,
                                               NULL, NULL) == -EINVAL);
  assert(hci_controller_le_set_scan_parameters(&transport, NULL, 1000, NULL,
                                                NULL) == -EINVAL);
  struct hci_le_scan_parameters_s bad = scan;
  bad.interval = 3;
  assert(hci_controller_le_set_scan_parameters(&transport, &bad, 1000, NULL,
                                                NULL) == -EINVAL);
  bad = scan; bad.interval = 0x4001;
  assert(hci_controller_le_set_scan_parameters(&transport, &bad, 1000, NULL,
                                                NULL) == -EINVAL);
  bad = scan; bad.window = 3;
  assert(hci_controller_le_set_scan_parameters(&transport, &bad, 1000, NULL,
                                                NULL) == -EINVAL);
  bad = scan; bad.window = 0x0011;
  assert(hci_controller_le_set_scan_parameters(&transport, &bad, 1000, NULL,
                                                NULL) == -EINVAL);
  bad = scan; bad.scan_type = 2;
  assert(hci_controller_le_set_scan_parameters(&transport, &bad, 1000, NULL,
                                                NULL) == -EINVAL);
  bad = scan; bad.address_type = 2;
  assert(hci_controller_le_set_scan_parameters(&transport, &bad, 1000, NULL,
                                                NULL) == -EINVAL);
  bad = scan; bad.filter_policy = 2;
  assert(hci_controller_le_set_scan_parameters(&transport, &bad, 1000, NULL,
                                                NULL) == -EINVAL);
  assert(model.output_length == 0 && !transport.fault);
}

static size_t append_packet(uint8_t *output, size_t offset,
                            const uint8_t *packet, size_t length)
{
  memcpy(output + offset, packet, length);
  return offset + length;
}

static size_t discovery_packets(uint8_t *output, uint8_t feature4,
                                uint16_t mtu, uint16_t acl_packets)
{
  const uint8_t reset[] =
    {0x04, 0x0e, 0x04, 0x01, 0x03, 0x0c, 0x00};
  const uint8_t version[] =
    {0x04, 0x0e, 0x0c, 0x01, 0x01, 0x10, 0x00,
     0x09, 0x34, 0x12, 0x09, 0x0f, 0x00, 0x56, 0x78};
  uint8_t commands[71];
  memset(commands, 0, sizeof(commands));
  commands[0] = 0x04; commands[1] = 0x0e; commands[2] = 68;
  commands[3] = 1; commands[4] = 2; commands[5] = 0x10; commands[6] = 0;
  for (unsigned int i = 0; i < 64; i++) commands[7 + i] = (uint8_t)i;
  uint8_t features[] =
    {0x04, 0x0e, 0x0c, 0x01, 0x03, 0x10, 0x00,
     0, 0, 0, 0, 0, 0, 0, 0};
  features[7 + 4] = feature4;
  uint8_t buffer[] =
    {0x04, 0x0e, 0x0b, 0x01, 0x05, 0x10, 0x00,
     0, 0, 0x00, 0, 0, 0, 0};
  buffer[7] = (uint8_t)mtu;
  buffer[8] = (uint8_t)(mtu >> 8);
  buffer[10] = (uint8_t)acl_packets;
  buffer[11] = (uint8_t)(acl_packets >> 8);
  const uint8_t address[] =
    {0x04, 0x0e, 0x0a, 0x01, 0x09, 0x10, 0x00,
     0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
  size_t length = 0;
  length = append_packet(output, length, reset, sizeof(reset));
  length = append_packet(output, length, version, sizeof(version));
  length = append_packet(output, length, commands, sizeof(commands));
  length = append_packet(output, length, features, sizeof(features));
  length = append_packet(output, length, buffer, sizeof(buffer));
  return append_packet(output, length, address, sizeof(address));
}

static void controller_initialization(void)
{
  const uint8_t set_mask[] =
    {0x04, 0x0e, 0x04, 0x01, 0x01, 0x0c, 0x00};
  const uint8_t le_mask[] =
    {0x04, 0x0e, 0x04, 0x01, 0x01, 0x20, 0x00};
  const uint8_t le_host[] =
    {0x04, 0x0e, 0x04, 0x01, 0x6d, 0x0c, 0x00};
  const uint8_t event_mask[8] = {0x14, 0, 4, 2, 0, 0, 0, 0x20};
  const uint8_t le_event_mask[8] = {0x02, 0, 0, 0, 0, 0, 0, 0};
  uint8_t packet[256];
  struct hci_transport_s transport;
  struct hci_controller_policy_s policy =
    {event_mask, le_event_mask, HCI_LE_HOST_SIMULTANEOUS};
  struct hci_controller_info_s info, sentinel;
  memset(&sentinel, 0xa5, sizeof(sentinel));
  info = sentinel;

  size_t length = discovery_packets(packet, 0x40, 1021, 8);
  length = append_packet(packet, length, set_mask, sizeof(set_mask));
  length = append_packet(packet, length, le_mask, sizeof(le_mask));
  length = append_packet(packet, length, le_host, sizeof(le_host));
  setup(&transport, packet, length);
  assert(!hci_controller_initialize(&transport, &policy, &info, 1000, NULL,
                                    NULL));
  assert(model.writes == 9 && model.opcodes[6] == HCI_OP_SET_EVENT_MASK &&
         model.opcodes[7] == HCI_OP_LE_SET_EVENT_MASK &&
         model.opcodes[8] == HCI_OP_WRITE_LE_HOST_SUPPORT &&
         model.output_length == 6 && model.output[4] == 1 &&
         model.output[5] == 1);
  assert(info.version.manufacturer == 15 && info.buffer.acl_mtu == 1021 &&
         info.buffer.acl_max_packets == 8 && info.address.bytes[0] == 0x66 &&
         info.le_supported && info.br_edr_supported);

  policy.le_event_mask = NULL;
  policy.le_host_mode = HCI_LE_HOST_ENABLED;
  length = discovery_packets(packet, 0x40, 64, 4);
  length = append_packet(packet, length, set_mask, sizeof(set_mask));
  length = append_packet(packet, length, le_host, sizeof(le_host));
  setup(&transport, packet, length);
  assert(!hci_controller_initialize(&transport, &policy, &info, 1000, NULL,
                                    NULL));
  assert(model.writes == 8 && model.opcodes[7] ==
         HCI_OP_WRITE_LE_HOST_SUPPORT && model.output[4] == 1 &&
         model.output[5] == 0);

  policy.le_host_mode = HCI_LE_HOST_DISABLED;
  length = discovery_packets(packet, 0x20, 64, 4);
  length = append_packet(packet, length, set_mask, sizeof(set_mask));
  setup(&transport, packet, length);
  assert(!hci_controller_initialize(&transport, &policy, &info, 1000, NULL,
                                    NULL));
  assert(model.writes == 7 && !info.le_supported &&
         !info.br_edr_supported);

  info = sentinel;
  policy.le_event_mask = le_event_mask;
  length = discovery_packets(packet, 0x20, 64, 4);
  setup(&transport, packet, length);
  assert(hci_controller_initialize(&transport, &policy, &info, 1000, NULL,
                                    NULL) == -ENOTSUP && model.writes == 6 &&
         !memcmp(&info, &sentinel, sizeof(info)));
  policy.le_event_mask = NULL;
  policy.le_host_mode = HCI_LE_HOST_ENABLED;
  length = discovery_packets(packet, 0x20, 64, 4);
  setup(&transport, packet, length);
  assert(hci_controller_initialize(&transport, &policy, &info, 1000, NULL,
                                    NULL) == -ENOTSUP && model.writes == 6 &&
         !memcmp(&info, &sentinel, sizeof(info)));
  policy.le_event_mask = NULL;
  policy.le_host_mode = HCI_LE_HOST_SIMULTANEOUS;
  length = discovery_packets(packet, 0x60, 64, 4);
  setup(&transport, packet, length);
  assert(hci_controller_initialize(&transport, &policy, &info, 1000, NULL,
                                    NULL) == -ENOTSUP && model.writes == 6 &&
         !memcmp(&info, &sentinel, sizeof(info)));

  policy.le_host_mode = HCI_LE_HOST_DISABLED;
  length = discovery_packets(packet, 0x40, 0, 4);
  setup(&transport, packet, length);
  assert(hci_controller_initialize(&transport, &policy, &info, 1000, NULL,
                                    NULL) == -ENOTSUP && model.writes == 6 &&
         !memcmp(&info, &sentinel, sizeof(info)));

  length = discovery_packets(packet, 0x40, 1022, 4);
  setup(&transport, packet, length);
  assert(hci_controller_initialize(&transport, &policy, &info, 1000, NULL,
                                    NULL) == -ENOTSUP && model.writes == 6 &&
         !memcmp(&info, &sentinel, sizeof(info)));

  length = discovery_packets(packet, 0x40, 64, 0);
  setup(&transport, packet, length);
  assert(hci_controller_initialize(&transport, &policy, &info, 1000, NULL,
                                    NULL) == -ENOTSUP && model.writes == 6 &&
         !memcmp(&info, &sentinel, sizeof(info)));

  uint8_t failed_mask[] =
    {0x04, 0x0e, 0x04, 0x01, 0x01, 0x0c, 0x0c};
  length = discovery_packets(packet, 0x40, 64, 4);
  length = append_packet(packet, length, failed_mask, sizeof(failed_mask));
  setup(&transport, packet, length);
  assert(hci_controller_initialize(&transport, &policy, &info, 1000, NULL,
                                    NULL) == -EIO && model.writes == 7 &&
         !transport.fault && !memcmp(&info, &sentinel, sizeof(info)));

  const uint8_t empty[] = {0};
  setup(&transport, empty, 0);
  assert(hci_controller_initialize(NULL, &policy, &info, 1000, NULL, NULL) ==
         -ENODEV);
  assert(hci_controller_initialize(&transport, NULL, &info, 1000, NULL,
                                    NULL) == -EINVAL);
  assert(hci_controller_initialize(&transport, &policy, NULL, 1000, NULL,
                                    NULL) == -EINVAL);
  struct hci_controller_policy_s invalid = policy;
  invalid.event_mask = NULL;
  assert(hci_controller_initialize(&transport, &invalid, &info, 1000, NULL,
                                    NULL) == -EINVAL);
  invalid = policy;
  invalid.le_host_mode = 3;
  assert(hci_controller_initialize(&transport, &invalid, &info, 1000, NULL,
                                    NULL) == -EINVAL && model.writes == 0);

  length = discovery_packets(packet, 0x40, 64, 4);
  setup(&transport, packet, length);
  model.write_fail = true;
  assert(hci_controller_initialize(&transport, &policy, &info, 1000, NULL,
                                    NULL) == -EIO && transport.fault &&
         model.writes == 1);
}

static void le_connection_commands(void)
{
  struct hci_transport_s transport;
  const struct hci_le_connection_parameters_s valid =
    {.scan_interval = 0x10, .scan_window = 0x08,
     .interval_min = 0x18, .interval_max = 0x28,
     .latency = 0, .supervision_timeout = 0xfa,
     .minimum_ce_length = 0x10, .maximum_ce_length = 0x20,
     .filter_policy = HCI_LE_CONNECTION_FILTER_ACCEPT_ALL,
     .peer_address_type = HCI_LE_ADDRESS_RANDOM,
     .peer_address = {1, 2, 3, 4, 5, 6},
     .own_address_type = HCI_LE_OWN_ADDRESS_PUBLIC};
  const uint8_t command_status[] =
    {0x04, 0x0f, 0x04, 0x00, 0x01, 0x0d, 0x20};
  setup(&transport, command_status, sizeof(command_status));
  struct hci_le_connection_parameters_s bad = valid;
  bad.scan_interval = 3;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.scan_interval = 0x4001;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.scan_window = 3;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.scan_window = bad.scan_interval + 1;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.filter_policy = 2;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.peer_address_type = 2;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.own_address_type = 4;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.interval_min = 5;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.interval_max = 0x0c81;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.interval_max = 0x17;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.latency = 0x01f4; bad.interval_min = 6;
  bad.interval_max = 6; bad.supervision_timeout = 0x0c80;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.supervision_timeout = 9;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.supervision_timeout = 0x0c81;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.supervision_timeout = 0x0a; bad.interval_max = 0x28;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  bad = valid; bad.maximum_ce_length = bad.minimum_ce_length - 1;
  assert(hci_controller_le_create_connection(&transport, &bad, 1000, NULL,
                                              NULL) == -EINVAL);
  assert(model.writes == 0 && !transport.fault);

  assert(!hci_controller_le_create_connection(&transport, &valid, 1000, NULL,
                                               NULL));
  assert(model.writes == 1 && model.output_length == 29 &&
         model.output[0] == 1 && model.output[1] == 0x0d &&
         model.output[2] == 0x20 && model.output[3] == 25 &&
         model.output[4] == 0x10 && model.output[5] == 0 &&
         model.output[6] == 8 && model.output[7] == 0 &&
         model.output[8] == 0 && model.output[9] == 1 &&
         !memcmp(model.output + 10, valid.peer_address, 6) &&
         model.output[16] == 0 && model.output[17] == 0x18 &&
         model.output[19] == 0x28 && model.output[21] == 0 &&
         model.output[23] == 0xfa && model.output[25] == 0x10 &&
         model.output[27] == 0x20);

  const uint8_t cancel_reply[] =
    {0x04, 0x0e, 0x04, 0x01, 0x0e, 0x20, 0x00};
  setup(&transport, cancel_reply, sizeof(cancel_reply));
  assert(!hci_controller_le_create_connection_cancel(&transport, 1000,
                                                      NULL, NULL));
  assert(model.output_length == 4 && model.output[1] == 0x0e &&
         model.output[2] == 0x20);

  const uint8_t failed_status[] =
    {0x04, 0x0f, 0x04, 0x0c, 0x01, 0x0d, 0x20};
  setup(&transport, failed_status, sizeof(failed_status));
  assert(hci_controller_le_create_connection(&transport, &valid, 1000, NULL,
                                              NULL) == -EIO && !transport.fault);
  const uint8_t immediate_complete[] =
    {0x04, 0x0e, 0x04, 0x01, 0x0d, 0x20, 0x00};
  setup(&transport, immediate_complete, sizeof(immediate_complete));
  assert(hci_controller_le_create_connection(&transport, &valid, 1000, NULL,
                                              NULL) == -EPROTO &&
         !transport.fault);
  const uint8_t cancel_status[] =
    {0x04, 0x0f, 0x04, 0x00, 0x01, 0x0e, 0x20};
  setup(&transport, cancel_status, sizeof(cancel_status));
  assert(hci_controller_le_create_connection_cancel(&transport, 1000, NULL,
                                                     NULL) == -EPROTO &&
         !transport.fault);

  setup(&transport, command_status, sizeof(command_status));
  model.write_fail = true;
  assert(hci_controller_le_create_connection(&transport, &valid, 1000, NULL,
                                              NULL) == -EIO && transport.fault);
  assert(hci_controller_le_create_connection(NULL, &valid, 1000, NULL, NULL) ==
         -ENODEV);
  assert(hci_controller_le_create_connection(&transport, NULL, 1000, NULL,
                                              NULL) == -EINVAL);
  assert(hci_controller_le_create_connection_cancel(NULL, 1000, NULL, NULL) ==
         -ENODEV);

  const uint8_t disconnect_status[] =
    {0x04, 0x0f, 0x04, 0x00, 0x01, 0x06, 0x04};
  setup(&transport, disconnect_status, sizeof(disconnect_status));
  assert(hci_controller_disconnect(&transport, 0x1234, 1, 1000, NULL, NULL) ==
         -EINVAL);
  assert(hci_controller_disconnect(&transport, 1, 0, 1000, NULL, NULL) ==
         -EINVAL && model.writes == 0);
  assert(!hci_controller_disconnect(&transport, 0x0234, 0x13, 1000, NULL,
                                    NULL));
  assert(model.output_length == 7 && model.output[0] == 1 &&
         model.output[1] == 0x06 && model.output[2] == 0x04 &&
         model.output[3] == 3 && model.output[4] == 0x34 &&
         model.output[5] == 0x02 && model.output[6] == 0x13);
  const uint8_t disconnect_failed[] =
    {0x04, 0x0f, 0x04, 0x0c, 0x01, 0x06, 0x04};
  setup(&transport, disconnect_failed, sizeof(disconnect_failed));
  assert(hci_controller_disconnect(&transport, 1, 0x13, 1000, NULL, NULL) ==
         -EIO && !transport.fault);
  const uint8_t disconnect_complete[] =
    {0x04, 0x0e, 0x04, 0x01, 0x06, 0x04, 0x00};
  setup(&transport, disconnect_complete, sizeof(disconnect_complete));
  assert(hci_controller_disconnect(&transport, 1, 0x13, 1000, NULL, NULL) ==
         -EPROTO && !transport.fault);
  setup(&transport, disconnect_status, sizeof(disconnect_status));
  model.write_fail = true;
  assert(hci_controller_disconnect(&transport, 1, 0x13, 1000, NULL, NULL) ==
         -EIO && transport.fault);
  assert(hci_controller_disconnect(NULL, 1, 0x13, 1000, NULL, NULL) ==
         -ENODEV);
}

static void le_advertising_commands(void)
{
  struct hci_transport_s transport;
  const struct hci_le_advertising_parameters_s valid =
    {.interval_min = 0x0120, .interval_max = 0x0140,
     .type = HCI_LE_ADV_TYPE_SCANNABLE_UNDIRECTED,
     .own_address_type = HCI_LE_OWN_ADDRESS_RANDOM,
     .peer_address_type = HCI_LE_ADDRESS_RANDOM,
     .peer_address = {1, 2, 3, 4, 5, 6},
     .channel_map = HCI_LE_ADV_CHANNELS_ALL,
     .filter_policy = HCI_LE_ADV_FILTER_ACCEPT_ALL};
  const uint8_t parameters_reply[] =
    {0x04, 0x0e, 0x04, 0x01, 0x06, 0x20, 0x00};
  setup(&transport, parameters_reply, sizeof(parameters_reply));
  struct hci_le_advertising_parameters_s bad = valid;
  bad.interval_min = 0x001f;
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &bad, 1000, NULL, NULL) == -EINVAL);
  bad = valid; bad.interval_min = 0x4001;
  bad.interval_max = bad.interval_min;
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &bad, 1000, NULL, NULL) == -EINVAL);
  bad = valid; bad.interval_max = 0x001f;
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &bad, 1000, NULL, NULL) == -EINVAL);
  bad = valid; bad.interval_max = 0x4001;
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &bad, 1000, NULL, NULL) == -EINVAL);
  bad = valid; bad.interval_max = valid.interval_min - 1;
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &bad, 1000, NULL, NULL) == -EINVAL);
  bad = valid; bad.type = 4;
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &bad, 1000, NULL, NULL) == -EINVAL);
  bad = valid; bad.own_address_type = 4;
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &bad, 1000, NULL, NULL) == -EINVAL);
  bad = valid; bad.peer_address_type = 4;
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &bad, 1000, NULL, NULL) == -EINVAL);
  bad = valid; bad.channel_map = 0;
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &bad, 1000, NULL, NULL) == -EINVAL);
  bad = valid; bad.channel_map = 8;
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &bad, 1000, NULL, NULL) == -EINVAL);
  bad = valid; bad.filter_policy = 2;
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &bad, 1000, NULL, NULL) == -EINVAL);
  assert(hci_controller_le_set_advertising_parameters(
           &transport, NULL, 1000, NULL, NULL) == -EINVAL);
  assert(model.writes == 0 && !transport.fault);

  assert(!hci_controller_le_set_advertising_parameters(
           &transport, &valid, 1000, NULL, NULL));
  const uint8_t expected[] =
    {1, 0x06, 0x20, 15, 0x20, 1, 0x40, 1, 2, 1, 1, 1, 2, 3, 4, 5, 6, 7,
     0};
  assert(model.writes == 1 && model.output_length == sizeof(expected) &&
         !memcmp(model.output, expected, sizeof(expected)));

  const uint8_t failed[] =
    {0x04, 0x0e, 0x04, 0x01, 0x06, 0x20, 0x0c};
  setup(&transport, failed, sizeof(failed));
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &valid, 1000, NULL, NULL) == -EIO &&
         !transport.fault);
  const uint8_t extra[] =
    {0x04, 0x0e, 0x05, 0x01, 0x06, 0x20, 0x00, 0xaa};
  setup(&transport, extra, sizeof(extra));
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &valid, 1000, NULL, NULL) == -EPROTO &&
         !transport.fault);
  setup(&transport, parameters_reply, sizeof(parameters_reply));
  model.write_fail = true;
  assert(hci_controller_le_set_advertising_parameters(
           &transport, &valid, 1000, NULL, NULL) == -EIO &&
         transport.fault);
  assert(hci_controller_le_set_advertising_parameters(
           NULL, &valid, 1000, NULL, NULL) == -ENODEV);

  const uint8_t advertising_reply[] =
    {0x04, 0x0e, 0x04, 0x01, 0x08, 0x20, 0x00};
  const uint8_t scan_reply[] =
    {0x04, 0x0e, 0x04, 0x01, 0x09, 0x20, 0x00};
  const uint8_t enable_reply[] =
    {0x04, 0x0e, 0x04, 0x01, 0x0a, 0x20, 0x00};
  const uint8_t advertising[] = {2, 1, 6};
  const uint8_t scan_response[] = {2, 9, 0x41};
  setup(&transport, advertising_reply, sizeof(advertising_reply));
  assert(hci_controller_le_set_advertising_data(
           &transport, advertising, 32, 1000, NULL, NULL) == -EINVAL);
  assert(hci_controller_le_set_advertising_data(
           &transport, NULL, 1, 1000, NULL, NULL) == -EINVAL);
  assert(model.writes == 0 && !transport.fault);
  assert(!hci_controller_le_set_advertising_data(
           &transport, advertising, sizeof(advertising), 1000, NULL, NULL));
  assert(model.output_length == 36 && model.output[0] == 1 &&
         model.output[1] == 0x08 && model.output[2] == 0x20 &&
         model.output[3] == 32 && model.output[4] == 3 &&
         !memcmp(model.output + 5, advertising, sizeof(advertising)));
  for (unsigned int i = 5 + sizeof(advertising); i < 36; i++)
    {
      assert(model.output[i] == 0);
    }

  setup(&transport, scan_reply, sizeof(scan_reply));
  assert(!hci_controller_le_set_scan_response_data(
           &transport, scan_response, sizeof(scan_response), 1000, NULL,
           NULL));
  assert(model.output_length == 36 && model.output[1] == 0x09 &&
         model.output[2] == 0x20 && model.output[3] == 32 &&
         model.output[4] == 3 &&
         !memcmp(model.output + 5, scan_response, sizeof(scan_response)));

  setup(&transport, enable_reply, sizeof(enable_reply));
  assert(!hci_controller_le_set_advertising_enable(
           &transport, true, 1000, NULL, NULL));
  assert(model.output_length == 5 && model.output[1] == 0x0a &&
         model.output[2] == 0x20 && model.output[3] == 1 &&
         model.output[4] == 1);
  setup(&transport, enable_reply, sizeof(enable_reply));
  assert(!hci_controller_le_set_advertising_enable(
           &transport, false, 1000, NULL, NULL) && model.output[4] == 0);
  const uint8_t enabled_extra[] =
    {0x04, 0x0e, 0x05, 0x01, 0x0a, 0x20, 0x00, 0xaa};
  setup(&transport, enabled_extra, sizeof(enabled_extra));
  assert(hci_controller_le_set_advertising_enable(
           &transport, true, 1000, NULL, NULL) == -EPROTO &&
         !transport.fault);
  setup(&transport, enable_reply, sizeof(enable_reply));
  model.write_fail = true;
  assert(hci_controller_le_set_advertising_enable(
           &transport, true, 1000, NULL, NULL) == -EIO && transport.fault);
  assert(hci_controller_le_set_advertising_enable(
           NULL, true, 1000, NULL, NULL) == -ENODEV);
}

int main(void)
{
  discovery();
  responses_and_faults();
  capabilities();
  configuration_commands();
  controller_initialization();
  le_connection_commands();
  le_advertising_commands();
  puts("HCI controller discovery tests passed.");
  return 0;
}
