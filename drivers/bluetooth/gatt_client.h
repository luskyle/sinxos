/****************************************************************************
 * drivers/bluetooth/gatt_client.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "att_basic.h"
#include "hci_acl_reassembly.h"
#include "hci_acl_tx.h"
#include "l2cap_basic.h"

enum hci_gatt_client_state_e
{
  HCI_GATT_CLIENT_IDLE = 0,
  HCI_GATT_CLIENT_SENDING,
  HCI_GATT_CLIENT_WAITING,
  HCI_GATT_CLIENT_FAULT
};

enum hci_gatt_client_result_e
{
  HCI_GATT_CLIENT_NONE = 0,
  HCI_GATT_CLIENT_MTU_COMPLETE,
  HCI_GATT_CLIENT_ERROR_RESPONSE,
  HCI_GATT_CLIENT_SERVICES_COMPLETE,
  HCI_GATT_CLIENT_CHARACTERISTICS_COMPLETE,
  HCI_GATT_CLIENT_DESCRIPTORS_COMPLETE,
  HCI_GATT_CLIENT_READ_COMPLETE,
  HCI_GATT_CLIENT_WRITE_COMPLETE,
  HCI_GATT_CLIENT_READ_BLOB_COMPLETE,
  HCI_GATT_CLIENT_CONFIRMATION_SENT,
  HCI_GATT_CLIENT_LONG_READ_CONTINUE,
  HCI_GATT_CLIENT_LONG_READ_COMPLETE,
  HCI_GATT_CLIENT_LONG_WRITE_CONTINUE,
  HCI_GATT_CLIENT_LONG_WRITE_READY_EXECUTE,
  HCI_GATT_CLIENT_LONG_WRITE_COMPLETE,
  HCI_GATT_CLIENT_LONG_WRITE_CANCELLED
};

#define HCI_GATT_MAX_SERVICES 8u
#define HCI_GATT_MAX_CHARACTERISTICS 16u
#define HCI_GATT_MAX_DESCRIPTORS 16u
#define HCI_GATT_MAX_VALUE (ATT_MAX_PDU - 1u)
#define HCI_GATT_PRIMARY_SERVICE_UUID 0x2800u
#define HCI_GATT_CHARACTERISTIC_UUID 0x2803u

struct hci_gatt_service_s
{
  uint16_t start_handle;
  uint16_t end_handle;
  uint8_t uuid_length; /* 2 or 16, wire order. */
  uint8_t uuid[16];
};

struct hci_gatt_characteristic_s
{
  uint16_t declaration_handle;
  uint16_t value_handle;
  uint8_t properties;
  uint8_t uuid_length; /* 2 or 16, wire order. */
  uint8_t uuid[16];
};

struct hci_gatt_descriptor_s
{
  uint16_t handle;
  uint8_t uuid_length; /* 2 or 16, wire order. */
  uint8_t uuid[16];
};

struct hci_gatt_notification_s
{
  uint16_t handle;
  uint16_t value_length;
  bool indication;
  uint8_t value[HCI_GATT_MAX_VALUE];
};

