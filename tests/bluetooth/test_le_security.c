/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_controller.h"

struct model_s
{
  uint8_t input[512];
  uint8_t output[128];
  size_t input_length;
  size_t input_offset;
  size_t output_length;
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

static void setup(struct hci_transport_s *transport,
                  const uint8_t *input, size_t length)
{
  memset(&model, 0, sizeof(model));
  assert(length <= sizeof(model.input));
  memcpy(model.input, input, length);
  model.input_length = length;
  memset(transport, 0, sizeof(*transport));
  assert(!hci_transport_initialize(transport, &ops));
}

static size_t append(uint8_t *output, size_t offset,
                     const uint8_t *bytes, size_t length)
{
  memcpy(output + offset, bytes, length);
  return offset + length;
}

static size_t command_complete(uint8_t *output, size_t offset,
                               uint16_t opcode, uint8_t status,
                               const uint8_t *parameters, size_t length)
{
  assert(offset + 9 + length <= sizeof(model.input));
  uint8_t event_length = (uint8_t)(4u + length);
  output[offset++] = 4;
  output[offset++] = 0x0e;
  output[offset++] = event_length;
  output[offset++] = 1;
  output[offset++] = (uint8_t)opcode;
  output[offset++] = (uint8_t)(opcode >> 8);
  output[offset++] = status;
  if (length != 0)
    {
      memcpy(output + offset, parameters, length);
      offset += length;
    }
  return offset;
}

static size_t command_status(uint8_t *output, size_t offset, uint16_t opcode,
                             uint8_t status)
{
  const uint8_t status_event[] =
    {4, 0x0f, 4, status, 1, (uint8_t)opcode, (uint8_t)(opcode >> 8)};
  return append(output, offset, status_event, sizeof(status_event));
}

static void successful_wire_sequences(void)
{
  uint8_t input[512];
  size_t length = 0;
  const uint8_t encrypted[16] =
    {0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
     0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f};
  const uint8_t random[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  length = command_complete(input, length, HCI_OP_LE_ENCRYPT, 0, encrypted,
                            sizeof(encrypted));
  length = command_complete(input, length, HCI_OP_LE_RAND, 0, random,
                            sizeof(random));
  const uint8_t handle[] = {0x45, 0x03};
  length = command_complete(input, length, HCI_OP_LE_LTK_REQUEST_REPLY, 0,
                            handle, sizeof(handle));
  length = command_complete(input, length,
                            HCI_OP_LE_LTK_REQUEST_NEGATIVE_REPLY, 0,
                            handle, sizeof(handle));
  length = command_status(input, length, HCI_OP_LE_START_ENCRYPTION, 0);
  length = command_status(input, length, HCI_OP_LE_GENERATE_DHKEY, 0);

  struct hci_transport_s transport;
  setup(&transport, input, length);
  uint8_t key[16];
  uint8_t plaintext[16];
  for (unsigned int i = 0; i < 16; i++)
    {
      key[i] = (uint8_t)(0xa0 + i);
      plaintext[i] = (uint8_t)(0x20 + i);
    }
  uint8_t output[16];
  assert(!hci_controller_le_encrypt(&transport, key, plaintext, output,
                                    1000, NULL, NULL));
  assert(!memcmp(output, encrypted, sizeof(output)));
  assert(model.output_length == 36 && model.output[0] == 1 &&
         model.output[1] == 0x17 && model.output[2] == 0x20 &&
         model.output[3] == 32 && !memcmp(model.output + 4, key, 16) &&
         !memcmp(model.output + 20, plaintext, 16));

  uint8_t random_out[8];
  assert(!hci_controller_le_rand(&transport, random_out, 1000, NULL, NULL));
  assert(!memcmp(random_out, random, sizeof(random)));
  assert(model.output_length == 4 && model.output[0] == 1 &&
         model.output[1] == 0x18 && model.output[2] == 0x20 &&
         model.output[3] == 0);

  uint8_t ltk[16];
  for (unsigned int i = 0; i < 16; i++) ltk[i] = (uint8_t)(0x40 + i);
  assert(!hci_controller_le_ltk_request_reply(
           &transport, 0x345, ltk, 1000, NULL, NULL));
  assert(model.output_length == 22 && model.output[3] == 18 &&
         model.output[4] == 0x45 && model.output[5] == 0x03 &&
         !memcmp(model.output + 6, ltk, 16));
  assert(!hci_controller_le_ltk_request_negative_reply(
           &transport, 0x345, 1000, NULL, NULL));
  assert(model.output_length == 6 && model.output[1] == 0x1b &&
         model.output[3] == 2 && model.output[4] == 0x45 &&
         model.output[5] == 0x03);

  assert(!hci_controller_le_start_encryption(
           &transport, 0x345, random, 0x1234, ltk, 1000, NULL, NULL));
  assert(model.output_length == 32 && model.output[1] == 0x19 &&
         model.output[2] == 0x20 && model.output[3] == 28 &&
         !memcmp(model.output + 4, handle, 2) &&
         !memcmp(model.output + 6, random, 8) &&
         model.output[14] == 0x34 && model.output[15] == 0x12 &&
         !memcmp(model.output + 16, ltk, 16));

  uint8_t public_key[64];
  for (unsigned int i = 0; i < sizeof(public_key); i++)
    {
      public_key[i] = (uint8_t)(i + 1);
    }
  assert(!hci_controller_le_generate_dhkey(
           &transport, public_key, 1000, NULL, NULL));
  assert(model.output_length == 68 && model.output[1] == 0x26 &&
         model.output[2] == 0x20 && model.output[3] == 64 &&
         !memcmp(model.output + 4, public_key, 64));
  assert(model.writes == 6);
}

static void command_failures_and_atomic_outputs(void)
{
  const uint8_t encrypted[16] = {0};
  const uint8_t random[8] = {0};
  const uint8_t handle[2] = {0x45, 0x03};
  uint8_t input[128];
  size_t length = command_complete(input, 0, HCI_OP_LE_ENCRYPT, 7,
                                   encrypted, sizeof(encrypted));
  struct hci_transport_s transport;
  setup(&transport, input, length);
  uint8_t key[16] = {1};
  uint8_t plaintext[16] = {2};
  uint8_t output[16];
  memset(output, 0xa5, sizeof(output));
  assert(hci_controller_le_encrypt(&transport, key, plaintext, output, 1000,
                                   NULL, NULL) == -EIO && output[0] == 0xa5);

  length = command_complete(input, 0, HCI_OP_LE_ENCRYPT, 0, encrypted, 15);
  setup(&transport, input, length);
  assert(hci_controller_le_encrypt(&transport, key, plaintext, output, 1000,
                                   NULL, NULL) == -EPROTO && output[0] == 0xa5);
  assert(hci_controller_le_encrypt(NULL, key, plaintext, output, 1000, NULL,
                                   NULL) == -ENODEV);
  assert(hci_controller_le_encrypt(&transport, NULL, plaintext, output, 1000,
                                   NULL, NULL) == -EINVAL);

  length = command_complete(input, 0, HCI_OP_LE_RAND, 0, random, 7);
  setup(&transport, input, length);
  memset(output, 0x5a, 8);
  assert(hci_controller_le_rand(&transport, output, 1000, NULL, NULL) ==
         -EPROTO && output[0] == 0x5a);
  assert(hci_controller_le_rand(&transport, NULL, 1000, NULL, NULL) ==
         -EINVAL);

  length = command_complete(input, 0, HCI_OP_LE_LTK_REQUEST_REPLY, 0,
                            (const uint8_t[]){0x46, 0x03}, 2);
  setup(&transport, input, length);
  uint8_t ltk[16] = {3};
  assert(hci_controller_le_ltk_request_reply(&transport, 0x345, ltk, 1000,
                                             NULL, NULL) == -EPROTO);
  const uint8_t long_handle[] = {0x45, 0x03, 0x99};
  length = command_complete(input, 0, HCI_OP_LE_LTK_REQUEST_REPLY, 0,
                            long_handle, sizeof(long_handle));
  setup(&transport, input, length);
  assert(hci_controller_le_ltk_request_reply(&transport, 0x345, ltk, 1000,
                                             NULL, NULL) == -EPROTO);
  length = command_complete(input, 0, HCI_OP_LE_LTK_REQUEST_NEGATIVE_REPLY,
                            0, handle, 1);
  setup(&transport, input, length);
  assert(hci_controller_le_ltk_request_negative_reply(
           &transport, 0x345, 1000, NULL, NULL) == -EPROTO);
  assert(hci_controller_le_ltk_request_reply(&transport, 0x1000, ltk, 1000,
                                             NULL, NULL) == -EINVAL);
  assert(hci_controller_le_ltk_request_negative_reply(
           &transport, 0x1000, 1000, NULL, NULL) == -EINVAL);

  const uint8_t complete_start[] = {4, 0x0e, 4, 1, 0x19, 0x20, 0};
  setup(&transport, complete_start, sizeof(complete_start));
  const uint8_t random_in[8] = {4};
  assert(hci_controller_le_start_encryption(
           &transport, 1, random_in, 1, ltk, 1000, NULL, NULL) == -EPROTO);
  length = command_status(input, 0, HCI_OP_LE_START_ENCRYPTION, 0x0c);
  setup(&transport, input, length);
  assert(hci_controller_le_start_encryption(
           &transport, 1, NULL, 0, ltk, 1000, NULL, NULL) == -EINVAL);
  assert(hci_controller_le_start_encryption(
           &transport, 1, random_in, 0, ltk, 1000, NULL, NULL) == -EIO);
  assert(hci_controller_le_start_encryption(
           &transport, 0x1000, random_in, 0, ltk, 1000, NULL, NULL) ==
         -EINVAL);

  const uint8_t complete_dhkey[] = {4, 0x0e, 4, 1, 0x26, 0x20, 0};
  setup(&transport, complete_dhkey, sizeof(complete_dhkey));
  uint8_t peer[64] = {5};
  assert(hci_controller_le_generate_dhkey(&transport, peer, 1000, NULL,
                                          NULL) == -EPROTO);
  length = command_status(input, 0, HCI_OP_LE_GENERATE_DHKEY, 0x12);
  setup(&transport, input, length);
  assert(hci_controller_le_generate_dhkey(&transport, peer, 1000, NULL,
                                          NULL) == -EIO);
  assert(hci_controller_le_generate_dhkey(&transport, NULL, 1000, NULL,
                                          NULL) == -EINVAL);
}

int main(void)
{
  successful_wire_sequences();
  command_failures_and_atomic_outputs();
  puts("LE security command tests passed.");
  return 0;
}
