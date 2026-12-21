/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_bcm_bringup.h"

struct model_s
{
  uint8_t input[1024], written[512];
  size_t input_length, input_offset, written_length;
  uint64_t now;
  uint32_t delays[8];
  unsigned int delay_count;
};

static struct model_s model;
static const uint8_t patch[] = {0x01, 0xfc, 0};

static int write(void *context, const uint8_t *bytes, size_t count,
                 unsigned int timeout)
{
  assert(context == &model && timeout > 0);
  assert(model.written_length + count <= sizeof(model.written));
  memcpy(model.written + model.written_length, bytes, count);
  model.written_length += count;
  return 0;
}

static int read_byte(void *context, uint8_t *bytes, size_t count,
                     unsigned int timeout)
{
  assert(context == &model && count == 1 && timeout > 0);
  if (model.input_offset == model.input_length)
    return -ETIMEDOUT;
  *bytes = model.input[model.input_offset++];
  model.now++;
  return 0;
}

static uint64_t now(void *context)
{
  assert(context == &model);
  return model.now;
}

static void delay(void *context, uint32_t micros)
{
  assert(context == &model && model.delay_count < 8);
  model.delays[model.delay_count++] = micros;
}

static const struct hci_transport_ops_s ops =
  {write, read_byte, now, &model};

static void append(const uint8_t *bytes, size_t count)
{
  assert(model.input_length + count <= sizeof(model.input));
  memcpy(model.input + model.input_length, bytes, count);
  model.input_length += count;
}

static void complete(uint16_t opcode, uint8_t status)
{
  uint8_t event[] = {4, 0x0e, 4, 1, (uint8_t)opcode,
                     (uint8_t)(opcode >> 8), status};
  append(event, sizeof(event));
}

static void version(uint16_t subversion, uint16_t revision,
                    uint16_t manufacturer)
{
  uint8_t event[] =
    {4, 0x0e, 12, 1, 1, 0x10, 0,
     9, (uint8_t)revision, (uint8_t)(revision >> 8), 9,
     (uint8_t)manufacturer, (uint8_t)(manufacturer >> 8),
     (uint8_t)subversion, (uint8_t)(subversion >> 8)};
  append(event, sizeof(event));
}

static void reset_model(void)
{
  memset(&model, 0, sizeof(model));
}

static void append_success(uint16_t before, uint16_t after, bool post_model)
{
  complete(0x0c03, 0); version(before, 0x1234, 15);
  complete(0xfc2e, 0); complete(0xfc01, 0);
  complete(0x0c03, 0); version(post_model ? after : before, 0x5678, 15);
  const uint8_t addr[] =
    {4, 0x0e, 10, 1, 9, 0x10, 0, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11};
  append(addr, sizeof(addr));
}

static void normal(uint16_t subversion, enum hci_bcm_model_e expected)
{
  reset_model(); append_success(subversion, subversion, false);
  struct hci_transport_s transport;
  memset(&transport, 0, sizeof(transport));
  assert(!hci_transport_initialize(&transport, &ops));
  struct hci_bcm_bringup_result_s result;
  struct hci_bcm_bringup_config_s config =
    {.patch = patch,.patch_size = sizeof(patch),
     .patch_model = expected,.max_commands = 1,
     .command_timeout_us = 1000,.delay_us = delay,.delay_context = &model};
  assert(!hci_bcm_bringup(&transport, &config, &result));
  assert(result.model == expected && result.before.lmp_subversion == subversion &&
         result.after.hci_revision == 0x5678 &&
         result.bd_addr.bytes[0] == 0x66 && result.patch_commands == 1);
  assert(model.delay_count == 4 && model.delays[0] == 100000u &&
         model.delays[1] == 50000u && model.delays[2] == 250000u &&
         model.delays[3] == 100000u);
  assert(model.written_length == 28);
  assert(!transport.fault);
}

static void failures(void)
{
  struct hci_transport_s transport;
  struct hci_bcm_bringup_result_s result, sentinel;
  struct hci_bcm_bringup_config_s config =
    {.patch = patch,.patch_size = sizeof(patch),
     .patch_model = HCI_BCM_MODEL_4345C0,.max_commands = 1,
     .command_timeout_us = 1000,.delay_us = delay,.delay_context = &model};
  memset(&sentinel, 0xa5, sizeof(sentinel)); result = sentinel;

  reset_model(); memset(&transport, 0, sizeof(transport));
  assert(!hci_transport_initialize(&transport, &ops));
  config.patch_size = sizeof(patch) - 1;
  assert(hci_bcm_bringup(&transport, &config, &result) == -EPROTO);
  assert(model.written_length == 0 && model.delay_count == 0 &&
         !memcmp(&result, &sentinel, sizeof(result)));
  config.patch_size = sizeof(patch);

  reset_model(); memset(&transport, 0, sizeof(transport));
  append_success(0x6119, 0x6119, false);
  assert(!hci_transport_initialize(&transport, &ops));
  config.patch_model = HCI_BCM_MODEL_4345C5;
  assert(hci_bcm_bringup(&transport, &config, &result) == -EACCES);
  assert(model.delay_count == 1 && model.written_length == 8 &&
         !memcmp(&result, &sentinel, sizeof(result)));
  config.patch_model = HCI_BCM_MODEL_4345C0;

  reset_model(); memset(&transport, 0, sizeof(transport));
  complete(0x0c03, 0); version(0x6119, 0, 14);
  assert(!hci_transport_initialize(&transport, &ops));
  assert(hci_bcm_bringup(&transport, &config, &result) == -ENOTSUP);
  assert(model.written_length == 8);

  reset_model(); memset(&transport, 0, sizeof(transport));
  complete(0x0c03, 0); version(0x1234, 0, 15);
  assert(!hci_transport_initialize(&transport, &ops));
  assert(hci_bcm_bringup(&transport, &config, &result) == -ENOTSUP);

  reset_model(); memset(&transport, 0, sizeof(transport));
  append_success(0x6119, 0x6606, true);
  assert(!hci_transport_initialize(&transport, &ops));
  assert(hci_bcm_bringup(&transport, &config, &result) == -EPROTO);
  assert(model.delay_count == 4 && model.written_length == 24);

  reset_model(); memset(&transport, 0, sizeof(transport));
  complete(0x0c03, 0); version(0x6119, 0, 15); complete(0xfc2e, 0x0c);
  assert(!hci_transport_initialize(&transport, &ops));
  assert(hci_bcm_bringup(&transport, &config, &result) == -EIO);
  assert(model.delay_count == 1 && model.written_length == 12);

  reset_model(); memset(&transport, 0, sizeof(transport));
  config.patch_model = HCI_BCM_MODEL_UNKNOWN;
  assert(hci_bcm_bringup(&transport, &config, &result) == -EINVAL);
  config.patch_model = HCI_BCM_MODEL_4345C0; config.delay_us = NULL;
  assert(hci_bcm_bringup(&transport, &config, &result) == -EINVAL);
  assert(!memcmp(&result, &sentinel, sizeof(result)));
}

int main(void)
{
  normal(0x6119, HCI_BCM_MODEL_4345C0);
  normal(0x6606, HCI_BCM_MODEL_4345C5);
  failures();
  puts("BCM bring-up tests passed.");
  return 0;
}
