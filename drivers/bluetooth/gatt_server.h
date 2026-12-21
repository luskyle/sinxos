/****************************************************************************
 * drivers/bluetooth/gatt_server.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "att_basic.h"
#include "hci_acl_reassembly.h"
#include "hci_acl_tx.h"
#include "l2cap_basic.h"

#define HCI_GATT_SERVER_MAX_ATTRIBUTES 24u
#define HCI_GATT_SERVER_MAX_VALUE 512u
#define HCI_GATT_SERVER_PERMISSION_READ 0x01u
#define HCI_GATT_SERVER_PERMISSION_WRITE 0x02u
#define HCI_GATT_SERVER_SECURITY_NONE 0x00u
#define HCI_GATT_SERVER_SECURITY_ENCRYPTED 0x01u
#define HCI_GATT_SERVER_SECURITY_AUTHENTICATED 0x02u
#define HCI_GATT_SERVER_MIN_KEY_SIZE 7u
#define HCI_GATT_SERVER_MAX_KEY_SIZE 16u
#define HCI_GATT_SERVER_PRIMARY_SERVICE_UUID 0x2800u
#define HCI_GATT_SERVER_CCCD_UUID 0x2902u
#define HCI_GATT_SERVER_PREPARE_CHUNKS 8u

enum hci_gatt_server_state_e
{
  HCI_GATT_SERVER_WAITING = 0,
  HCI_GATT_SERVER_SENDING,
  HCI_GATT_SERVER_FAULT
};

enum hci_gatt_server_result_e
{
  HCI_GATT_SERVER_NONE = 0,
  HCI_GATT_SERVER_RESPONSE_QUEUED,
  HCI_GATT_SERVER_MTU_EXCHANGED,
  HCI_GATT_SERVER_READ_COMPLETE,
  HCI_GATT_SERVER_READ_BLOB_COMPLETE,
  HCI_GATT_SERVER_WRITE_COMPLETE,
  HCI_GATT_SERVER_WRITE_COMMAND_COMPLETE,
  HCI_GATT_SERVER_COMMAND_REJECTED,
  HCI_GATT_SERVER_PREPARE_WRITE_RESPONSE,
  HCI_GATT_SERVER_EXECUTE_WRITE_COMPLETE,
  HCI_GATT_SERVER_EXECUTE_WRITE_CANCELLED,
  HCI_GATT_SERVER_CONFIRMATION_RECEIVED,
  HCI_GATT_SERVER_ERROR_QUEUED,
  HCI_GATT_SERVER_NOTIFICATION_QUEUED,
  HCI_GATT_SERVER_INDICATION_QUEUED
};

/* Return 0 to allow; a negative value denies with ATT Insufficient
 * Authorization; a positive value is treated as an internal callback fault. */
typedef int (*hci_gatt_server_authorize_fn)(
  void *argument, uint8_t opcode, uint16_t handle,
  uint8_t security_level, uint8_t encryption_key_size);

struct hci_gatt_server_attribute_s
{
  uint16_t handle;
  uint8_t type_length; /* 2 or 16, little-endian UUID wire bytes. */
  uint8_t type[16];
  uint8_t permissions;
  uint8_t *value; /* Caller-owned mutable storage, max_value_length bytes. */
  uint16_t value_length;
  uint16_t max_value_length;
  uint8_t security; /* Minimum NONE/ENCRYPTED/AUTHENTICATED link level. */
  uint8_t minimum_key_size; /* 0 or 7..16 when security is non-NONE. */
};

