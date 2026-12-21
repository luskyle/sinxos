/****************************************************************************
 * drivers/bluetooth/hci_le_connections.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_controller.h"
#include "hci_events.h"

#define HCI_LE_CONNECTION_SLOTS 4u

struct hci_le_connection_slot_s
{
  uint16_t handle;
  uint8_t address_type;
  uint8_t address[6]; /* Wire order from the connection-complete event. */
  bool disconnecting;
  bool active;
};

struct hci_le_connections_s
{
  struct hci_le_connections_s *identity;
  struct hci_transport_s *transport; /* Initialized, healthy, unshared. */
  struct hci_le_connection_slot_s slots[HCI_LE_CONNECTION_SLOTS];
  struct hci_disconnection_complete_s last_disconnection;
  bool last_disconnection_valid;
};

/* Bind an already initialized controller transport. No wire operation. */
int hci_le_connections_initialize(struct hci_le_connections_s *connections,
                                  struct hci_transport_s *transport);

/* Adopt one successful LE Connection Complete result into a bounded slot.
 * Nonzero status, invalid/high handle, duplicate handles and full slots are
 * rejected without modifying existing entries. */
int hci_le_connections_add(
  struct hci_le_connections_s *connections,
  const struct hci_le_connection_complete_s *result);

/* Send HCI Disconnect for one tracked active handle. The slot enters
 * disconnecting only after Command Status with status zero. Missing handles,
 * duplicate requests and command failures leave existing slots unchanged. */
int hci_le_connections_disconnect(
  struct hci_le_connections_s *connections, uint16_t handle, uint8_t reason,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Feed one already received HCI Event without touching the transport. A
 * syntactically valid Disconnection Complete for a tracked handle is consumed:
 * status zero retires the slot, nonzero clears disconnecting and preserves it.
 * handled becomes true for that case; untracked disconnections and other events
 * leave state unchanged with handled=false. Malformed tracked events fail
 * before any output/state change. */
int hci_le_connections_event(
  struct hci_le_connections_s *connections,
  const struct hci_h4_event_packet_s *event, bool *handled);

/* Poll one Event. Disconnection Complete for a tracked handle is decoded and
 * consumed: status zero retires the slot, while nonzero status retains it and
 * clears disconnecting. Untracked disconnections and all other events use the
 * explicit callback. Idle timeout is healthy; malformed events, missing
 * callbacks or I/O errors latch transport FAULT.
 */
int hci_le_connections_receive(
  struct hci_le_connections_s *connections, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  bool *received);

/* Pure teardown: refuses active slots or retained transport FAULT. */
int hci_le_connections_uninitialize(struct hci_le_connections_s *connections);
