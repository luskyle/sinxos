/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/bluetooth/hci_transport.h"

struct model_s
{
  const uint8_t *input;
  size_t input_length, input_offset;
  uint8_t output[300];
  size_t output_length;
  uint64_t now, read_tick, write_delay;
  unsigned int reads, writes;
  int fail_read_at, fail_write;
  bool read_timeout;
};

static struct model_s model;

static int mwrite(void *context, const uint8_t *bytes, size_t count,
                  unsigned int timeout_us)
{
  assert(context == &model && bytes != NULL && count != 0 &&
         timeout_us >= 1 && timeout_us <= 1000000);
  model.writes++;
  if (model.fail_write)
    return -EIO;
  assert(count <= sizeof(model.output));
  memcpy(model.output, bytes, count);
  model.output_length = count;
  model.now += model.write_delay;
  return 0;
}

static int mread(void *context, uint8_t *bytes, size_t count,
                 unsigned int timeout_us)
{
  assert(context == &model && bytes != NULL && count == 1 &&
         timeout_us >= 1 && timeout_us <= 1000000);
  model.reads++;
  if ((int)model.reads == model.fail_read_at)
    return -EIO;
  if (model.read_timeout || model.input_offset == model.input_length)
    return -ETIMEDOUT;
  *bytes = model.input[model.input_offset++];
  model.now += model.read_tick;
  return 0;
}

static uint64_t mnow(void *context)
{
  assert(context == &model);
  return model.now;
}

static const struct hci_transport_ops_s ops = {mwrite, mread, mnow, &model};

static void setup(struct hci_transport_s *transport, const uint8_t *input,
                  size_t length)
{
  memset(&model, 0, sizeof(model));
  model.input = input;
  model.input_length = length;
  model.read_tick = 1;
  model.fail_read_at = -1;
  memset(transport, 0, sizeof(*transport));
  assert(!hci_transport_initialize(transport, &ops));
}

struct callback_s
{
  unsigned int calls, acl_calls;
  uint8_t last_event;
  uint16_t acl_handle, acl_length;
  uint8_t acl_pb, acl_first;
  bool fail;
};

static int event_callback(void *argument,
                          const struct hci_h4_event_packet_s *event)
{
  struct callback_s *callback = argument;
  callback->calls++;
  callback->last_event = event->event;
  return callback->fail ? -EIO : 0;
}

static int acl_callback(void *argument,
                        const struct hci_h4_acl_packet_s *packet)
{
  struct callback_s *callback = argument;
  callback->acl_calls++;
  callback->acl_handle = packet->handle;
  callback->acl_pb = packet->pb;
  callback->acl_length = packet->length;
  callback->acl_first = packet->length == 0 ? 0 : packet->payload[0];
  return callback->fail ? -EIO : 0;
}

static void responses(void)
{
  struct hci_transport_s transport;
  struct hci_transport_response_s response;
  const uint8_t complete[] =
    {0x04, 0x0e, 0x06, 0x01, 0x03, 0x0c, 0x00, 0x42, 0x99};
  setup(&transport, complete, sizeof(complete));
  assert(!hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                 1000, NULL, NULL));
  assert(response.complete && response.result.opcode == 0x0c03 &&
         response.result.status == 0 &&
         response.result.num_hci_command_packets == 1 &&
         response.result.return_parameters_length == 2 &&
         response.result.return_parameters[0] == 0x42 &&
         response.result.return_parameters[1] == 0x99);
  assert(model.writes == 1 && model.output_length == 4 &&
         model.output[0] == 1 && model.output[1] == 0x03 &&
         model.output[2] == 0x0c && model.output[3] == 0);

  const uint8_t status[] =
    {0x04, 0x0f, 0x04, 0x00, 0x01, 0x0d, 0x20};
  setup(&transport, status, sizeof(status));
  assert(!hci_transport_exchange(&transport, 0x200d, NULL, 0, &response,
                                 1000, NULL, NULL));
  assert(!response.complete && response.result.status == 0 &&
         response.result.opcode == 0x200d &&
         response.result.num_hci_command_packets == 1 &&
         response.result.return_parameters_length == 0);

  const uint8_t nonzero[] =
    {0x04, 0x0e, 0x04, 0x01, 0x03, 0x0c, 0x0c};
  setup(&transport, nonzero, sizeof(nonzero));
  assert(!hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                 1000, NULL, NULL));
  assert(response.complete && response.result.status == 12 &&
         response.result.return_parameters_length == 0);

  uint8_t parameters[] = {0x11, 0x22, 0x33};
  setup(&transport, NULL, 0);
  const uint8_t ack[] = {0x04, 0x0f, 0x04, 0x00, 0x01, 0x4c, 0xfc};
  model.input = ack;
  model.input_length = sizeof(ack);
  assert(!hci_transport_exchange(&transport, 0xfc4c, parameters,
                                 sizeof(parameters), &response, 1000,
                                 NULL, NULL));
  assert(!response.complete && response.result.status == 0 &&
         model.output_length == 7 && model.output[3] == 3 &&
         model.output[4] == 0x11 && model.output[6] == 0x33);
}