struct hci_gatt_server_s
{
  struct hci_gatt_server_s *identity;
  struct hci_acl_tx_s *tx; /* Exclusive scheduler for this dedicated handle. */
  struct hci_acl_reassembly_s reassembly;
  struct hci_gatt_server_attribute_s attributes
    [HCI_GATT_SERVER_MAX_ATTRIBUTES];
  uint8_t attribute_count;
  uint16_t handle;
  uint16_t local_mtu; /* Advertised server receive MTU, 23..517. */
  uint16_t peer_mtu;
  uint16_t mtu;       /* Effective ATT_MTU, initially 23. */
  uint8_t security_level; /* Link state set by the owning session. */
  uint8_t encryption_key_size;
  hci_gatt_server_authorize_fn authorize;
  void *authorize_argument;
  bool callback_active;
  uint8_t state;
  uint8_t result;
  uint8_t error_code;
  uint8_t last_opcode;
  uint16_t last_handle;
  bool pending_input;
  uint16_t pending_length;
  uint8_t pending_pdu[ATT_MAX_PDU];
  bool indication_pending;
  uint16_t indication_handle;
  bool confirmation_received;
  bool prepare_active;
  uint8_t prepare_chunks;
  uint16_t prepare_handle;
  uint16_t prepare_length;
  uint8_t prepare_value[HCI_GATT_SERVER_MAX_VALUE];
};

/* Bind one healthy exclusive ACL handle and copy up to 24 strictly ascending
 * attribute definitions. Each UUID is 2 or 16 wire-order bytes; permissions
 * contain READ/WRITE bits only while security separately requests NONE,
 * ENCRYPTED or AUTHENTICATED access and an optional 7..16-byte key minimum.
 * Caller-owned value storage lives through the server lifetime. New servers
 * start with no link security; the owner must call set_security before
 * admitting protected operations. No wire operation occurs. */
int hci_gatt_server_initialize(
  struct hci_gatt_server_s *server, struct hci_acl_tx_s *tx,
  uint16_t handle, uint16_t local_mtu,
  const struct hci_gatt_server_attribute_s *attributes,
  unsigned int attribute_count);

/* Publish the current link security of the exclusive handle. NONE requires
 * encryption_key_size 0; ENCRYPTED/AUTHENTICATED require 7..16. This rejects
 * active output, pending input, indications or prepared writes so an access
 * cannot have its authorization changed midway. No wire operation occurs. */
int hci_gatt_server_set_security(struct hci_gatt_server_s *server,
                                 uint8_t security_level,
                                 uint8_t encryption_key_size);

/* Report the security state last published by set_security. */
int hci_gatt_server_get_security(
  const struct hci_gatt_server_s *server, uint8_t *security_level,
  uint8_t *encryption_key_size);

/* Install or remove the optional application authorization callback. The
 * callback runs after transport receive has returned for Read/Blob/Write/
 * Command/Prepare/Execute requests and sees the current link security snapshot.
 * Changing it follows the same quiescent-state rules as set_security. Reentrant
 * server mutations from inside the callback return -EBUSY. */
int hci_gatt_server_set_authorize(
  struct hci_gatt_server_s *server, hci_gatt_server_authorize_fn callback,
  void *argument);

/* Queue one notification or indication for an existing attribute. This API
 * does not infer CCCD associations; callers check subscription(handle) for the
 * characteristic's CCCD before sending. Indications retain a pending flag
 * until a matching Confirmation is received. */
int hci_gatt_server_notify(
  struct hci_gatt_server_s *server, uint16_t handle,
  const uint8_t *value, size_t value_length, bool indication);

/* Read the two-byte CCCD value at cccd_handle; ENOENT when absent or not a
 * 0x2902 attribute. */
int hci_gatt_server_subscription(
  const struct hci_gatt_server_s *server, uint16_t cccd_handle,
  uint16_t *mask);

/* Drop an unanswered indication after the link is known dead and the ACL
 * slot is quiescent, allowing owner teardown without replay. */
int hci_gatt_server_clear_indication(struct hci_gatt_server_s *server);

/* Send at most one ACL fragment for a queued response/notification. Returns 1
 * after a write, 0 when nothing is ready or waiting for a credit, or errno. */
int hci_gatt_server_pump(struct hci_gatt_server_s *server,
                         unsigned int timeout_us);

/* Poll one HCI packet. Completed Packets events and CID4 ATT PDUs are
 * handled; other Events use event_callback. Complete inbound requests are
 * deferred while this server's response slot is still active. Idle timeout is
 * healthy; malformed/unsupported protocol state and transport failures latch
 * FAULT without replay. */
int hci_gatt_server_receive(
  struct hci_gatt_server_s *server, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  bool *received);

/* Pure teardown of a healthy server with no active slot or pending input. */
int hci_gatt_server_uninitialize(struct hci_gatt_server_s *server);
