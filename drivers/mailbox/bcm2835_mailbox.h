/****************************************************************************
 * drivers/mailbox/bcm2835_mailbox.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#define BCM2835_MAILBOX_BUFFER_SIZE 256u
#define BCM2835_MAILBOX_TAG_CAPACITY 10u
#define BCM2835_MAILBOX_MAX_VALUE_WORDS \
  ((BCM2835_MAILBOX_BUFFER_SIZE / sizeof(uint32_t)) - 6u)

struct bcm2835_mailbox_tag_s
{
  uint32_t tag;
  uint32_t *value; /* Input/output; NULL allowed only when value_words=0. */
  unsigned int value_words; /* Buffer capacity and request payload words. */
  unsigned int response_words; /* Published only after complete validation. */
};

struct bcm2835_mailbox_tag_diagnostic_s
{
  uint32_t tag;
  uint32_t request_bytes;
  uint32_t response_status;
  uint32_t response_bytes;
};

/* Diagnostic snapshot of one property transaction. It is filled only when
 * the caller explicitly requests it, including for a response that fails
 * validation. The response status and response bytes come from the raw tag
 * header; response bytes exclude the success bit. No firmware request is
 * issued and no data is retained after the call returns.
 */
struct bcm2835_mailbox_diagnostic_s
{
  bool response_received;
  int last_error;
  unsigned int tag_count;
  uint32_t message_size;
  uint32_t response_status;
  uint32_t terminator;
  struct bcm2835_mailbox_tag_diagnostic_s tags[
    BCM2835_MAILBOX_TAG_CAPACITY];
};

/* The caller must exclusively own the controller and verify that the
 * persistent buffer is accessible at bus_address for its entire lifetime.
 * A response timeout quarantines the buffer; a warm restart must not reuse it
 * while firmware might still access it. Only a full power cycle is safe.
 */

uintptr_t bcm2835_mailbox_buffer_address(void);

/* Submit one property tag using the shared 256-byte aligned buffer. The
 * caller supplies request words in value[]; on success the response words
 * are copied back in place and response_words reports how many are valid.
 * A response timeout quarantines the shared buffer as described above.
 */

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words);
/* Submit multiple unique tags in one atomic firmware property message.
 * Tags/value buffers must not overlap each other or tags[]; total message
 * words must fit the shared buffer. Each value stores input words on entry
 * and accepted response words on success. Firmware may change an input value
 * in place (for example framebuffer allocate returns a base address/size).
 * Validation covers the complete response before any response_words/value is
 * published. Timeout quarantine, cache ordering and mutex serialization are
 * identical to the single-tag API. Zero-capacity tags represent zero-length
 * requests/responses; a nonzero response is rejected. Returns E2BIG if the
 * combined tags exceed the fixed buffer or count limit.
 */
int bcm2835_mailbox_properties(uintptr_t base, uint32_t bus_address,
                               struct bcm2835_mailbox_tag_s *tags,
                               unsigned int count);
int bcm2835_mailbox_properties_detailed(
  uintptr_t base, uint32_t bus_address,
  struct bcm2835_mailbox_tag_s *tags, unsigned int count,
  struct bcm2835_mailbox_diagnostic_s *diagnostic);
int bcm2835_mailbox_firmware_revision(uintptr_t base, uint32_t bus_address,
                                      uint32_t *revision);
int bcm2835_mailbox_temperature(uintptr_t base, uint32_t bus_address,
                                uint32_t *millidegrees);
int bcm2835_mailbox_clock_rate(uintptr_t base, uint32_t bus_address,
                              uint32_t clock_id, uint32_t *rate_hz);