static void asynchronous_and_faults(void)
{
  struct hci_transport_s transport;
  struct hci_transport_response_s response;
  struct callback_s callback;
  const uint8_t mixed[] =
    {0x04, 0x0e, 0x04, 0x01, 0x4c, 0xfc, 0x00,
     0x04, 0x0e, 0x04, 0x01, 0x03, 0x0c, 0x00};
  memset(&callback, 0, sizeof(callback));
  setup(&transport, mixed, sizeof(mixed));
  assert(!hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                 1000, event_callback, &callback));
  assert(callback.calls == 1 && callback.last_event == 0x0e &&
         response.result.opcode == 0x0c03 && response.result.status == 0);

  const uint8_t wrong[] =
    {0x04, 0x0e, 0x04, 0x01, 0x4c, 0xfc, 0x00};
  setup(&transport, wrong, sizeof(wrong));
  assert(hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                1000, NULL, NULL) == -EPROTO &&
         transport.fault);
  assert(hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                1000, NULL, NULL) == -EUCLEAN);
  assert(hci_transport_uninitialize(&transport) == -EUCLEAN);
  assert(!hci_transport_clear_fault(&transport));

  memset(&callback, 0, sizeof(callback)); callback.fail = true;
  setup(&transport, mixed, sizeof(mixed));
  assert(hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                1000, event_callback, &callback) == -EIO &&
         transport.fault);

  const uint8_t partial[] = {0x04, 0x0e};
  setup(&transport, partial, sizeof(partial));
  assert(hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                1000, NULL, NULL) == -ETIMEDOUT &&
         transport.fault);
  assert(!hci_transport_clear_fault(&transport));

  const uint8_t complete[] = {0x04, 0x0e, 0x04, 1, 3, 12, 0};
  model.input = complete; model.input_length = sizeof(complete);
  model.input_offset = 0; model.reads = 0;
  assert(!hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                 1000, NULL, NULL));

  setup(&transport, complete, sizeof(complete));
  model.fail_write = 1;
  assert(hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                1000, NULL, NULL) == -EIO && transport.fault);
  setup(&transport, complete, sizeof(complete));
  model.fail_read_at = 1;
  assert(hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                1000, NULL, NULL) == -EIO && transport.fault);

  setup(&transport, complete, sizeof(complete));
  model.read_tick = 1000;
  assert(hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                1000, NULL, NULL) == -ETIMEDOUT &&
         transport.fault);

  setup(&transport, complete, sizeof(complete));
  model.write_delay = 1000;
  assert(hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                1000, NULL, NULL) == -ETIMEDOUT &&
         transport.fault && model.reads == 0);

  setup(&transport, complete, sizeof(complete));
  model.read_tick = 100;
  assert(hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                700, NULL, NULL) == -ETIMEDOUT &&
         transport.fault && model.reads == 7);

  const uint8_t bad_indicator[] =
    {0x02, 0x0e, 0x04, 0x01, 0x03, 0x0c, 0x00};
  setup(&transport, bad_indicator, sizeof(bad_indicator));
  assert(hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                1000, NULL, NULL) == -EPROTO && transport.fault);
}

