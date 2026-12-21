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

/* Owner-only after fixing and draining the underlying transport. Restores the
 * event parser to its initial state and clears FAULT without writing hardware.
 */
int hci_transport_clear_fault(struct hci_transport_s *transport);
int hci_transport_uninitialize(struct hci_transport_s *transport);
