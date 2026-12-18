/****************************************************************************
 * drivers/wireless/bcmf_bdc.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCMF_ETH_FRAME_MAX 1518u

struct bcmf_bdc_view_s
{
  const uint8_t *frame;
  size_t length;
  uint8_t priority;
  uint8_t interface;
  bool checksum_good;
};

struct bcmf_event_s
{
  uint16_t version;
  uint16_t flags;
  uint32_t code;
  uint32_t status;
  uint32_t reason;
  uint32_t auth_type;
  uint32_t data_length;
  uint8_t address[6];
  char interface_name[17];
  uint8_t interface;
  uint8_t bsscfg;
  const uint8_t *data;
};

/* Decode only interface 0; views borrow the caller's immutable buffer.
 * Result objects stay unchanged on failure. BDC signal padding and event
 * datalen are checked before exposing any pointer. Event fields are BE.
 */
int bcmf_bdc_decode(const void *payload, size_t length,
                    struct bcmf_bdc_view_s *view);
int bcmf_event_decode(const void *frame, size_t length,
                      struct bcmf_event_s *event);

/* Prepend interface-0 BDC v2 to an Ethernet frame. Supports in-place prepend,
 * validates capacity before writing, and sets *length to zero on failure.
 */
int bcmf_bdc_encode(const void *frame, size_t frame_length,
                    unsigned int priority, void *output, size_t capacity,
                    size_t *length);
