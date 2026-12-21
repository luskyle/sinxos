/****************************************************************************
 * drivers/bluetooth/gatt_worker.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "gatt_worker.h"

static bool valid(const struct hci_gatt_worker_s *worker)
{
  return worker != NULL && worker->identity == worker &&
         worker->client != NULL && worker->client->identity == worker->client &&
         worker->client->tx != NULL &&
         worker->client->tx->identity == worker->client->tx &&
         worker->client->tx->transport != NULL &&
         worker->client->tx->transport->identity ==
           worker->client->tx->transport;
}

static bool healthy(const struct hci_gatt_worker_s *worker)
{
  return valid(worker) && !worker->fault &&
         worker->client->state != HCI_GATT_CLIENT_FAULT &&
         !worker->client->tx->fault &&
         !worker->client->tx->transport->fault;
}

static int enqueue_ready(const struct hci_gatt_worker_s *worker)
{
  if (!valid(worker))
    {
      return -ENODEV;
    }
  if (!healthy(worker))
    {
      return -EUCLEAN;
    }
  return worker->count >= HCI_GATT_WORKER_QUEUE_DEPTH ? -ENOSPC : 0;
}

static struct hci_gatt_worker_operation_s *
new_operation(struct hci_gatt_worker_s *worker, uint8_t operation,
              uint32_t *sequence)
{
  uint32_t next = worker->next_sequence + 1u;
  if (next == 0)
    {
      next = 1;
    }
  worker->next_sequence = next;
  struct hci_gatt_worker_operation_s *queued =
    &worker->operations[worker->tail];
  memset(queued, 0, sizeof(*queued));
  queued->sequence = next;
  queued->operation = operation;
  worker->tail = (uint8_t)((worker->tail + 1u) %
                           HCI_GATT_WORKER_QUEUE_DEPTH);
  worker->count++;
  if (sequence != NULL)
    {
      *sequence = next;
    }
  return queued;
}

int hci_gatt_worker_initialize(
  struct hci_gatt_worker_s *worker, struct hci_gatt_client_s *client,
  hci_gatt_worker_notification_fn notification_callback,
  void *notification_argument)
{
  if (worker == NULL || client == NULL || worker->identity != NULL ||
      client->identity != client || client->tx == NULL ||
      client->tx->identity != client->tx ||
      client->tx->transport == NULL ||
      client->tx->transport->identity != client->tx->transport)
    {
      return -EINVAL;
    }
  if (client->state == HCI_GATT_CLIENT_FAULT || client->tx->fault ||
      client->tx->transport->fault)
    {
      return -EUCLEAN;
    }
  if (client->state != HCI_GATT_CLIENT_IDLE || client->long_read_active ||
      client->long_write_active || client->notification_valid)
    {
      return -EBUSY;
    }
  memset(worker, 0, sizeof(*worker));
  worker->client = client;
  worker->notification_callback = notification_callback;
  worker->notification_argument = notification_argument;
  worker->identity = worker;
  return 0;
}

int hci_gatt_worker_enqueue_exchange_mtu(
  struct hci_gatt_worker_s *worker, uint32_t *sequence)
{
  int ret = enqueue_ready(worker);
  if (ret < 0)
    {
      return ret;
    }
  new_operation(worker, HCI_GATT_WORKER_EXCHANGE_MTU, sequence);
  return 0;
}

static int enqueue_range(struct hci_gatt_worker_s *worker,
                         uint8_t operation, uint16_t start_handle,
                         uint16_t end_handle, uint32_t *sequence)
{
  int ret = enqueue_ready(worker);
  if (ret < 0)
    {
      return ret;
    }
  if (start_handle == 0 || start_handle > end_handle)
    {
      return -EINVAL;
    }
  struct hci_gatt_worker_operation_s *queued =
    new_operation(worker, operation, sequence);
  queued->start_handle = start_handle;
  queued->end_handle = end_handle;
  return 0;
}

int hci_gatt_worker_enqueue_discover_services(
  struct hci_gatt_worker_s *worker, uint16_t start_handle,
  uint16_t end_handle, uint32_t *sequence)
{
  return enqueue_range(worker, HCI_GATT_WORKER_DISCOVER_SERVICES,
                       start_handle, end_handle, sequence);
}

int hci_gatt_worker_enqueue_discover_characteristics(
  struct hci_gatt_worker_s *worker, uint16_t start_handle,
  uint16_t end_handle, uint32_t *sequence)
{
  return enqueue_range(worker, HCI_GATT_WORKER_DISCOVER_CHARACTERISTICS,
                       start_handle, end_handle, sequence);
}

int hci_gatt_worker_enqueue_discover_descriptors(
  struct hci_gatt_worker_s *worker, uint16_t start_handle,
  uint16_t end_handle, uint32_t *sequence)
{
  return enqueue_range(worker, HCI_GATT_WORKER_DISCOVER_DESCRIPTORS,
                       start_handle, end_handle, sequence);
}

int hci_gatt_worker_enqueue_read_attribute(
  struct hci_gatt_worker_s *worker, uint16_t handle, uint32_t *sequence)
{
  int ret = enqueue_ready(worker);
  if (ret < 0)
    {
      return ret;
    }
  if (handle == 0)
    {
      return -EINVAL;
    }
  struct hci_gatt_worker_operation_s *queued =
    new_operation(worker, HCI_GATT_WORKER_READ_ATTRIBUTE, sequence);
  queued->handle = handle;
  return 0;
}

int hci_gatt_worker_enqueue_read_blob(
  struct hci_gatt_worker_s *worker, uint16_t handle, uint16_t offset,
  uint32_t *sequence)
{
  int ret = enqueue_ready(worker);
  if (ret < 0)
    {
      return ret;
    }
  if (handle == 0)
    {
      return -EINVAL;
    }
  struct hci_gatt_worker_operation_s *queued =
    new_operation(worker, HCI_GATT_WORKER_READ_BLOB, sequence);
  queued->handle = handle;
  queued->offset = offset;
  return 0;
}

static int enqueue_value(struct hci_gatt_worker_s *worker,
                         uint8_t operation, uint16_t handle,
                         const uint8_t *value, size_t value_length,
                         bool allow_empty, size_t maximum,
                         uint32_t *sequence)
{
  int ret = enqueue_ready(worker);
  if (ret < 0)
    {
      return ret;
    }
  if (handle == 0 || (!allow_empty && value_length == 0) ||
      (value_length != 0 && value == NULL))
    {
      return -EINVAL;
    }
  if (value_length > maximum)
    {
      return -ENOSPC;
    }
  struct hci_gatt_worker_operation_s *queued =
    new_operation(worker, operation, sequence);
  queued->handle = handle;
  queued->value_length = (uint16_t)value_length;
  if (value_length != 0)
    {
      memcpy(queued->value, value, value_length);
    }
  return 0;
}

int hci_gatt_worker_enqueue_write_attribute(
  struct hci_gatt_worker_s *worker, uint16_t handle, const uint8_t *value,
  size_t value_length, uint32_t *sequence)
{
  return enqueue_value(worker, HCI_GATT_WORKER_WRITE_ATTRIBUTE, handle,
                       value, value_length, true, HCI_GATT_MAX_VALUE,
                       sequence);
}

int hci_gatt_worker_enqueue_subscribe(
  struct hci_gatt_worker_s *worker, uint16_t descriptor_handle,
  bool notifications, bool indications, uint32_t *sequence)
{
  int ret = enqueue_ready(worker);
  if (ret < 0)
    {
      return ret;
    }
  if (descriptor_handle == 0)
    {
      return -EINVAL;
    }
  struct hci_gatt_worker_operation_s *queued =
    new_operation(worker, HCI_GATT_WORKER_SUBSCRIBE, sequence);
  queued->handle = descriptor_handle;
  queued->flags = (uint8_t)((notifications ? 1u : 0u) |
                            (indications ? 2u : 0u));
  return 0;
}

int hci_gatt_worker_enqueue_read_long(
  struct hci_gatt_worker_s *worker, uint16_t handle, uint32_t *sequence)
{
  int ret = enqueue_ready(worker);
  if (ret < 0)
    {
      return ret;
    }
  if (handle == 0)
    {
      return -EINVAL;
    }
  struct hci_gatt_worker_operation_s *queued =
    new_operation(worker, HCI_GATT_WORKER_READ_LONG, sequence);
  queued->handle = handle;
  return 0;
}

int hci_gatt_worker_enqueue_write_long(
  struct hci_gatt_worker_s *worker, uint16_t handle, const uint8_t *value,
  size_t value_length, uint32_t *sequence)
{
  return enqueue_value(worker, HCI_GATT_WORKER_WRITE_LONG, handle, value,
                       value_length, false, HCI_GATT_MAX_VALUE, sequence);
}

static int start_operation(struct hci_gatt_worker_s *worker,
                           const struct hci_gatt_worker_operation_s *operation)
{
  switch (operation->operation)
    {
      case HCI_GATT_WORKER_EXCHANGE_MTU:
        return hci_gatt_client_exchange_mtu(worker->client);
      case HCI_GATT_WORKER_DISCOVER_SERVICES:
        return hci_gatt_client_discover_primary_services(
          worker->client, operation->start_handle, operation->end_handle);
      case HCI_GATT_WORKER_DISCOVER_CHARACTERISTICS:
        return hci_gatt_client_discover_characteristics(
          worker->client, operation->start_handle, operation->end_handle);
      case HCI_GATT_WORKER_DISCOVER_DESCRIPTORS:
        return hci_gatt_client_discover_descriptors(
          worker->client, operation->start_handle, operation->end_handle);
      case HCI_GATT_WORKER_READ_ATTRIBUTE:
        return hci_gatt_client_read_attribute(worker->client,
                                              operation->handle);
      case HCI_GATT_WORKER_READ_BLOB:
        return hci_gatt_client_read_blob(worker->client, operation->handle,
                                         operation->offset);
      case HCI_GATT_WORKER_WRITE_ATTRIBUTE:
        return hci_gatt_client_write_attribute(
          worker->client, operation->handle, operation->value,
          operation->value_length);
      case HCI_GATT_WORKER_SUBSCRIBE:
        return hci_gatt_client_subscribe(
          worker->client, operation->handle,
          (operation->flags & 1u) != 0, (operation->flags & 2u) != 0);
      case HCI_GATT_WORKER_READ_LONG:
        return hci_gatt_client_read_long_start(worker->client,
                                               operation->handle);
      case HCI_GATT_WORKER_WRITE_LONG:
        return hci_gatt_client_write_long_start(
          worker->client, operation->handle, operation->value,
          operation->value_length);
      default:
        return -EINVAL;
    }
}

static int finish_operation(
  struct hci_gatt_worker_s *worker, int status,
  hci_gatt_worker_completion_fn callback, void *argument)
{
  struct hci_gatt_worker_operation_s *operation =
    &worker->operations[worker->head];
  struct hci_gatt_worker_completion_s completion =
  {
    operation->sequence,
    status,
    operation->operation,
    status < 0 ? HCI_GATT_CLIENT_NONE : worker->client->result,
    status < 0 ? 0 : worker->client->error_code,
    worker->client
  };
  worker->started = false;
  worker->head = (uint8_t)((worker->head + 1u) %
                           HCI_GATT_WORKER_QUEUE_DEPTH);
  worker->count--;
  memset(operation, 0, sizeof(*operation));
  int ret = callback == NULL ? 0 : callback(argument, &completion);
  if (ret > 0)
    {
      ret = -EIO;
    }
  return ret < 0 ? ret : 1;
}

static int unexpected_result(struct hci_gatt_worker_s *worker)
{
  worker->fault = true;
  return -EPROTO;
}

static int handle_result(struct hci_gatt_worker_s *worker,
                         hci_gatt_worker_completion_fn callback,
                         void *argument)
{
  const struct hci_gatt_worker_operation_s *operation =
    &worker->operations[worker->head];
  uint8_t result = worker->client->result;
  if (result == HCI_GATT_CLIENT_ERROR_RESPONSE)
    {
      return finish_operation(worker, 0, callback, argument);
    }
  switch (operation->operation)
    {
      case HCI_GATT_WORKER_EXCHANGE_MTU:
        return result == HCI_GATT_CLIENT_MTU_COMPLETE ?
          finish_operation(worker, 0, callback, argument) :
          unexpected_result(worker);
      case HCI_GATT_WORKER_DISCOVER_SERVICES:
        return result == HCI_GATT_CLIENT_SERVICES_COMPLETE ?
          finish_operation(worker, 0, callback, argument) :
          unexpected_result(worker);
      case HCI_GATT_WORKER_DISCOVER_CHARACTERISTICS:
        return result == HCI_GATT_CLIENT_CHARACTERISTICS_COMPLETE ?
          finish_operation(worker, 0, callback, argument) :
          unexpected_result(worker);
      case HCI_GATT_WORKER_DISCOVER_DESCRIPTORS:
        return result == HCI_GATT_CLIENT_DESCRIPTORS_COMPLETE ?
          finish_operation(worker, 0, callback, argument) :
          unexpected_result(worker);
      case HCI_GATT_WORKER_READ_ATTRIBUTE:
        return result == HCI_GATT_CLIENT_READ_COMPLETE ?
          finish_operation(worker, 0, callback, argument) :
          unexpected_result(worker);
      case HCI_GATT_WORKER_READ_BLOB:
        return result == HCI_GATT_CLIENT_READ_BLOB_COMPLETE ?
          finish_operation(worker, 0, callback, argument) :
          unexpected_result(worker);
      case HCI_GATT_WORKER_WRITE_ATTRIBUTE:
        return result == HCI_GATT_CLIENT_WRITE_COMPLETE ?
          finish_operation(worker, 0, callback, argument) :
          unexpected_result(worker);
      case HCI_GATT_WORKER_SUBSCRIBE:
        return result == HCI_GATT_CLIENT_WRITE_COMPLETE ?
          finish_operation(worker, 0, callback, argument) :
          unexpected_result(worker);
      case HCI_GATT_WORKER_READ_LONG:
        if (result == HCI_GATT_CLIENT_LONG_READ_CONTINUE)
          {
            int ret = hci_gatt_client_read_long_continue(worker->client);
            return ret < 0 ? finish_operation(worker, ret, callback, argument) :
              ret == 0 ? 1 : unexpected_result(worker);
          }
        return result == HCI_GATT_CLIENT_LONG_READ_COMPLETE ?
          finish_operation(worker, 0, callback, argument) :
          unexpected_result(worker);
      case HCI_GATT_WORKER_WRITE_LONG:
        if (result == HCI_GATT_CLIENT_LONG_WRITE_CONTINUE ||
            result == HCI_GATT_CLIENT_LONG_WRITE_READY_EXECUTE)
          {
            int ret = hci_gatt_client_write_long_continue(worker->client);
            return ret < 0 ? finish_operation(worker, ret, callback, argument) :
              ret == 0 ? 1 : unexpected_result(worker);
          }
        return result == HCI_GATT_CLIENT_LONG_WRITE_COMPLETE ?
          finish_operation(worker, 0, callback, argument) :
          unexpected_result(worker);
      default:
        return unexpected_result(worker);
    }
}

static int accept_notification(struct hci_gatt_worker_s *worker,
                               bool *progress)
{
  if (!worker->client->notification_valid || worker->confirmation_due)
    {
      return 0;
    }
  if (worker->notification_callback == NULL)
    {
      return -ENOMSG;
    }
  int ret = worker->notification_callback(
    worker->notification_argument, &worker->client->notification);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  if (worker->client->notification.indication)
    {
      worker->confirmation_due = true;
    }
  else
    {
      ret = hci_gatt_client_clear_notification(worker->client);
      if (ret < 0)
        {
          return ret;
        }
    }
  *progress = true;
  return 0;
}

static int step_inner(
  struct hci_gatt_worker_s *worker, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_gatt_worker_completion_fn completion_callback,
  void *completion_argument)
{
  bool progress = false;
  int ret;
  if (!healthy(worker))
    {
      return -EUCLEAN;
    }
  if (!worker->started && worker->client->state != HCI_GATT_CLIENT_IDLE &&
      !worker->confirmation_inflight)
    {
      worker->fault = true;
      return -EPROTO;
    }

  ret = accept_notification(worker, &progress);
  if (ret < 0)
    {
      return ret;
    }
  if (!worker->started && worker->confirmation_due)
    {
      if (worker->client->state != HCI_GATT_CLIENT_IDLE ||
          !worker->client->notification_valid ||
          !worker->client->notification.indication)
        {
          worker->fault = true;
          return -EPROTO;
        }
      ret = hci_gatt_client_confirm_indication(worker->client);
      if (ret < 0)
        {
          return ret;
        }
      worker->confirmation_due = false;
      worker->confirmation_inflight = true;
      progress = true;
    }
  else if (!worker->started && !worker->confirmation_inflight &&
           worker->count != 0)
    {
      ret = start_operation(worker,
                            &worker->operations[worker->head]);
      if (ret < 0)
        {
          return finish_operation(worker, ret, completion_callback,
                                  completion_argument);
        }
      worker->started = true;
      if (worker->client->state != HCI_GATT_CLIENT_SENDING)
        {
          worker->fault = true;
          return -EPROTO;
        }
      progress = true;
    }

  if (worker->client->state == HCI_GATT_CLIENT_SENDING)
    {
      ret = hci_gatt_client_pump(worker->client, timeout_us);
      if (ret < 0)
        {
          return ret;
        }
      if (ret > 0)
        {
          if (worker->confirmation_inflight &&
              worker->client->state == HCI_GATT_CLIENT_IDLE &&
              worker->client->result ==
                HCI_GATT_CLIENT_CONFIRMATION_SENT)
            {
              worker->confirmation_inflight = false;
            }
          return 1;
        }
    }

  bool received = false;
  ret = hci_gatt_client_receive(worker->client, timeout_us, event_callback,
                                event_argument, &received);
  if (ret < 0 && ret != -ETIMEDOUT)
    {
      return ret;
    }
  if (received)
    {
      progress = true;
    }
  ret = accept_notification(worker, &progress);
  if (ret < 0)
    {
      return ret;
    }
  if (worker->started && worker->client->state == HCI_GATT_CLIENT_IDLE)
    {
      ret = handle_result(worker, completion_callback, completion_argument);
      return ret;
    }
  return progress ? 1 : 0;
}

int hci_gatt_worker_step(
  struct hci_gatt_worker_s *worker, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_gatt_worker_completion_fn completion_callback,
  void *completion_argument)
{
  if (!valid(worker))
    {
      return -ENODEV;
    }
  if (timeout_us == 0 || timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  if (worker->stepping)
    {
      return -EBUSY;
    }
  worker->stepping = true;
  int ret = step_inner(worker, timeout_us, event_callback, event_argument,
                       completion_callback, completion_argument);
  worker->stepping = false;
  return ret;
}

int hci_gatt_worker_uninitialize(struct hci_gatt_worker_s *worker)
{
  if (!valid(worker))
    {
      return -ENODEV;
    }
  if (!healthy(worker))
    {
      return -EUCLEAN;
    }
  if (worker->count != 0 || worker->started ||
      worker->confirmation_due || worker->confirmation_inflight ||
      worker->stepping ||
      worker->client->state != HCI_GATT_CLIENT_IDLE ||
      worker->client->notification_valid)
    {
      return -EBUSY;
    }
  memset(worker, 0, sizeof(*worker));
  return 0;
}
