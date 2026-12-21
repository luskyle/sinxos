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
#define HCI_OP_DISCONNECT 0x0406u
#define HCI_OP_SET_EVENT_MASK 0x0c01u
#define HCI_OP_WRITE_SCAN_ENABLE 0x0c1au
#define HCI_OP_WRITE_LE_HOST_SUPPORT 0x0c6du
#define HCI_OP_LE_SET_EVENT_MASK 0x2001u
#define HCI_OP_LE_SET_ADVERTISING_PARAMETERS 0x2006u
#define HCI_OP_LE_SET_ADVERTISING_DATA 0x2008u
#define HCI_OP_LE_SET_SCAN_RESPONSE_DATA 0x2009u
#define HCI_OP_LE_SET_ADVERTISING_ENABLE 0x200au
#define HCI_OP_LE_SET_SCAN_PARAMETERS 0x200bu
#define HCI_OP_LE_SET_SCAN_ENABLE 0x200cu
#define HCI_OP_LE_CREATE_CONNECTION 0x200du
#define HCI_OP_LE_CREATE_CONNECTION_CANCEL 0x200eu
#define HCI_OP_LE_ENCRYPT 0x2017u
#define HCI_OP_LE_RAND 0x2018u
#define HCI_OP_LE_START_ENCRYPTION 0x2019u
#define HCI_OP_LE_LTK_REQUEST_REPLY 0x201au
#define HCI_OP_LE_LTK_REQUEST_NEGATIVE_REPLY 0x201bu
#define HCI_OP_LE_GENERATE_DHKEY 0x2026u
#define HCI_SUPPORTED_COMMANDS_SIZE 64u
#define HCI_LOCAL_FEATURES_SIZE 8u
#define HCI_EVENT_MASK_SIZE 8u
#define HCI_SCAN_ENABLE_INQUIRY 0x01u
#define HCI_SCAN_ENABLE_PAGE 0x02u
#define HCI_LE_SCAN_TYPE_PASSIVE 0x00u
#define HCI_LE_SCAN_TYPE_ACTIVE 0x01u
#define HCI_LE_ADDRESS_PUBLIC 0x00u
#define HCI_LE_ADDRESS_RANDOM 0x01u
#define HCI_LE_SCAN_FILTER_ACCEPT_ALL 0x00u
#define HCI_LE_SCAN_FILTER_WHITELIST 0x01u
#define HCI_LE_ADV_TYPE_CONNECTABLE_UNDIRECTED 0x00u
#define HCI_LE_ADV_TYPE_CONNECTABLE_DIRECTED 0x01u
#define HCI_LE_ADV_TYPE_SCANNABLE_UNDIRECTED 0x02u
#define HCI_LE_ADV_TYPE_NONCONNECTABLE_UNDIRECTED 0x03u
#define HCI_LE_ADV_CHANNEL_37 0x01u
#define HCI_LE_ADV_CHANNEL_38 0x02u
#define HCI_LE_ADV_CHANNEL_39 0x04u
#define HCI_LE_ADV_CHANNELS_ALL 0x07u
#define HCI_LE_ADV_FILTER_ACCEPT_ALL 0x00u
#define HCI_LE_ADV_FILTER_WHITELIST 0x01u
#define HCI_LE_ADVERTISING_DATA_MAX 31u
#define HCI_LE_ROLE_CENTRAL 0u
#define HCI_LE_ROLE_PERIPHERAL 1u
#define HCI_LMP_LE_SUPPORTED 0x40u
#define HCI_LMP_BR_EDR_NOT_SUPPORTED 0x20u
#define HCI_LE_HOST_DISABLED 0u
#define HCI_LE_HOST_ENABLED 1u
#define HCI_LE_HOST_SIMULTANEOUS 2u
#define HCI_LE_CONNECTION_FILTER_ACCEPT_ALL 0x00u
#define HCI_LE_CONNECTION_FILTER_WHITELIST 0x01u
#define HCI_LE_OWN_ADDRESS_PUBLIC 0x00u
#define HCI_LE_OWN_ADDRESS_RANDOM 0x01u
#define HCI_LE_OWN_ADDRESS_PUBLIC_IDENTITY 0x02u
#define HCI_LE_OWN_ADDRESS_RANDOM_IDENTITY 0x03u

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

struct hci_le_scan_parameters_s
{
  uint16_t interval; /* 0x0004..0x4000, 0.625 ms units. */
  uint16_t window;   /* 0x0004..interval, 0.625 ms units. */
  uint8_t scan_type;
  uint8_t address_type;
  uint8_t filter_policy;
};

struct hci_le_advertising_parameters_s
{
  uint16_t interval_min; /* 0x0020..0x4000, 0.625 ms units. */
  uint16_t interval_max; /* 0x0020..0x4000 and no smaller than minimum. */
  uint8_t type;
  uint8_t own_address_type;
  uint8_t peer_address_type;
  uint8_t peer_address[6]; /* HCI wire order; used by directed types. */
  uint8_t channel_map;     /* Nonzero subset of channels 37/38/39. */
  uint8_t filter_policy;
};

struct hci_controller_policy_s
{
  const uint8_t *event_mask;    /* Required eight bytes. */
  const uint8_t *le_event_mask; /* Optional; requires LE capability. */
  uint8_t le_host_mode;
};

struct hci_controller_info_s
{
  struct hci_local_version_s version;
  struct hci_supported_commands_s commands;
  struct hci_local_features_s features;
  struct hci_buffer_size_s buffer;
  struct hci_bd_addr_s address;
  bool le_supported;
  bool br_edr_supported;
};

