/****************************************************************************
 * drivers/bluetooth/hci_le_gatt_session.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "gatt_worker.h"
#include "hci_le_connections.h"
#include "hci_le_initiator.h"
#include "hci_le_scanner.h"

enum hci_le_gatt_session_state_e
{
  HCI_LE_GATT_SESSION_IDLE = 0,
  HCI_LE_GATT_SESSION_SCANNING,
  HCI_LE_GATT_SESSION_CONNECTION_START,
  HCI_LE_GATT_SESSION_CONNECTING,
  HCI_LE_GATT_SESSION_CONNECTED,
  HCI_LE_GATT_SESSION_FAULT
};

struct hci_le_gatt_session_request_s
{
  struct hci_le_scan_parameters_s scan_parameters;
  bool filter_duplicates;
  struct hci_le_connection_parameters_s connection_parameters;
  uint16_t local_att_mtu; /* 23..517, applied after connection success. */
};

typedef int (*hci_le_gatt_session_report_fn)(
  void *argument, const struct hci_le_advertising_report_s *reports,
  unsigned int report_count);

struct hci_le_gatt_session_s
{
  struct hci_le_gatt_session_s *identity;
  struct hci_transport_s *transport;
  struct hci_le_scanner_s scanner;
  struct hci_le_initiator_s initiator;
  struct hci_le_connections_s connections;
  struct hci_acl_tx_s acl_tx;
  struct hci_gatt_client_s gatt;
  struct hci_gatt_worker_s worker;
  struct hci_le_gatt_session_request_s request;
  uint16_t connection_handle;
  uint8_t state;
  bool target_found;
  hci_le_gatt_session_report_fn report_callback;
  void *report_argument;
  hci_gatt_worker_notification_fn notification_callback;
  void *notification_argument;
};

/* Run explicit controller initialization once, then bind the scanner,
 * initiator and connection tracker to the resident transport. Optional
 * callbacks remain owned by the caller. No connection is established here. */
int hci_le_gatt_session_initialize(
  struct hci_le_gatt_session_s *session,
  struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_le_gatt_session_report_fn report_callback, void *report_argument,
  hci_gatt_worker_notification_fn notification_callback,
  void *notification_argument);

/* From IDLE, validate and start scanning for connection_parameters' public or
 * random peer address. All parameters are checked before the first scan
 * command. Success enters SCANNING; a command failure leaves IDLE. */
int hci_le_gatt_session_start(
  struct hci_le_gatt_session_s *session,
  const struct hci_le_gatt_session_request_s *request,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Advance one bounded stage. SCANNING receives one packet, stops after the
 * target address and moves to CONNECTION_START. CONNECTION_START issues one
 * Connect command. CONNECTING receives one packet and either returns IDLE on
 * an unsuccessful terminal result or builds ACL_TX/GATT_CLIENT/GATT_WORKER on
 * success. CONNECTED forwards one GATT worker step while consuming tracked
 * Disconnection Complete events. Remote link loss cleanly retires the worker,
 * client and ACL scheduler only when all are quiescent; link loss during an
 * active GATT operation enters FAULT because wire state is uncertain. Idle
 * timeout is healthy. Completion callbacks retain GATT worker semantics. */
int hci_le_gatt_session_step(
  struct hci_le_gatt_session_s *session, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_gatt_worker_completion_fn completion_callback,
  void *completion_argument);

/* Queue one operation on the established session. Each returns -EBUSY until
 * CONNECTED and otherwise has the exact GATT worker validation/copying rules.
 */
int hci_le_gatt_session_enqueue_exchange_mtu(
  struct hci_le_gatt_session_s *session, uint32_t *sequence);
int hci_le_gatt_session_enqueue_discover_services(
  struct hci_le_gatt_session_s *session, uint16_t start_handle,
  uint16_t end_handle, uint32_t *sequence);
int hci_le_gatt_session_enqueue_discover_characteristics(
  struct hci_le_gatt_session_s *session, uint16_t start_handle,
  uint16_t end_handle, uint32_t *sequence);
int hci_le_gatt_session_enqueue_discover_descriptors(
  struct hci_le_gatt_session_s *session, uint16_t start_handle,
  uint16_t end_handle, uint32_t *sequence);
int hci_le_gatt_session_enqueue_read_attribute(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  uint32_t *sequence);
int hci_le_gatt_session_enqueue_read_blob(
  struct hci_le_gatt_session_s *session, uint16_t handle, uint16_t offset,
  uint32_t *sequence);
int hci_le_gatt_session_enqueue_write_attribute(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  const uint8_t *value, size_t value_length, uint32_t *sequence);
int hci_le_gatt_session_enqueue_subscribe(
  struct hci_le_gatt_session_s *session, uint16_t descriptor_handle,
  bool notifications, bool indications, uint32_t *sequence);
int hci_le_gatt_session_enqueue_read_long(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  uint32_t *sequence);
int hci_le_gatt_session_enqueue_write_long(
  struct hci_le_gatt_session_s *session, uint16_t handle,
  const uint8_t *value, size_t value_length, uint32_t *sequence);

/* Request disconnection only when the GATT worker queue, confirmation state
 * and ACL scheduler are all quiescent. Success marks the tracked slot as
 * disconnecting; a later step consumes Disconnection Complete. */
int hci_le_gatt_session_disconnect(
  struct hci_le_gatt_session_s *session, uint8_t reason,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Pure teardown from healthy IDLE with no tracked connection or partial
 * scan/connect. */
int hci_le_gatt_session_uninitialize(
  struct hci_le_gatt_session_s *session);
