/****************************************************************************
 * drivers/bluetooth/hci_le_advertiser.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_controller.h"
#include "hci_events.h"

typedef int (*hci_le_connection_complete_fn)(
  void *argument, const struct hci_le_connection_complete_s *connection);

struct hci_le_advertiser_s
{
  struct hci_le_advertiser_s *identity;
  struct hci_transport_s *transport; /* Resident and exclusively owned. */
  struct hci_controller_info_s controller;
  struct hci_le_advertising_parameters_s parameters;
  uint8_t advertising_data[HCI_LE_ADVERTISING_DATA_MAX];
  uint8_t scan_response_data[HCI_LE_ADVERTISING_DATA_MAX];
  uint8_t advertising_length;
  uint8_t scan_response_length;
  bool advertising;
};

/* Initialize the bound controller with an explicit policy. The LE event mask
 * must include Connection Complete or initialization fails before any wire
 * operation. No advertising is started here. */
int hci_le_advertiser_initialize(
  struct hci_le_advertiser_s *advertiser,
  struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Validate all inputs, then write legacy advertising parameters, advertising
 * data, scan response data and enable in that order. State is published only
 * after all four commands succeed. A failure never retries; if a later
 * command fails, advertising remains false while earlier controller payloads
 * may already have been written. A successful connection completes or
 * terminates advertising; the caller must explicitly start again. */
int hci_le_advertiser_start(
  struct hci_le_advertiser_s *advertiser,
  const struct hci_le_advertising_parameters_s *parameters,
  const uint8_t *advertising_data, size_t advertising_length,
  const uint8_t *scan_response_data, size_t scan_response_length,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Poll one complete event while advertising. LE Connection Complete is
 * decoded and delivered through connection_callback; a successful result
 * must report the peripheral role. Any valid Connection Complete clears the
 * local advertising flag before invoking the callback because the controller
 * has terminated legacy advertising. Other events require other_callback.
 * Idle timeout preserves advertising state; malformed/callback/transport
 * failures latch the transport fault and never replay. */
int hci_le_advertiser_receive(
  struct hci_le_advertiser_s *advertiser, unsigned int timeout_us,
  hci_le_connection_complete_fn connection_callback,
  void *connection_argument, hci_transport_event_fn other_callback,
  void *other_argument, bool *received);

/* Disable advertising. Returns zero without wire I/O when already stopped.
 * On failure advertising remains true because controller state is uncertain. */
int hci_le_advertiser_stop(
  struct hci_le_advertiser_s *advertiser, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Pure owner teardown: refuses while advertising or transport FAULT remains. */
int hci_le_advertiser_uninitialize(
  struct hci_le_advertiser_s *advertiser);
