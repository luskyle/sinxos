/****************************************************************************
 * drivers/bluetooth/hci_le_initiator.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_controller.h"
#include "hci_events.h"

enum hci_le_initiator_state_e
{
  HCI_LE_INITIATOR_IDLE = 0,
  HCI_LE_INITIATOR_PENDING,
  HCI_LE_INITIATOR_CANCELLING
};

struct hci_le_initiator_s
{
  struct hci_le_initiator_s *identity;
  struct hci_transport_s *transport; /* Initialized, healthy, unshared. */
  struct hci_le_connection_complete_s result;
  uint8_t state;
  bool result_valid;
  bool connected; /* Last terminal result had status zero. */
};

/* Bind an already initialized transport after controller configuration. No
 * wire operation occurs and the initiator remains idle. */
int hci_le_initiator_initialize(struct hci_le_initiator_s *initiator,
                                struct hci_transport_s *transport);

/* Issue LE Create Connection and enter PENDING only after Command Status with
 * status zero. Validation/status/write failures leave state and prior result
 * unchanged. Only one attempt is tracked at a time. */
int hci_le_initiator_start(
  struct hci_le_initiator_s *initiator,
  const struct hci_le_connection_parameters_s *parameters,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Idle or already-cancelling returns zero without write. PENDING sends LE
 * Create Connection Cancel and enters CANCELLING only on Command Complete
 * status zero. Failure leaves the attempt pending and never retries. */
int hci_le_initiator_cancel(
  struct hci_le_initiator_s *initiator, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Poll one Event. While an attempt is pending, LE Connection Complete is
 * decoded and consumed as the terminal result: state returns IDLE and
 * connected=true only when status is zero. Other events use the explicit
 * callback. Outside a pending attempt LE Connection Complete is also forwarded
 * unchanged. Idle timeout is healthy; protocol/callback/I/O errors latch
 * transport FAULT and retain attempt state for owner recovery.
 */
int hci_le_initiator_receive(
  struct hci_le_initiator_s *initiator, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  bool *received);

/* Pure teardown: requires IDLE and healthy transport. The established
 * connection itself is identified only by the returned result handle and is
 * managed by the upper layer. */
int hci_le_initiator_uninitialize(struct hci_le_initiator_s *initiator);
