/****************************************************************************
 * drivers/bluetooth/hci_controller.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_transport.h"

#define HCI_OP_RESET 0x0c03u
#define HCI_OP_READ_LOCAL_VERSION 0x1001u
#define HCI_OP_READ_LOCAL_COMMANDS 0x1002u
#define HCI_OP_READ_LOCAL_FEATURES 0x1003u
#define HCI_OP_READ_BUFFER_SIZE 0x1005u
#define HCI_OP_READ_BD_ADDR 0x1009u
#define HCI_SUPPORTED_COMMANDS_SIZE 64u
#define HCI_LOCAL_FEATURES_SIZE 8u

struct hci_local_version_s
{
  uint8_t hci_version;
  uint16_t hci_revision;
  uint8_t lmp_version;
  uint16_t manufacturer;
  uint16_t lmp_subversion;
};

struct hci_bd_addr_s
{
  uint8_t bytes[6]; /* Wire order, least-significant displayed byte first. */
};

struct hci_supported_commands_s
{
  uint8_t bytes[HCI_SUPPORTED_COMMANDS_SIZE];
};

struct hci_local_features_s
{
  uint8_t bytes[HCI_LOCAL_FEATURES_SIZE];
};

struct hci_buffer_size_s
{
  uint16_t acl_mtu;
  uint8_t sco_mtu;
  uint16_t acl_max_packets;
  uint16_t sco_max_packets;
};

/* Synchronous controller commands over the callback transport. Each must
 * receive a matching Command Complete (Command Status is rejected), HCI
 * status zero and an exact/at-least specified response size. Nonzero HCI
 * status maps to -EIO; malformed/truncated responses map to -EPROTO.
 * Async events are forwarded only through the explicit callback. All errors
 * retain hci_transport's FAULT semantics; no retry or replay occurs.
 */
int hci_controller_reset(struct hci_transport_s *transport,
                         unsigned int timeout_us,
                         hci_transport_event_fn event_callback,
                         void *event_argument);
int hci_controller_read_local_version(
  struct hci_transport_s *transport, struct hci_local_version_s *version,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int hci_controller_read_local_commands(
  struct hci_transport_s *transport, struct hci_supported_commands_s *commands,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int hci_controller_read_local_features(
  struct hci_transport_s *transport, struct hci_local_features_s *features,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int hci_controller_read_buffer_size(
  struct hci_transport_s *transport, struct hci_buffer_size_s *buffer,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int hci_controller_read_bd_addr(
  struct hci_transport_s *transport, struct hci_bd_addr_s *address,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
