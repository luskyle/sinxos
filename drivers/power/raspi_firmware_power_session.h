/****************************************************************************
 * drivers/power/raspi_firmware_power_session.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "raspi_firmware_power.h"

/* Resident single-domain control session.  The caller must verify actual
 * firmware domain identity, confirm that all consumers are quiesced and
 * supply an explicit allowed-domain bitmask.  No domain is inherently safe to
 * power down.  The board serializes firmware mailbox access and retains the
 * session until close or recover_close succeeds. */
struct raspi_firmware_power_session_s
{
  struct raspi_firmware_power_session_s *identity;
  struct raspi_firmware_power_s power;
  uint32_t allowed_mask;
  unsigned int domain;
  bool original_on;
  bool current_on;
  bool ready;
  bool fault;
};

/* Snapshot one existing, explicitly allowed domain without writing firmware.
 * Missing domains fail with -ENODEV and leave the session zeroed. */
int raspi_firmware_power_session_initialize(
  struct raspi_firmware_power_session_s *session,
  const struct raspi_firmware_power_s *power,
  uint32_t allowed_mask, unsigned int domain);

/* Request the selected state after confirming no external change.  Firmware
 * set plus re-query must report the exact requested state; any mismatch or
 * mailbox error latches fault for recover_close and does not claim success. */
int raspi_firmware_power_session_set(
  struct raspi_firmware_power_session_s *session, bool on);

/* Healthy explicit restore.  The caller must quiesce consumers of the domain;
 * this restores and verifies the snapshotted original state while retaining
 * the session for another set or close. */
int raspi_firmware_power_session_restore(
  struct raspi_firmware_power_session_s *session);

/* Restore-original then close.  Healthy close rejects a latched fault and
 * external drift; failure retains the session and original snapshot. */
int raspi_firmware_power_session_close(
  struct raspi_firmware_power_session_s *session);

/* Owner-only recovery after fixing the cause.  Re-reads current firmware state
 * and restores the original power state with re-query verification; no set
 * request is replayed.  External control changes are not blindly overwritten
 * during a healthy close; recover_close is an explicit owner override. */
int raspi_firmware_power_session_recover_close(
  struct raspi_firmware_power_session_s *session);
