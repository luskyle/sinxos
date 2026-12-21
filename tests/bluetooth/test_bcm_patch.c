/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_bcm_patch.h"

struct model_s
{
  uint8_t input[1024], written[1024];
  size_t input_length, input_offset, written_length;
  uint64_t now;
  uint32_t delays[4];
  unsigned int delay_count;
};

static struct model_s model;

static int mwrite(void *context, const uint8_t *bytes, size_t count,
                  unsigned int timeout_us)
{
  assert(context == &model && timeout_us > 0 &&
         model.written_length + count <= sizeof(model.written));
  memcpy(model.written + model.written_length, bytes, count);
  model.written_length += count;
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

static void delay(void *context, uint32_t microseconds)
{
  assert(context == &model && model.delay_count < 4);
  model.delays[model.delay_count++] = microseconds;
}

static const struct hci_transport_ops_s ops = {mwrite, mread, mnow, &model};

static void append_complete(uint8_t opcode_low, uint8_t opcode_high,
                            uint8_t status)
{
  uint8_t event[] =
    {4, 0x0e, 4, 1, opcode_low, opcode_high, status};
  assert(model.input_length + sizeof(event) <= sizeof(model.input));
  memcpy(model.input + model.input_length, event, sizeof(event));
  model.input_length += sizeof(event);
}

static size_t make_blob(uint8_t *blob)
{
  const uint8_t first[] = {0x01, 0xfc, 3, 0xaa, 0xbb, 0xcc};
  const uint8_t second[] = {0x4e, 0xfc, 0};
  const uint8_t third[] = {0x18, 0xfc, 1, 0x5a};
  memcpy(blob, first, sizeof(first));
  memcpy(blob + sizeof(first), second, sizeof(second));
  memcpy(blob + sizeof(first) + sizeof(second), third, sizeof(third));
  return sizeof(first) + sizeof(second) + sizeof(third);
}

static void validate(void)
{
  uint8_t blob[64];
  size_t size = make_blob(blob);
  unsigned int count = 99;
  assert(!hci_bcm_patch_validate(blob, size, 3, &count) && count == 3);
  for (size_t cut = 1; cut < size; cut++)
    {
      unsigned int untouched = 77;
      int ret = hci_bcm_patch_validate(blob, cut, 3, &untouched);
      if (cut == 6 || cut == 9)
        {
          assert(ret == 0 && untouched == (cut == 6 ? 1u : 2u));
        }
      else
        {
          assert(ret == -EPROTO && untouched == 77);
        }
    }
  count = 99;
  assert(hci_bcm_patch_validate(blob, size - 1, 3, &count) == -EPROTO &&
         count == 99);
  assert(hci_bcm_patch_validate(NULL, size, 3, &count) == -EINVAL);
  assert(hci_bcm_patch_validate(blob, 0, 3, &count) == -EINVAL);
  assert(hci_bcm_patch_validate(blob, size, 3, NULL) == -EINVAL);
  assert(hci_bcm_patch_validate(blob, size, 0, &count) == -ERANGE);
  assert(hci_bcm_patch_validate(blob, size, 2, &count) == -ERANGE);
  assert(hci_bcm_patch_validate(blob, size, 4097, &count) == -ERANGE);
  assert(hci_bcm_patch_validate((void *)(UINTPTR_MAX - 2), 3, 3, &count) ==
         -EINVAL);
}

static void reset_model(void)
{
  memset(&model, 0, sizeof(model));
}

static void download(void)
{
  uint8_t blob[64];
  size_t size = make_blob(blob);
  reset_model();
  struct hci_transport_s transport;
  memset(&transport, 0, sizeof(transport));
  assert(!hci_transport_initialize(&transport, &ops));
  append_complete(0x2e, 0xfc, 0);
  append_complete(0x01, 0xfc, 0);
  append_complete(0x4e, 0xfc, 0);
  append_complete(0x18, 0xfc, 0);
  struct hci_bcm_patch_config_s config =
    {.blob = blob,.size = size,.max_commands = 3,
     .command_timeout_us = 1000,.delay_us = delay,.delay_context = &model};
  assert(!hci_bcm_patch_download(&transport, &config));
  const uint8_t expected[] =
    {1, 0x2e, 0xfc, 0,
     1, 0x01, 0xfc, 3, 0xaa, 0xbb, 0xcc,
     1, 0x4e, 0xfc, 0,
     1, 0x18, 0xfc, 1, 0x5a};
  assert(model.written_length == sizeof(expected) &&
         !memcmp(model.written, expected, sizeof(expected)));
  assert(model.delay_count == 2 && model.delays[0] == 50000u &&
         model.delays[1] == 250000u);
  assert(!transport.fault);
}

static void failures(void)
{
  uint8_t blob[64];
  size_t size = make_blob(blob);
  struct hci_transport_s transport;
  struct hci_bcm_patch_config_s config =
    {.blob = blob,.size = size,.max_commands = 3,
     .command_timeout_us = 1000,.delay_us = delay,.delay_context = &model};

  reset_model(); memset(&transport, 0, sizeof(transport));
  config.delay_us = NULL;
  assert(hci_bcm_patch_download(&transport, &config) == -EINVAL);
  config.delay_us = delay; config.command_timeout_us = 0;
  assert(hci_bcm_patch_download(&transport, &config) == -EINVAL);
  config.command_timeout_us = 1000001;
  assert(hci_bcm_patch_download(&transport, &config) == -EINVAL);
  assert(model.written_length == 0 && model.delay_count == 0);

  reset_model(); memset(&transport, 0, sizeof(transport));
  assert(!hci_transport_initialize(&transport, &ops));
  config.command_timeout_us = 1000;
  config.size = size - 1;
  assert(hci_bcm_patch_download(&transport, &config) == -EPROTO);
  assert(model.written_length == 0 && model.delay_count == 0);

  reset_model(); memset(&transport, 0, sizeof(transport));
  assert(!hci_transport_initialize(&transport, &ops));
  config.size = size; append_complete(0x2e, 0xfc, 0x0c);
  assert(hci_bcm_patch_download(&transport, &config) == -EIO);
  assert(model.written_length == 4 && model.delay_count == 0 &&
         model.written[1] == 0x2e);

  reset_model(); memset(&transport, 0, sizeof(transport));
  assert(!hci_transport_initialize(&transport, &ops));
  append_complete(0x2e, 0xfc, 0);
  append_complete(0x01, 0xfc, 0);
  append_complete(0x4e, 0xfc, 0x0c);
  assert(hci_bcm_patch_download(&transport, &config) == -EIO);
  assert(model.delay_count == 1 && model.delays[0] == 50000u);
  assert(model.written_length == 15);

  reset_model(); memset(&transport, 0, sizeof(transport));
  assert(!hci_transport_initialize(&transport, &ops));
  append_complete(0x2e, 0xfc, 0);
  const uint8_t status[] = {4, 0x0f, 4, 0, 1, 0x01, 0xfc};
  memcpy(model.input + model.input_length, status, sizeof(status));
  model.input_length += sizeof(status);
  assert(hci_bcm_patch_download(&transport, &config) == -EPROTO);
  assert(!transport.fault);
}

int main(void)
{
  validate();
  download();
  failures();
  puts("BCM patch download tests passed.");
  return 0;
}
