/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "bsp/arm64/raspi4b/src/raspi4b_bt_hci.h"

struct model_s
{
  uint8_t input[256], output[16];
  size_t input_length, input_offset, output_length;
  uint64_t now;
  unsigned int closes, recovers;
  bool write_fail, close_fail, recover_fail, interrupt;
};

static struct model_s model;

bool up_interrupt_context(void)
{
  return model.interrupt;
}

int raspi4b_bt_device_write(struct raspi4b_bt_device_s *device,
                            const uint8_t *bytes, size_t count,
                            unsigned int timeout_us)
{
  assert(device != NULL && device->identity == device && device->ready);
  assert(bytes != NULL && timeout_us >= 1 && timeout_us <= 1000000);
  if (model.write_fail)
    return -EIO;
  assert(count <= sizeof(model.output));
  memcpy(model.output, bytes, count);
  model.output_length = count;
  return 0;
}

int raspi4b_bt_device_read(struct raspi4b_bt_device_s *device,
                           uint8_t *bytes, size_t count,
                           unsigned int timeout_us)
{
  assert(device != NULL && device->identity == device && device->ready);
  assert(bytes != NULL && count == 1 && timeout_us >= 1 &&
         timeout_us <= 1000000);
  if (model.input_offset == model.input_length)
    return -ETIMEDOUT;
  *bytes = model.input[model.input_offset++];
  model.now++;
  return 0;
}

int raspi4b_bt_device_now_us(struct raspi4b_bt_device_s *device,
                             uint64_t *now_us)
{
  assert(device != NULL && device->identity == device && now_us != NULL);
  *now_us = model.now;
  return 0;
}

int raspi4b_bt_device_close(struct raspi4b_bt_device_s *device)
{
  assert(device != NULL && device->identity == device);
  if (model.close_fail)
    return -EIO;
  model.closes++;
  memset(device, 0, sizeof(*device));
  return 0;
}

int raspi4b_bt_device_recover_close(struct raspi4b_bt_device_s *device)
{
  assert(device != NULL && device->identity == device);
  if (model.recover_fail)
    return -EUCLEAN;
  model.recovers++;
  memset(device, 0, sizeof(*device));
  return 0;
}

static void setup(struct raspi4b_bt_device_s *device, uint8_t *input,
                  size_t length)
{
  memset(&model, 0, sizeof(model));
  assert(length <= sizeof(model.input));
  memcpy(model.input, input, length);
  model.input_length = length;
  memset(device, 0, sizeof(*device));
  device->identity = device;
  device->ready = true;
  device->bus.identity = &device->bus;
  device->bus.ready = true;
}