static void validation(void)
{
  struct hci_transport_s transport;
  struct hci_transport_response_s response;
  uint8_t params[256] = {0};
  memset(&model, 0, sizeof(model));
  memset(&transport, 0, sizeof(transport));
  assert(hci_transport_initialize(NULL, &ops) == -EINVAL);
  assert(hci_transport_initialize(&transport, NULL) == -EINVAL);
  assert(hci_transport_initialize(&transport, &ops) == 0);
  assert(hci_transport_initialize(&transport, &ops) == -EINVAL);
  assert(hci_transport_exchange(NULL, 0, NULL, 0, &response, 100, NULL,
                                NULL) == -ENODEV);
  assert(hci_transport_exchange(&transport, 0, NULL, 0, NULL, 100, NULL,
                                NULL) == -EINVAL);
  assert(hci_transport_exchange(&transport, 0, NULL, 0, &response, 0, NULL,
                                NULL) == -EINVAL);
  assert(hci_transport_exchange(&transport, 0, NULL, 0, &response, 1000001,
                                NULL, NULL) == -EINVAL);
  assert(hci_transport_exchange(&transport, 0, params, 256, &response, 100,
                                NULL, NULL) == -EINVAL);
  assert(model.writes == 0);
  assert(!hci_transport_uninitialize(&transport));
  assert(hci_transport_clear_fault(NULL) == -ENODEV);
  assert(hci_transport_uninitialize(&transport) == -ENODEV);
}

static void acl_writes(void)
{
  struct hci_transport_s transport;
  const uint8_t payload[] = {0xaa, 0xbb, 0xcc};
  setup(&transport, NULL, 0);
  assert(!hci_transport_send_acl(&transport, 0x234, 2, 0, payload,
                                sizeof(payload), 1000));
  assert(model.writes == 1 && model.reads == 0 && model.output_length == 8 &&
         model.output[0] == 0x02 && model.output[1] == 0x34 &&
         model.output[2] == 0x22 && model.output[3] == 3 &&
         model.output[4] == 0 && model.output[5] == 0xaa &&
         model.output[7] == 0xcc);

  const uint8_t sentinel[] = {0x5a, 0x5a, 0x5a, 0x5a, 0x5a};
  memcpy(model.output, sentinel, sizeof(sentinel));
  assert(hci_transport_send_acl(NULL, 1, 0, 0, payload, 1, 100) == -ENODEV);
  assert(hci_transport_send_acl(&transport, 0x1000, 0, 0, payload, 1,
                                100) == -EINVAL);
  assert(hci_transport_send_acl(&transport, 1, 4, 0, payload, 1,
                                100) == -EINVAL);
  assert(hci_transport_send_acl(&transport, 1, 0, 4, payload, 1,
                                100) == -EINVAL);
  assert(hci_transport_send_acl(&transport, 1, 0, 0, payload,
                                HCI_H4_ACL_MAX_PAYLOAD + 1u, 100) == -EINVAL);
  assert(hci_transport_send_acl(&transport, 1, 0, 0, NULL, 1, 100) ==
         -EINVAL);
  assert(hci_transport_send_acl(&transport, 1, 0, 0, payload, 1, 0) ==
         -EINVAL);
  assert(hci_transport_send_acl(&transport, 1, 0, 0, payload, 1, 1000001) ==
         -EINVAL);
  assert(model.writes == 1 && !transport.fault &&
         !memcmp(model.output, sentinel, sizeof(sentinel)));

  setup(&transport, NULL, 0);
  model.fail_write = 1;
  assert(hci_transport_send_acl(&transport, 1, 3, 0, payload, 1, 100) ==
         -EIO && transport.fault);
  assert(hci_transport_send_acl(&transport, 1, 3, 0, payload, 1, 100) ==
         -EUCLEAN && model.writes == 1);
}

