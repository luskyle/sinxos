/****************************************************************************
 * drivers/bluetooth/hci_acl_tx.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_flow_control.h"
#include "hci_transport.h"

#define HCI_ACL_TX_SLOTS 4u
#define HCI_ACL_TX_MAX_PAYLOAD 2048u

/* One resident PDU per connection handle. Bytes remain owned by the scheduler
 * until every transmitted ACL packet for the PDU has been completed. */
struct hci_acl_tx_slot_s
{
  uint16_t handle;
  uint16_t length;
  uint16_t sent;
  uint16_t packets_sent;
  uint16_t packets_completed;
  bool active;
  uint8_t payload[HCI_ACL_TX_MAX_PAYLOAD];
};

struct hci_acl_tx_s
{
  struct hci_acl_tx_s *identity;
  struct hci_transport_s *transport; /* Healthy, resident and unshared. */
  struct hci_acl_flow_s flow;
  struct hci_acl_tx_slot_s slots[HCI_ACL_TX_SLOTS];
  uint16_t mtu;
  uint16_t total_packets;
  uint8_t next_slot;
  bool fault;
};

/* Bind to an initialized, healthy transport and initialize packet-based ACL
 * credits. mtu is 1..1021 and total_packets must be nonzero. No wire I/O.
 * The caller owns the transport and serializes all calls on both objects.
 */
int hci_acl_tx_initialize(struct hci_acl_tx_s *tx,
                          struct hci_transport_s *transport,
                          uint16_t mtu, uint16_t total_packets);

/* Copy one nonempty PDU of at most 2048 bytes into a free handle slot. A
 * handle may have only one resident PDU; completions must retire it before a
 * second PDU for that handle is queued. */
int hci_acl_tx_queue(struct hci_acl_tx_s *tx, uint16_t handle,
                     const uint8_t *payload, size_t payload_length);

/* Send one bounded ACL fragment when a packet credit is available. Slots are
 * visited round-robin. Returns 1 after one write, 0 when there is no unsent
 * data or no credit (no fault), or a negative errno. A failed write latches
 * FAULT because wire state is uncertain; later calls return -EUCLEAN until an
 * owner rebuilds the controller and scheduler. No data is replayed.
 */
int hci_acl_tx_send_one(struct hci_acl_tx_s *tx, unsigned int timeout_us);

/* Query whether all bytes of the resident PDU for handle have been written to
 * the transport. Completion credits may still be outstanding. */
int hci_acl_tx_sent(const struct hci_acl_tx_s *tx, uint16_t handle,
                    bool *sent);

/* Apply one Number Of Completed Packets event to scheduler and credit state.
 * The entire event is checked before either state changes. Unknown or
 * inactive handles, over-completion and malformed entries leave state intact.
 * A slot is retired only after all bytes were sent and all its packets acked.
 */
int hci_acl_tx_complete_event(struct hci_acl_tx_s *tx,
                              const struct hci_h4_event_packet_s *event,
                              unsigned int *entry_count);

/* Receive one complete Event or ACL packet through the bound transport.
 * Completed-packet events always update credits and are not forwarded.
 * Other Events go to event_callback (or fail if absent); ACL packets go to
 * acl_callback (or fail if absent). Idle timeout returns -ETIMEDOUT without
 * fault. Any protocol, callback or transport failure latches scheduler FAULT.
 */
int hci_acl_tx_receive(struct hci_acl_tx_s *tx, unsigned int timeout_us,
                       hci_transport_event_fn event_callback,
                       void *event_argument,
                       hci_transport_acl_fn acl_callback,
                       void *acl_argument, bool *received);

/* Owner-only recovery after the underlying controller has been reset and the
 * wire drained. Accepts only a latched scheduler or transport fault, discards
 * every queued/in-flight PDU without replay, reinitializes packet credits and
 * clears scheduler FAULT. The transport FAULT is cleared separately. */
int hci_acl_tx_recover(struct hci_acl_tx_s *tx, unsigned int *discarded);

/* Explicit owner reset after the controller has been stopped and drained.
 * Unlike recover, accepts healthy scheduler state and discards queued or
 * in-flight PDUs. It reinitializes credits but does not touch transport FAULT
 * or hardware. Callers must not use this as an online queue flush. */
int hci_acl_tx_reset(struct hci_acl_tx_s *tx, unsigned int *discarded);

/* Release only a healthy, empty scheduler. The external transport remains
 * initialized and owned by the caller. */
int hci_acl_tx_uninitialize(struct hci_acl_tx_s *tx);