static void normal_and_validation(void)
{
  const uint8_t reset[] =
    {0x04, 0x0e, 0x04, 0x01, 0x03, 0x0c, 0x00};
  const uint8_t version[] =
    {0x04, 0x0e, 0x0c, 0x01, 0x01, 0x10, 0x00,
     0x09, 0x34, 0x12, 0x09, 0x0f, 0x00, 0x56, 0x78};
  const uint8_t address[] =
    {0x04, 0x0e, 0x0a, 0x01, 0x09, 0x10, 0x00,
     0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
  struct raspi4b_bt_device_s device;
  struct raspi4b_bt_hci_s hci, other;
  struct hci_local_version_s info;
  struct hci_bd_addr_s bd;
  memset(&hci, 0, sizeof(hci)); memset(&other, 0, sizeof(other));
  setup(&device, (uint8_t *)reset, sizeof(reset));

  assert(raspi4b_bt_hci_initialize(NULL, &device) == -EINVAL);
  assert(raspi4b_bt_hci_initialize(&hci, NULL) == -EINVAL);
  device.ready = false;
  assert(raspi4b_bt_hci_initialize(&hci, &device) == -ENODEV);
  device.ready = true; device.fault = true;
  assert(raspi4b_bt_hci_initialize(&hci, &device) == -ENODEV);
  device.fault = false; device.bus.fault = true;
  assert(raspi4b_bt_hci_initialize(&hci, &device) == -ENODEV);
  device.bus.fault = false; model.interrupt = true;
  assert(raspi4b_bt_hci_initialize(&hci, &device) == -EPERM);
  model.interrupt = false;
  assert(!raspi4b_bt_hci_initialize(&hci, &device));
  assert(raspi4b_bt_hci_initialize(&hci, &device) == -EBUSY);
  assert(!raspi4b_bt_hci_reset(&hci, 1000, NULL, NULL));
  assert(model.output_length == 4 && model.output[1] == 3 &&
         model.output[2] == 0x0c);

  memcpy(model.input, version, sizeof(version));
  model.input_length = sizeof(version); model.input_offset = 0;
  assert(!raspi4b_bt_hci_read_local_version(&hci, &info, 1000, NULL,
                                             NULL));
  assert(info.hci_version == 9 && info.manufacturer == 15);
  uint8_t commands_event[71];
  memset(commands_event, 0, sizeof(commands_event));
  commands_event[0] = 4; commands_event[1] = 0x0e; commands_event[2] = 68;
  commands_event[3] = 1; commands_event[4] = 2; commands_event[5] = 0x10;
  for (unsigned int i = 0; i < 64; i++) commands_event[7 + i] = (uint8_t)i;
  struct hci_supported_commands_s commands;
  memcpy(model.input, commands_event, sizeof(commands_event));
  model.input_length = sizeof(commands_event); model.input_offset = 0;
  assert(!raspi4b_bt_hci_read_local_commands(&hci, &commands, 1000, NULL,
                                              NULL));
  assert(commands.bytes[0] == 0 && commands.bytes[63] == 63);
  const uint8_t features_event[] =
    {4, 0x0e, 12, 1, 3, 0x10, 0, 1, 2, 3, 4, 5, 6, 7, 8};
  struct hci_local_features_s features;
  memcpy(model.input, features_event, sizeof(features_event));
  model.input_length = sizeof(features_event); model.input_offset = 0;
  assert(!raspi4b_bt_hci_read_local_features(&hci, &features, 1000, NULL,
                                              NULL));
  assert(features.bytes[0] == 1 && features.bytes[7] == 8);
  const uint8_t buffer_event[] =
    {4, 0x0e, 11, 1, 5, 0x10, 0, 0x34, 0x12, 0x56, 0x9a, 0x78, 0xde, 0xbc};
  struct hci_buffer_size_s buffers;
  memcpy(model.input, buffer_event, sizeof(buffer_event));
  model.input_length = sizeof(buffer_event); model.input_offset = 0;
  assert(!raspi4b_bt_hci_read_buffer_size(&hci, &buffers, 1000, NULL,
                                           NULL));
  assert(buffers.acl_mtu == 0x1234 && buffers.acl_max_packets == 0x789a);
  memcpy(model.input, address, sizeof(address));
  model.input_length = sizeof(address); model.input_offset = 0;
  assert(!raspi4b_bt_hci_read_bd_addr(&hci, &bd, 1000, NULL, NULL));
  assert(bd.bytes[0] == 0x66 && bd.bytes[5] == 0x11);
  assert(!raspi4b_bt_hci_close(&hci));
  assert(model.closes == 1 && hci.identity == NULL &&
         device.identity == NULL);
}

static void fault_recovery(void)
{
  const uint8_t reset[] =
    {0x04, 0x0e, 0x04, 0x01, 0x03, 0x0c, 0x00};
  struct raspi4b_bt_device_s device;
  struct raspi4b_bt_hci_s hci;
  memset(&hci, 0, sizeof(hci));
  setup(&device, (uint8_t *)reset, sizeof(reset));
  assert(!raspi4b_bt_hci_initialize(&hci, &device));
  model.write_fail = true;
  assert(raspi4b_bt_hci_reset(&hci, 1000, NULL, NULL) == -EIO &&
         hci.transport.fault);
  assert(raspi4b_bt_hci_close(&hci) == -EUCLEAN && model.closes == 0);
  model.recover_fail = true;
  assert(raspi4b_bt_hci_recover_close(&hci) == -EUCLEAN &&
         hci.identity == &hci && hci.device == &device);
  model.recover_fail = false;
  assert(!raspi4b_bt_hci_recover_close(&hci));
  assert(model.recovers == 1 && hci.identity == NULL &&
         device.identity == NULL);

  setup(&device, (uint8_t *)reset, sizeof(reset));
  assert(!raspi4b_bt_hci_initialize(&hci, &device));
  device.fault = true;
  assert(raspi4b_bt_hci_close(&hci) == -EUCLEAN && model.closes == 0);
  device.fault = false;
  model.close_fail = true;
  assert(raspi4b_bt_hci_close(&hci) == -EIO && hci.identity == &hci);
  model.close_fail = false;
  assert(!raspi4b_bt_hci_recover_close(&hci));

  setup(&device, (uint8_t *)reset, sizeof(reset));
  assert(!raspi4b_bt_hci_initialize(&hci, &device));
  model.interrupt = true;
  assert(raspi4b_bt_hci_close(&hci) == -EPERM);
  assert(raspi4b_bt_hci_recover_close(&hci) == -EPERM);
  model.interrupt = false;
  assert(!raspi4b_bt_hci_recover_close(&hci));
}

int main(void)
{
  normal_and_validation();
  fault_recovery();
  puts("Bluetooth HCI adapter tests passed.");
  return 0;
}
