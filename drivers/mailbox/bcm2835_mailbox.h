/****************************************************************************
 * drivers/mailbox/bcm2835_mailbox.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

#define BCM2835_MAILBOX_BUFFER_SIZE 128u
#define BCM2835_MAILBOX_MAX_VALUE_WORDS \
  ((BCM2835_MAILBOX_BUFFER_SIZE / sizeof(uint32_t)) - 6u)

/* The caller must exclusively own the controller and verify that the
 * persistent buffer is accessible at bus_address for its entire lifetime.
 * A response timeout quarantines the buffer; a warm restart must not reuse it
 * while firmware might still access it. Only a full power cycle is safe.
 */

uintptr_t bcm2835_mailbox_buffer_address(void);

/* Submit one property tag using the shared 128-byte aligned buffer. The
 * caller supplies request words in value[]; on success the response words
 * are copied back in place and response_words reports how many are valid.
 * A response timeout quarantines the shared buffer as described above.
 */

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words);
int bcm2835_mailbox_firmware_revision(uintptr_t base, uint32_t bus_address,
                                      uint32_t *revision);
int bcm2835_mailbox_temperature(uintptr_t base, uint32_t bus_address,
                                uint32_t *millidegrees);
int bcm2835_mailbox_clock_rate(uintptr_t base, uint32_t bus_address,
                              uint32_t clock_id, uint32_t *rate_hz);
