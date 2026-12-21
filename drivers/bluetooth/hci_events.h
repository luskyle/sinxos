/****************************************************************************
 * drivers/bluetooth/hci_events.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "hci_h4.h"

#define HCI_EVENT_CONNECTION_COMPLETE 0x03u
#define HCI_EVENT_DISCONNECTION_COMPLETE 0x05u
#define HCI_EVENT_HARDWARE_ERROR 0x10u
#define HCI_EVENT_ENCRYPTION_CHANGE 0x08u
#define HCI_EVENT_LE_META 0x3eu
#define HCI_LE_SUBEVENT_CONNECTION_COMPLETE 0x01u
#define HCI_LE_SUBEVENT_ADVERTISING_REPORT 0x02u
#define HCI_LE_SUBEVENT_LTK_REQUEST 0x05u
#define HCI_LE_SUBEVENT_GENERATE_DHKEY_COMPLETE 0x09u
#define HCI_LE_ADVERTISING_REPORT_MAX 25u
#define HCI_LE_ADVERTISING_DATA_MAX 31u

struct hci_connection_complete_s
{
  uint8_t status;
  uint16_t handle;
  uint8_t address[6]; /* Wire order. */
  uint8_t link_type;
  uint8_t encryption_enabled;
};

struct hci_disconnection_complete_s
{
  uint8_t status;
  uint16_t handle;
  uint8_t reason;
};

struct hci_le_connection_complete_s
{
  uint8_t status;
  uint16_t handle;
  uint8_t role;
  uint8_t address_type;
  uint8_t address[6]; /* Wire order. */
  uint16_t interval;   /* 1.25 ms units. */
  uint16_t latency;
  uint16_t supervision_timeout; /* 10 ms units. */
  uint8_t master_clock_accuracy;
};

struct hci_le_advertising_report_s
{
  uint8_t event_type;
  uint8_t address_type;
  uint8_t address[6]; /* Wire order. */
  const uint8_t *data; /* Aliases event payload until parser reuse. */
  uint8_t data_length;
  int8_t rssi;
};

struct hci_encryption_change_s
{
  uint8_t status;
  uint16_t handle;
  uint8_t encryption_enabled;
};

struct hci_le_ltk_request_s
{
  uint16_t handle;
  uint8_t random[8]; /* Raw HCI Random wire order. */
  uint16_t ediv;     /* Little-endian on wire. */
};

struct hci_le_generate_dhkey_complete_s
{
  uint8_t status; /* Nonzero remains data for pairing policy. */
  uint8_t dhkey[32];
};

/* Decode a complete HCI event into a typed resident-safe value. Wrong event
 * code/subevent returns -ENOMSG, malformed layout returns -EPROTO and every
 * failure leaves the caller output unchanged. Nonzero protocol status remains
 * data for upper-layer policy; it is not converted to a transport error.
 */
int hci_decode_connection_complete(
  const struct hci_h4_event_packet_s *event,
  struct hci_connection_complete_s *connection);
int hci_decode_disconnection_complete(
  const struct hci_h4_event_packet_s *event,
  struct hci_disconnection_complete_s *disconnection);
int hci_decode_hardware_error(const struct hci_h4_event_packet_s *event,
                              uint8_t *code);
int hci_decode_encryption_change(
  const struct hci_h4_event_packet_s *event,
  struct hci_encryption_change_s *change);
int hci_decode_le_connection_complete(
  const struct hci_h4_event_packet_s *event,
  struct hci_le_connection_complete_s *connection);
int hci_decode_le_ltk_request(const struct hci_h4_event_packet_s *event,
                              struct hci_le_ltk_request_s *request);
int hci_decode_le_generate_dhkey_complete(
  const struct hci_h4_event_packet_s *event,
  struct hci_le_generate_dhkey_complete_s *complete);

/* Decode one LE Advertising Report meta event containing 1..25 reports. Each
 * report has exact variable data length 0..31 and the event must end exactly
 * after the last report. Report data pointers alias event->payload. On any
 * error reports[] and report_count are unchanged; insufficient capacity
 * returns -ENOSPC without publishing partial reports.
 */
int hci_decode_le_advertising_reports(
  const struct hci_h4_event_packet_s *event,
  struct hci_le_advertising_report_s *reports, unsigned int capacity,
  unsigned int *report_count);
