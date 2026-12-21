/****************************************************************************
 * drivers/bluetooth/hci_le_scanner.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_controller.h"
#include "hci_events.h"

typedef int (*hci_le_scan_reports_fn)(
  void *argument, const struct hci_le_advertising_report_s *reports,
  unsigned int report_count);

struct hci_le_scanner_s
{
  struct hci_le_scanner_s *identity;
  struct hci_transport_s *transport; /* Resident and exclusively owned. */
  struct hci_controller_info_s controller;
  struct hci_le_scan_parameters_s parameters;
  bool scanning;
};

/* Initialize the bound controller with an explicit policy. The LE event mask
 * must include byte0 bit1 (Advertising Report) or initialization fails before
 * any wire operation. Controller output is published only after the full
 * discovery/configuration sequence succeeds. No scan is started here.
 */
int hci_le_scanner_initialize(
  struct hci_le_scanner_s *scanner, struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Validate and write scan parameters, then enable scanning. Scanning becomes
 * true only after both commands return status zero. A failure never retries;
 * if the enable command fails the previously configured parameters remain in
 * the controller, while scanner state stays not-scanning. */
int hci_le_scanner_start(
  struct hci_le_scanner_s *scanner,
  const struct hci_le_scan_parameters_s *parameters,
  bool filter_duplicates, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Poll one complete event while scanning. A valid Advertising Report event is
 * decoded atomically and delivered as one typed array whose data pointers
 * alias transport storage only for this callback. Other events require the
 * explicit callback. Idle timeout returns -ETIMEDOUT without leaving scanning
 * state; protocol/format/callback/transport failures latch transport FAULT and
 * retain scanning=true for owner recovery. */
int hci_le_scanner_receive(
  struct hci_le_scanner_s *scanner, unsigned int timeout_us,
  hci_le_scan_reports_fn report_callback, void *report_argument,
  hci_transport_event_fn event_callback, void *event_argument,
  bool *received);

/* Disable scanning. Returns zero without wire I/O when already stopped. On
 * failure scanning remains true because the controller state is uncertain. */
int hci_le_scanner_stop(
  struct hci_le_scanner_s *scanner, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Pure owner teardown: refuses while scanning or transport FAULT remains. */
int hci_le_scanner_uninitialize(struct hci_le_scanner_s *scanner);
