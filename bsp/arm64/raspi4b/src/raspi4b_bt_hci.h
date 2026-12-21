/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_hci.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/bluetooth/hci_acl_tx.h"
#include "drivers/bluetooth/hci_controller.h"
#include "raspi4b_bt_device.h"

struct raspi4b_bt_hci_s
{
  struct raspi4b_bt_hci_s *identity;
  struct raspi4b_bt_device_s *device; /* Owner must keep resident/ready. */
  struct hci_transport_s transport;
  struct hci_acl_tx_s acl;
};

/* Bind an already initialized, healthy Bluetooth device to HCI transport.
 * No wire operation occurs until a command/exchange call. The owner must not
 * independently close/recover the device while this binding is active.
 */
int raspi4b_bt_hci_initialize(struct raspi4b_bt_hci_s *hci,
                              struct raspi4b_bt_device_s *device);
int raspi4b_bt_hci_exchange(
  struct raspi4b_bt_hci_s *hci, uint16_t opcode,
  const uint8_t *parameters, size_t parameter_length,
  struct hci_transport_response_s *response, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);
int raspi4b_bt_hci_reset(struct raspi4b_bt_hci_s *hci,
                         unsigned int timeout_us,
                         hci_transport_event_fn event_callback,
                         void *event_argument);
int raspi4b_bt_hci_read_local_version(
  struct raspi4b_bt_hci_s *hci, struct hci_local_version_s *version,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int raspi4b_bt_hci_read_local_commands(
  struct raspi4b_bt_hci_s *hci,
  struct hci_supported_commands_s *commands, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);
int raspi4b_bt_hci_read_local_features(
  struct raspi4b_bt_hci_s *hci, struct hci_local_features_s *features,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int raspi4b_bt_hci_read_buffer_size(
  struct raspi4b_bt_hci_s *hci, struct hci_buffer_size_s *buffer,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int raspi4b_bt_hci_read_bd_addr(
  struct raspi4b_bt_hci_s *hci, struct hci_bd_addr_s *address,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int raspi4b_bt_hci_set_event_mask(
  struct raspi4b_bt_hci_s *hci, const uint8_t events[HCI_EVENT_MASK_SIZE],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int raspi4b_bt_hci_le_set_event_mask(
  struct raspi4b_bt_hci_s *hci, const uint8_t events[HCI_EVENT_MASK_SIZE],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int raspi4b_bt_hci_write_scan_enable(
  struct raspi4b_bt_hci_s *hci, uint8_t scan_enable,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int raspi4b_bt_hci_write_le_host_support(
  struct raspi4b_bt_hci_s *hci, bool le_supported,
  bool simultaneous_le_host, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);
int raspi4b_bt_hci_le_set_scan_parameters(
  struct raspi4b_bt_hci_s *hci,
  const struct hci_le_scan_parameters_s *parameters, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);
int raspi4b_bt_hci_le_set_scan_enable(
  struct raspi4b_bt_hci_s *hci, bool enable, bool filter_duplicates,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int raspi4b_bt_hci_initialize_controller(
  struct raspi4b_bt_hci_s *hci,
  const struct hci_controller_policy_s *policy,
  struct hci_controller_info_s *info, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Bind a healthy device and transport to the ACL scheduler using values from
 * Read Buffer Size. The ACL remains optional; lifecycle teardown requires an
 * empty healthy scheduler on normal close and discards it explicitly during
 * recover_close after the device has been stopped and restored. */
int raspi4b_bt_hci_acl_initialize(struct raspi4b_bt_hci_s *hci,
                                  uint16_t mtu, uint16_t total_packets);
int raspi4b_bt_hci_acl_queue(struct raspi4b_bt_hci_s *hci, uint16_t handle,
                             const uint8_t *payload,
                             size_t payload_length);
int raspi4b_bt_hci_acl_send_one(struct raspi4b_bt_hci_s *hci,
                                unsigned int timeout_us);
int raspi4b_bt_hci_acl_receive(
  struct raspi4b_bt_hci_s *hci, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_transport_acl_fn acl_callback, void *acl_argument, bool *received);

/* Healthy close requires neither HCI nor device fault, closes the device and
 * then unlinks the healthy transport. Unknown state is retained.
 * Owner-only recover_close first stops/powers off/restores the complete
 * device; only after that succeeds may the transport parser/FAULT be cleared
 * and unlinked. It never resends an HCI command or replays UART bytes.
 */
int raspi4b_bt_hci_close(struct raspi4b_bt_hci_s *hci);
int raspi4b_bt_hci_recover_close(struct raspi4b_bt_hci_s *hci);
