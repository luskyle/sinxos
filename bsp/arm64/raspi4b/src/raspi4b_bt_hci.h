/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_hci.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/bluetooth/hci_controller.h"
#include "raspi4b_bt_device.h"

struct raspi4b_bt_hci_s
{
  struct raspi4b_bt_hci_s *identity;
  struct raspi4b_bt_device_s *device; /* Owner must keep resident/ready. */
  struct hci_transport_s transport;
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

/* Healthy close requires neither HCI nor device fault, closes the device and
 * then unlinks the healthy transport. Unknown state is retained.
 * Owner-only recover_close first stops/powers off/restores the complete
 * device; only after that succeeds may the transport parser/FAULT be cleared
 * and unlinked. It never resends an HCI command or replays UART bytes.
 */
int raspi4b_bt_hci_close(struct raspi4b_bt_hci_s *hci);
int raspi4b_bt_hci_recover_close(struct raspi4b_bt_hci_s *hci);
