/****************************************************************************
 * drivers/wireless/bcmf_scan.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcmf_sdpcm.h"

#define BCMF_SCAN_CHANNEL_MAX 64u

struct bcmf_scan_bss_s
{
  uint8_t address[6];
  uint8_t ssid_length;
  uint8_t ssid[32];
  uint16_t capability;
  uint16_t chanspec;
  uint16_t channel;
  int16_t rssi;
};

struct bcmf_scan_result_s
{
  unsigned int stage;
  unsigned int polls;
  uint32_t event_status;
  uint32_t event_reason;
  size_t count;
  bool event_received;
  bool event_late;
  bool radio_started;
  bool radio_stopped;
  bool mask_restored;
  bool complete;
};

int bcmf_scan_build_passive(const uint16_t *channels, size_t count,
                            void *output, size_t capacity, size_t *length);

/* Validate the whole v109 result vector before writing caller records.
 * Result length/record length/SSID/IE bounds are checked; Ethernet padding
 * outside the declared result length is not parsed. *count is zero on error.
 */
int bcmf_scan_decode(const void *buffer, size_t length,
                     struct bcmf_scan_bss_s *records, size_t capacity,
                     size_t *count);

/* Caller has loaded firmware/CLM, owns an initially unassociated chip and
 * supplies validated firmware channels plus an 8 KiB scratch buffer.
 * Requires ioctl version 2 (D11AC chanspec encoding).
 * Temporarily enables scan/link events, starts firmware radio, submits a
 * passive scan, pumps its completion event and reads validated results.
 * Always attempts DOWN and mask restoration; firmware/reset recovery remains
 * the caller's responsibility on error. Does not associate or transmit data.
 */
int bcmf_scan_passive(struct bcmf_sdpcm_s *session,
                      const uint16_t *channels, size_t channel_count,
                      void *scratch, size_t scratch_size,
                      struct bcmf_scan_bss_s *records, size_t capacity,
                      struct bcmf_scan_result_s *result);