static void multiplex_and_poll(void)
{
  const uint8_t acl[] = {0x02, 0x34, 0x22, 2, 0, 0xaa, 0xbb};
  const uint8_t reset[] =
    {0x04, 0x0e, 0x04, 0x01, 0x03, 0x0c, 0x00};
  const uint8_t mixed[] =
    {0x02, 0x34, 0x22, 2, 0, 0xaa, 0xbb,
     0x04, 0x0e, 0x04, 0x01, 0x03, 0x0c, 0x00};
  struct hci_transport_s transport;
  struct hci_transport_response_s response;
  struct callback_s callback;
  bool received = true;

  memset(&callback, 0, sizeof(callback));
  setup(&transport, mixed, sizeof(mixed));
  assert(!hci_transport_exchange_mux(&transport, 0x0c03, NULL, 0,
                                     &response, 1000, event_callback,
                                     &callback, acl_callback, &callback));
  assert(callback.calls == 0 && callback.acl_calls == 1 &&
         callback.acl_handle == 0x0234 && callback.acl_pb == 2 &&
         callback.acl_length == 2 && callback.acl_first == 0xaa &&
         response.result.opcode == 0x0c03);

  setup(&transport, mixed, sizeof(mixed));
  assert(hci_transport_exchange(&transport, 0x0c03, NULL, 0, &response,
                                1000, NULL, NULL) == -EPROTO &&
         transport.fault);

  const uint8_t packets[] =
    {0x04, 0x13, 0x01, 0x01,
     0x02, 0x34, 0x22, 2, 0, 0xaa, 0xbb};
  memset(&callback, 0, sizeof(callback));
  setup(&transport, packets, sizeof(packets));
  assert(!hci_transport_poll(&transport, 1000, event_callback, &callback,
                             acl_callback, &callback, &received));
  assert(received && callback.calls == 1 && callback.last_event == 0x13 &&
         callback.acl_calls == 0 && !transport.fault);
  assert(!hci_transport_poll(&transport, 1000, event_callback, &callback,
                             acl_callback, &callback, &received));
  assert(received && callback.calls == 1 && callback.acl_calls == 1 &&
         callback.acl_handle == 0x0234 && callback.acl_first == 0xaa);

  setup(&transport, NULL, 0);
  received = true;
  assert(hci_transport_poll(&transport, 100, event_callback, &callback,
                            acl_callback, &callback, &received) ==
         -ETIMEDOUT && !received && !transport.fault);
  model.input = acl; model.input_length = sizeof(acl); model.input_offset = 0;
  assert(!hci_transport_poll(&transport, 100, event_callback, &callback,
                             acl_callback, &callback, &received));

  const uint8_t partial[] = {0x02, 0x34};
  setup(&transport, partial, sizeof(partial));
  received = true;
  assert(hci_transport_poll(&transport, 100, event_callback, &callback,
                            acl_callback, &callback, &received) ==
         -ETIMEDOUT && !received && transport.fault);
  assert(hci_transport_poll(&transport, 100, event_callback, &callback,
                            acl_callback, &callback, &received) == -EUCLEAN);
  assert(!hci_transport_clear_fault(&transport));

  memset(&callback, 0, sizeof(callback)); callback.fail = true;
  setup(&transport, acl, sizeof(acl));
  assert(hci_transport_poll(&transport, 100, event_callback, &callback,
                            acl_callback, &callback, &received) == -EIO &&
         transport.fault);

  setup(&transport, acl, sizeof(acl));
  assert(hci_transport_poll(&transport, 100, event_callback, &callback,
                             NULL, NULL, &received) == -EPROTO &&
         transport.fault);

  setup(&transport, reset, sizeof(reset));
  assert(hci_transport_poll(&transport, 100, NULL, NULL, acl_callback,
                            &callback, &received) == -EPROTO &&
         transport.fault);

  const uint8_t bad[] = {0x01, 0, 0};
  setup(&transport, bad, sizeof(bad));
  assert(hci_transport_poll(&transport, 100, event_callback, &callback,
                            acl_callback, &callback, &received) == -EPROTO &&
         transport.fault);

  setup(&transport, reset, sizeof(reset));
  model.read_tick = 100;
  assert(hci_transport_poll(&transport, 700, event_callback, &callback,
                            acl_callback, &callback, &received) ==
         -ETIMEDOUT && transport.fault);

  memset(&model, 0, sizeof(model));
  memset(&transport, 0, sizeof(transport));
  assert(!hci_transport_initialize(&transport, &ops));
  assert(hci_transport_poll(NULL, 1, event_callback, &callback,
                            NULL, NULL, &received) == -ENODEV);
  assert(hci_transport_poll(&transport, 0, event_callback, &callback,
                            NULL, NULL, &received) == -EINVAL);
  assert(hci_transport_poll(&transport, 1000001, event_callback, &callback,
                            NULL, NULL, &received) == -EINVAL);
  assert(hci_transport_poll(&transport, 100, NULL, NULL, NULL, NULL,
                            &received) == -EINVAL);
  assert(hci_transport_poll(&transport, 100, event_callback, &callback,
                            NULL, NULL, NULL) == -EINVAL);
}

int main(void)
{
  responses();
  asynchronous_and_faults();
  validation();
  acl_writes();
  multiplex_and_poll();
  puts("HCI transport tests passed.");
  return 0;
}
