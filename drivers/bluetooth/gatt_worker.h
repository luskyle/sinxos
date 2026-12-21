/****************************************************************************
 * drivers/bluetooth/gatt_worker.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "gatt_client.h"

#define HCI_GATT_WORKER_QUEUE_DEPTH 8u

enum hci_gatt_worker_operation_e
{
  HCI_GATT_WORKER_OPERATION_NONE = 0,
  HCI_GATT_WORKER_EXCHANGE_MTU,
  HCI_GATT_WORKER_DISCOVER_SERVICES,
  HCI_GATT_WORKER_DISCOVER_CHARACTERISTICS,
  HCI_GATT_WORKER_DISCOVER_DESCRIPTORS,
  HCI_GATT_WORKER_READ_ATTRIBUTE,
  HCI_GATT_WORKER_READ_BLOB,
  HCI_GATT_WORKER_WRITE_ATTRIBUTE,
  HCI_GATT_WORKER_SUBSCRIBE,
  HCI_GATT_WORKER_READ_LONG,
  HCI_GATT_WORKER_WRITE_LONG
};

struct hci_gatt_worker_operation_s
{
  uint32_t sequence;
  uint8_t operation;
  uint8_t flags;
  uint16_t start_handle;
  uint16_t end_handle;
  uint16_t handle;
  uint16_t offset;
  uint16_t value_length;
  uint8_t value[HCI_GATT_MAX_VALUE];
};

struct hci_gatt_worker_completion_s
{
  uint32_t sequence;
  int status; /* zero means GATT reached a terminal result; negative is errno. */
  uint8_t operation;
  uint8_t result; /* hci_gatt_client_result_e for a zero status. */
  uint8_t error_code;
  const struct hci_gatt_client_s *client; /* Aliases the exclusive client. */
};

typedef int (*hci_gatt_worker_notification_fn)(
  void *argument, const struct hci_gatt_notification_s *notification);
typedef int (*hci_gatt_worker_completion_fn)(
  void *argument, const struct hci_gatt_worker_completion_s *completion);

/* Bounded cooperative operation queue over one exclusively owned GATT client.
 * The caller must not invoke the GATT client directly after initialize. One
 * step performs at most one pump or receive; it never replays an operation and
 * never starts the next queued operation before the current callback returns. */
struct hci_gatt_worker_s
{
  struct hci_gatt_worker_s *identity;
  struct hci_gatt_client_s *client;
  struct hci_gatt_worker_operation_s operations[HCI_GATT_WORKER_QUEUE_DEPTH];
  uint8_t head;
  uint8_t tail;
  uint8_t count;
  uint32_t next_sequence;
  bool started;
  bool confirmation_due;
  bool confirmation_inflight;
  bool fault;
  bool stepping;
  hci_gatt_worker_notification_fn notification_callback;
  void *notification_argument;
};

/* Bind one healthy, idle GATT client with no active long transaction or
 * pending notification. No wire operation occurs. Operation sequences start
 * at one and wrap while skipping zero. */
int hci_gatt_worker_initialize(
  struct hci_gatt_worker_s *worker, struct hci_gatt_client_s *client,
  hci_gatt_worker_notification_fn notification_callback,
  void *notification_argument);

/* Copy one validated operation into the bounded queue. sequence may be NULL.
 * Enqueue succeeds while another operation is active and never performs wire
 * I/O. A full queue returns -ENOSPC without consuming a sequence number. */
int hci_gatt_worker_enqueue_exchange_mtu(
  struct hci_gatt_worker_s *worker, uint32_t *sequence);
int hci_gatt_worker_enqueue_discover_services(
  struct hci_gatt_worker_s *worker, uint16_t start_handle,
  uint16_t end_handle, uint32_t *sequence);
int hci_gatt_worker_enqueue_discover_characteristics(
  struct hci_gatt_worker_s *worker, uint16_t start_handle,
  uint16_t end_handle, uint32_t *sequence);
int hci_gatt_worker_enqueue_discover_descriptors(
  struct hci_gatt_worker_s *worker, uint16_t start_handle,
  uint16_t end_handle, uint32_t *sequence);
int hci_gatt_worker_enqueue_read_attribute(
  struct hci_gatt_worker_s *worker, uint16_t handle, uint32_t *sequence);
int hci_gatt_worker_enqueue_read_blob(
  struct hci_gatt_worker_s *worker, uint16_t handle, uint16_t offset,
  uint32_t *sequence);
int hci_gatt_worker_enqueue_write_attribute(
  struct hci_gatt_worker_s *worker, uint16_t handle, const uint8_t *value,
  size_t value_length, uint32_t *sequence);
int hci_gatt_worker_enqueue_subscribe(
  struct hci_gatt_worker_s *worker, uint16_t descriptor_handle,
  bool notifications, bool indications, uint32_t *sequence);
int hci_gatt_worker_enqueue_read_long(
  struct hci_gatt_worker_s *worker, uint16_t handle, uint32_t *sequence);
int hci_gatt_worker_enqueue_write_long(
  struct hci_gatt_worker_s *worker, uint16_t handle, const uint8_t *value,
  size_t value_length, uint32_t *sequence);

/* Advance the queue and bound client once. When an ACL fragment was written,
 * returns 1 immediately so the caller can make further bounded progress. When
 * no fragment can be sent, receives one bounded packet and returns 1 if state
 * changed. Idle timeout returns 0 without fault. Each terminal operation calls
 * completion_callback exactly once; a callback error is returned after the
 * operation has been retired and does not replay hardware state.
 *
 * Notification callbacks own the event for the duration of the call. Returning
 * zero consumes a Notification immediately; Indication retains its resident
 * slot and is automatically confirmed through CID4 before the next queued
 * operation. A negative/positive callback result is returned as negative errno
 * and leaves the notification resident for an explicit later retry. Other HCI
 * Events use event_callback. Reentrant step returns -EBUSY; callbacks may only
 * enqueue additional operations. */
int hci_gatt_worker_step(
  struct hci_gatt_worker_s *worker, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_gatt_worker_completion_fn completion_callback,
  void *completion_argument);

/* Pure teardown: requires a healthy, idle client, an empty queue and no
 * in-flight confirmation or resident notification. */
int hci_gatt_worker_uninitialize(struct hci_gatt_worker_s *worker);
