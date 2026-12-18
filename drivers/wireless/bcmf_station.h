/****************************************************************************
 * drivers/wireless/bcmf_station.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcmf_sdpcm.h"

enum bcmf_station_security_e
{
  BCMF_STATION_OPEN,
  BCMF_STATION_WPA2_PSK
};

struct bcmf_station_config_s
{
  uint8_t ssid[32];
  size_t ssid_length;
  uint8_t bssid[6];          /* All zero allows any BSSID for this SSID. */
  enum bcmf_station_security_e security;
  const uint8_t *passphrase; /* Borrowed during join; never logged. */
  size_t passphrase_length;
};

/* Zero-initialize before the first join. The object and session must outlive
 * a successful join and all RX pumping. Caller serializes all session access
 * and owns chip reset recovery. Firmware/CLM must be ready, radio initially
 * down/unassociated, and deployment country checked by the BSP.
 */

struct bcmf_station_s
{
  struct bcmf_sdpcm_s *session;
  struct bcmf_sdpcm_rx_ops_s previous;
  uint8_t original_mask[16];
  uint8_t bssid[6];
  unsigned int stage;
  unsigned int polls;
  uint32_t last_event;
  uint32_t event_status;
  uint32_t event_reason;
  int event_error;
  bool active;
  bool cleaning;
  bool mask_changed;
  bool up_attempted;
  bool linked;
  bool secured;
  bool connected;
  bool radio_stopped;
  bool mask_restored;
};

/* Requires explicit SSID/security; never selects a network automatically.
 * Success requires LINK, WPA2 firmware-supplicant completion where selected,
 * and matching GET_BSSID/GET_SSID. CDC ACK alone never means joined.
 * Failure restores callbacks/mask and DOWN; failed cleanup is EUCLEAN.
 * Leave restores control state, but the owner must reset the chip to discard
 * firmware keys/security configuration before releasing chip ownership.
 */

int bcmf_station_join(struct bcmf_station_s *station,
                       struct bcmf_sdpcm_s *session,
                       const struct bcmf_station_config_s *config);
int bcmf_station_leave(struct bcmf_station_s *station);
int bcmf_station_validate(const struct bcmf_station_config_s *config);