struct hci_gatt_client_s
{
  struct hci_gatt_client_s *identity;
  struct hci_acl_tx_s *tx; /* Exclusive scheduler, one dedicated handle. */
  struct hci_acl_reassembly_s reassembly;
  uint16_t handle;
  uint16_t local_mtu;
  uint16_t peer_mtu;
  uint16_t mtu; /* Default 23; only raised by successful Exchange MTU. */
  uint8_t expected_opcode;
  uint8_t transaction;
  uint8_t state;
  uint8_t result;
  uint8_t error_code;
  uint16_t request_start;
  uint16_t request_end;
  uint8_t service_count;
  struct hci_gatt_service_s services[HCI_GATT_MAX_SERVICES];
  uint8_t characteristic_count;
  struct hci_gatt_characteristic_s characteristics[HCI_GATT_MAX_CHARACTERISTICS];
  uint8_t descriptor_count;
  struct hci_gatt_descriptor_s descriptors[HCI_GATT_MAX_DESCRIPTORS];
  uint16_t value_handle;
  uint16_t value_offset;
  uint16_t value_length;
  uint8_t value[HCI_GATT_MAX_VALUE];
  uint16_t pending_read_offset;
  bool long_read_active;
  uint16_t long_read_handle;
  uint16_t long_read_length;
  uint8_t long_read_value[HCI_GATT_MAX_VALUE];
  bool long_write_active;
  bool long_write_execute_pending;
  bool long_write_cancel_pending;
  uint16_t long_write_handle;
  uint16_t long_write_offset;
  uint16_t long_write_length;
  uint16_t long_write_chunk_offset;
  uint16_t long_write_chunk_length;
  uint8_t long_write_value[HCI_GATT_MAX_VALUE];
  uint16_t write_handle;
  uint16_t write_length;
  uint16_t pending_write_handle;
  uint16_t pending_write_length;
  bool pending_subscription;
  uint16_t pending_subscription_mask;
  bool subscription_active;
  uint16_t subscription_handle;
  uint16_t subscription_mask;
  bool notification_valid;
  struct hci_gatt_notification_s notification;
};

/* Bind one healthy ACL scheduler and dedicated LE handle. Local ATT MTU must
 * be 23..517. No wire operation occurs. */
int hci_gatt_client_initialize(struct hci_gatt_client_s *client,
                               struct hci_acl_tx_s *tx, uint16_t handle,
                               uint16_t local_mtu);

/* Encode Exchange MTU Request into an L2CAP CID4 frame and queue it as the
 * handle's resident PDU. Only IDLE is accepted; a successful call enters
 * SENDING and clears the previous result. */
int hci_gatt_client_exchange_mtu(struct hci_gatt_client_s *client);

/* Queue Read By Type Request for Primary Service Declaration UUID 0x2800 on
 * [start,end]. Only IDLE is accepted. Services are published only after one
 * complete response with 1..8 strictly ascending declarations in range; end
 * handles are inferred from the next declaration or requested end handle.
 */
int hci_gatt_client_discover_primary_services(
  struct hci_gatt_client_s *client, uint16_t start_handle,
  uint16_t end_handle);

/* Queue Read By Type Request for Characteristic Declaration UUID 0x2803 on
 * [start,end]. A response publishes 1..16 strictly ascending UUID16(7-byte)
 * or UUID128(21-byte) entries only when each declaration is in range and its
 * value handle immediately follows (declaration+1). */
int hci_gatt_client_discover_characteristics(
  struct hci_gatt_client_s *client, uint16_t start_handle,
  uint16_t end_handle);

/* Queue Find Information Request on [start,end]. A response publishes up to
 * 16 strictly ascending in-range descriptors with Format 1 UUID16 or Format 2
 * UUID128 only. Matching Error Response is a valid terminal result. */
int hci_gatt_client_discover_descriptors(
  struct hci_gatt_client_s *client, uint16_t start_handle,
  uint16_t end_handle);

/* Queue one ATT Read Request for handle. A Read Response or matching Error
 * Response terminates the transaction. On success the response length must
 * fit both HCI_GATT_MAX_VALUE and current MTU-1; value is copied atomically
 * and published with result READ_COMPLETE. */
int hci_gatt_client_read_attribute(struct hci_gatt_client_s *client,
                                   uint16_t handle);
int hci_gatt_client_read_blob(struct hci_gatt_client_s *client,
                              uint16_t handle, uint16_t offset);

/* Start a long read with Read Request, then call read_long_continue for each
 * full (MTU-1) chunk. Continuation asks Read Blob at the accumulated length.
 * A short/zero chunk or reaching the resident 516-byte limit terminates and
 * atomically publishes value[] with LONG_READ_COMPLETE. Failures clear the
 * active long read and do not publish a partial logical value. */
