/****************************************************************************
 * drivers/bluetooth/hci_transport.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "hci_h4.h"

struct hci_transport_ops_s
{
  /* Bounded byte transport. write consumes the complete encoded command.
   * read fills exactly one requested byte. Both use the supplied absolute
   * remaining timeout and return zero or negative errno.
   */
  int (*write)(void *context, const uint8_t *bytes, size_t count,
               unsigned int timeout_us);
  int (*read)(void *context, uint8_t *bytes, size_t count,
              unsigned int timeout_us);
  uint64_t (*now_us)(void *context);
  void *context;
};

typedef int (*hci_transport_event_fn)(void *argument,
                                      const struct hci_h4_event_packet_s *event);
typedef int (*hci_transport_acl_fn)(void *argument,
                                    const struct hci_h4_acl_packet_s *packet);

struct hci_transport_response_s
{
  struct hci_h4_command_result_s result;
  bool complete; /* true=Command Complete, false=Command Status. */
};

struct hci_transport_s
{
  struct hci_transport_s *identity;
  struct hci_transport_ops_s ops;
  struct hci_h4_event_parser_s parser;
  struct hci_h4_acl_parser_s acl_parser;
  bool fault;
};

/* Resident zero-initialized object; no hardware access at initialize. The
 * owner serializes exchange/reset/uninitialize. A nonzero HCI status is a
 * successfully received protocol response and is not converted to errno.
 */
int hci_transport_initialize(struct hci_transport_s *transport,
                             const struct hci_transport_ops_s *ops);

/* Send one Command over H4 and wait for its matching Complete or Status within
 * one absolute 1..1000000 us deadline. Unrelated complete events are passed
 * to event_callback; without a callback they are rejected. Returned HCI
 * parameter pointers alias transport->parser until the next exchange/reset.
 * Any transport/protocol/timeout failure latches FAULT, so retry requires an
 * explicit clear after the caller has quiesced and drained the transport.
 * No automatic retry, replay, ACL or event queue is provided.
 */
int hci_transport_exchange(struct hci_transport_s *transport,
                           uint16_t opcode, const uint8_t *parameters,
                           size_t parameter_length,
                           struct hci_transport_response_s *response,
                           unsigned int timeout_us,
                           hci_transport_event_fn event_callback,
                           void *event_argument);

/* Encode and write one HCI ACL packet over the bound transport within one
 * absolute 1..1000000 us deadline. This performs no read and does not wait
 * for Number Of Completed Packets. Any invalid framing or write failure is
 * reported directly; wire/protocol failures latch FAULT and prohibit replay.
 */
int hci_transport_send_acl(struct hci_transport_s *transport,
                           uint16_t handle, uint8_t pb, uint8_t bc,
                           const uint8_t *payload, size_t payload_length,
                           unsigned int timeout_us);

/* Multiplexed form permits ACL packets to be delivered during a Command
 * wait. The legacy exchange above passes no ACL callback and rejects an ACL
 * indicator immediately. Callbacks are nonreentrant and return zero or a
 * negative errno; any callback error latches FAULT.
 */
int hci_transport_exchange_mux(
  struct hci_transport_s *transport, uint16_t opcode,
  const uint8_t *parameters, size_t parameter_length,
  struct hci_transport_response_s *response, unsigned int timeout_us,
  hci_transport_event_fn event_callback, void *event_argument,
  hci_transport_acl_fn acl_callback, void *acl_argument);

/* Receive one complete Event or ACL packet within an absolute 1..1000000 us
 * deadline and dispatch it to the matching callback. Idle expiry before the
 * first indicator returns -ETIMEDOUT without latching FAULT; expiry after a
 * partial packet or any callback/protocol error latches FAULT. At least one
 * callback must be non-NULL and an unhandled packet type is rejected. Each
 * packet callback aliases transport storage until the next transport call.
 */
int hci_transport_poll(struct hci_transport_s *transport,
                       unsigned int timeout_us,
                       hci_transport_event_fn event_callback,
                       void *event_argument,
                       hci_transport_acl_fn acl_callback,
                       void *acl_argument, bool *received);

/* Owner-only after fixing and draining the underlying transport. Restores the
 * event parser to its initial state and clears FAULT without writing hardware.
 */
int hci_transport_clear_fault(struct hci_transport_s *transport);
int hci_transport_uninitialize(struct hci_transport_s *transport);