struct hci_le_connection_parameters_s
{
  uint16_t scan_interval;
  uint16_t scan_window;
  uint16_t interval_min;
  uint16_t interval_max;
  uint16_t latency;
  uint16_t supervision_timeout;
  uint16_t minimum_ce_length;
  uint16_t maximum_ce_length;
  uint8_t filter_policy;
  uint8_t peer_address_type;
  uint8_t peer_address[6];
  uint8_t own_address_type;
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

/* Standard controllers may set one eight-byte event mask in a single command.
 * Both masks require matching Command Complete, status zero and no return
 * parameters. The numeric bit mapping is defined by those passed-in bytes.
 */
int hci_controller_set_event_mask(
  struct hci_transport_s *transport, const uint8_t events[8],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int hci_controller_le_set_event_mask(
  struct hci_transport_s *transport, const uint8_t events[8],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Write Scan Enable accepts only Inquiry and/or Page bits. LE host support is
 * two flags; simultaneous operation requires LE support. Scanning parameters
 * are range-checked before serialization and require a scan window
 * no larger than the interval. Scan enable is enable/filter-duplicate flags.
 */
int hci_controller_write_scan_enable(
  struct hci_transport_s *transport, uint8_t scan_enable,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int hci_controller_write_le_host_support(
  struct hci_transport_s *transport, bool le_supported,
  bool simultaneous_le_host, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);
int hci_controller_le_set_scan_parameters(
  struct hci_transport_s *transport,
  const struct hci_le_scan_parameters_s *parameters, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);
int hci_controller_le_set_scan_enable(
  struct hci_transport_s *transport, bool enable, bool filter_duplicates,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Configure legacy LE advertising parameters and data. Intervals are
 * validated before any write, the channel map must be a nonzero subset of
 * 37/38/39 and directed/identity address types are restricted to their HCI
 * values. Data setters accept exactly 0..31 bytes and zero-fill the unused
 * legacy payload. Every command requires Command Complete, status zero and
 * no returned parameters. Enabling only sends the explicit flag; it does
 * not create a connection or install an advertising callback. */
int hci_controller_le_set_advertising_parameters(
  struct hci_transport_s *transport,
  const struct hci_le_advertising_parameters_s *parameters,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int hci_controller_le_set_advertising_data(
  struct hci_transport_s *transport, const uint8_t *data, size_t length,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int hci_controller_le_set_scan_response_data(
  struct hci_transport_s *transport, const uint8_t *data, size_t length,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int hci_controller_le_set_advertising_enable(
  struct hci_transport_s *transport, bool enable, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Start one LE central connection attempt. The command must return Command
 * Status with status zero; Command Complete is rejected because the result is
 * delivered later by LE Connection Complete. Parameters are fully validated
 * before any write, including scan window/range, connection intervals,
 * latency/supervision relation and CE length ordering. No retry is attempted.
 */
int hci_controller_le_create_connection(
  struct hci_transport_s *transport,
  const struct hci_le_connection_parameters_s *parameters,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Cancel an outstanding LE connection attempt. Requires matching Command
 * Complete, status zero and no return parameters; the terminal LE Connection
 * Complete event is still received separately. */
int hci_controller_le_create_connection_cancel(
  struct hci_transport_s *transport, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Request disconnection of one 1..0x0fff connection handle with a nonzero
 * reason code. The command must return Command Status with status zero; the
 * terminal Disconnection Complete event is received separately. */
int hci_controller_disconnect(
  struct hci_transport_s *transport, uint16_t handle, uint8_t reason,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* LE Encrypt and Rand require matching Command Complete, status zero and an
 * exact return body (16 encrypted bytes or 8 random bytes). Inputs/output use
 * raw HCI wire bytes with no host-endian conversion; output changes only on
 * success. */
int hci_controller_le_encrypt(
  struct hci_transport_s *transport, const uint8_t key[16],
  const uint8_t plaintext[16], uint8_t encrypted[16], unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);
int hci_controller_le_rand(
  struct hci_transport_s *transport, uint8_t random[8], unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);

/* Reply to one 12-bit LE connection handle's LTK request. Both require exact
 * Command Complete, status zero and an echoed handle equal to the request.
 * LTK/random/EDIV stay in their supplied HCI wire byte order. */
int hci_controller_le_ltk_request_reply(
  struct hci_transport_s *transport, uint16_t handle, const uint8_t ltk[16],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int hci_controller_le_ltk_request_negative_reply(
  struct hci_transport_s *transport, uint16_t handle,
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Start link encryption and Generate DHKey require Command Status with zero
 * status. The asynchronous Encryption Change or LE Generate DHKey Complete
 * event is delivered through hci_events decoding. random is the raw 8-byte
 * HCI Random field; ediv and ltk are little-endian/wire as supplied. */
int hci_controller_le_start_encryption(
  struct hci_transport_s *transport, uint16_t handle,
  const uint8_t random[8], uint16_t ediv, const uint8_t ltk[16],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);
int hci_controller_le_generate_dhkey(
  struct hci_transport_s *transport, const uint8_t peer_public_key[64],
  unsigned int timeout_us, hci_transport_event_fn event_callback,
  void *event_argument);

/* Compose reset, capability discovery and explicit controller configuration.
 * The sequence reads version/commands/features/buffer/address, requires a
 * usable ACL MTU 1..1021 and nonzero packet count, checks the caller policy
 * against advertised LE/BR-EDR support, then writes Event Mask, optional LE
 * Event Mask and optional LE Host Support. Output is published only after all
 * commands succeed. Failures never retry; a protocol command error may leave
 * already-written mask state in the controller, so recovery must use the
 * normal device stop/reset path rather than replaying this function.
 */
int hci_controller_initialize(
  struct hci_transport_s *transport,
  const struct hci_controller_policy_s *policy,
  struct hci_controller_info_s *info, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument);