int hci_gatt_client_read_long_start(struct hci_gatt_client_s *client,
                                    uint16_t handle);
int hci_gatt_client_read_long_continue(struct hci_gatt_client_s *client);

/* Reliable long write using Prepare Write chunks of at most MTU-5 bytes.
 * start copies 1..516 bytes and queues offset 0. continue queues the next
 * chunk until a matching echoed Prepare Write Response reaches length, then
 * queues Execute Write flags=1. cancel queues Execute Write flags=0. Every
 * Prepare response must exactly echo handle, offset, length and bytes. Only a
 * successful Execute Write publishes COMPLETE or CANCELLED; a matching Error
 * Response terminates the active write as ERROR_RESPONSE. While active, every
 * other regular transaction returns -EBUSY. */
int hci_gatt_client_write_long_start(struct hci_gatt_client_s *client,
                                     uint16_t handle, const uint8_t *value,
                                     size_t value_length);
int hci_gatt_client_write_long_continue(struct hci_gatt_client_s *client);
int hci_gatt_client_write_long_cancel(struct hci_gatt_client_s *client);

/* Queue one ATT Write Request with value_length <= min(516, current MTU-3).
 * Value is copied into the queued L2CAP/ACL PDU before return. An exact empty
 * Write Response or matching Error Response terminates the transaction; only
 * Write Response publishes write_handle/write_length and WRITE_COMPLETE. */
int hci_gatt_client_write_attribute(struct hci_gatt_client_s *client,
                                    uint16_t handle, const uint8_t *value,
                                    size_t value_length);

/* Write the two-byte CCCD value for descriptor_handle: bit0 notifications,
 * bit1 indications. Both false disables the subscription with value 0.
 * Pending flags become published subscription state only after the exact
 * empty Write Response; errors preserve the previous subscription fields. */
int hci_gatt_client_subscribe(struct hci_gatt_client_s *client,
                              uint16_t descriptor_handle,
                              bool notifications, bool indications);

/* Incoming Notification/Indication PDUs are stored in one bounded resident
 * slot without disturbing an active request transaction. A second notification
 * before clearing/confirming the first enters FAULT. clear_notification is a
 * pure release. confirm_indication queues ATT Confirmation only from IDLE and
 * clears the stored indication after the queue succeeds; pump reports
 * CONFIRMATION_SENT once the byte is written. */
int hci_gatt_client_clear_notification(struct hci_gatt_client_s *client);
int hci_gatt_client_confirm_indication(struct hci_gatt_client_s *client);

/* Send at most one ACL fragment while SENDING. Once all bytes are written the
 * state becomes WAITING even if completion credits remain outstanding.
 * Returns 1 after one write, 0 when waiting/no credit/not sending, or error.
 */
int hci_gatt_client_pump(struct hci_gatt_client_s *client,
                         unsigned int timeout_us);

/* Poll one packet through the bound scheduler. Completion events are consumed
 * by the scheduler, ACL fragments feed reassembly, and only a complete ATT CID
 * frame is dispatched. Matching MTU or Primary Service Read By Type results
 * terminate the active transaction and return to IDLE; a matching Error
 * Response also terminates it. Unexpected frames or malformed data enter
 * FAULT; idle timeout is healthy, while any transport, reassembly or callback
 * error also enters FAULT. Notifications/indications are consumed into the
 * bounded notification slot in any healthy state. Other Events use the
 * explicit callback. This client assumes the dedicated handle carries only CID4.
 */
int hci_gatt_client_receive(
  struct hci_gatt_client_s *client, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  bool *received);

/* Pure teardown after the dedicated ACL handle is quiescent. Requires a
 * healthy IDLE client with no active long transaction or resident
 * notification. Clears all client state without touching the caller's
 * scheduler or transport. */
int hci_gatt_client_uninitialize(struct hci_gatt_client_s *client);
