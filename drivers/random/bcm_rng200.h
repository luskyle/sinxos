/*
 * Copyright 2019 Broadcom.
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

/* The caller must validate and map the controller and ensure exclusive
 * ownership. On success a raw word is returned; it is not credited as
 * entropy. The output is unchanged on failure.
 */

int bcm_rng200_read_word(uintptr_t base, uint32_t *value);

struct bcm_rng200_dev_s
{
  uintptr_t base;
};

/* The caller owns dev for the lifetime of the registered device. Reads are
 * capped at 128 bytes and may return short; nonblocking opens are unsupported.
 */

int bcm_rng200_register(const char *path, struct bcm_rng200_dev_s *dev);

/* Resident, noncopyable controlled-read session.  It snapshots CONTROL
 * without writing, enables only a previously all-zero control mask, tracks
 * the expected control bits, rejects zero/all-ones and repeated output words,
 * and restores the original control state on close or recover_close.  It is
 * not an entropy pool and a successful read is not an entropy-quality or
 * cryptographic certification.  Callers serialize ownership and must not
 * mix the legacy raw API with an active session. */

struct bcm_rng200_session_s
{
  struct bcm_rng200_session_s *identity;
  uintptr_t base;
  uint32_t original_control;
  uint32_t expected_control;
  uint32_t last_word;
  unsigned int repeats;
  bool active;
  bool changed;
  bool has_last;
  bool fault;
};

#define BCM_RNG200_REPEAT_LIMIT 4u

int bcm_rng200_session_initialize(struct bcm_rng200_session_s *session,
                                  uintptr_t base);

/* Return one health-screened word.  Register, timeout, unlock or continuous
 * health-test failure latches fault and never publishes *value.  A failed
 * session must be released with recover_close. */
int bcm_rng200_session_read(struct bcm_rng200_session_s *session,
                            uint32_t *value);

/* Healthy close requires no latched fault.  Restore the original control
 * mask while preserving unknown high bits, verify readback and clear the
 * object.  A failed restore retains fault and ownership for recover_close. */
int bcm_rng200_session_close(struct bcm_rng200_session_s *session);

/* Owner-only recovery from a latched read/control fault.  Restores and
 * verifies the original observable control state, never replays a read and
 * then clears the session. */
int bcm_rng200_session_recover_close(struct bcm_rng200_session_s *session);
