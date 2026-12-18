/****************************************************************************
 * drivers/i2c/bcm2711_bsc.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2711_BSC_SIZE 0x20u
#define BCM2711_BSC_MAX_MESSAGES 16u

struct bcm2711_bsc_ops_s
{
  /* Bounded, nonreentrant callbacks. The caller serializes all operations
   * and retains the mapping, clock and pins while initialized (also FAULT).
   * Reads/writes return zero or negative errno; a failed write may take effect.
   * now_us is a monotonic free-running clock; relax must return in bounded time.
   */
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  uint64_t (*now_us)(void *context);
  void (*relax)(void *context);
  /* Optional pair, required for repeated START. Exclude local IRQs/preemption
   * while at most 16 FIFO bytes and next-transfer registers are queued.
   * All callbacks inside this interval must be nonblocking; no relax is called.
   * These callbacks do not replace the owner's whole-operation serialization.
   */
  uintptr_t (*enter_transition)(void *context);
  void (*leave_transition)(void *context, uintptr_t token);
  void *context;
};

struct bcm2711_bsc_message_s
{
  uint16_t address;
  bool read;
  uint8_t *buffer;
  size_t length;
  uint32_t frequency;
};

struct bcm2711_bsc_result_s
{
  size_t bytes;                /* FIFO bytes, not proof of target ACKs. */
  size_t prefix_bytes;         /* FIFO bytes of all non-final write messages. */
  uint32_t status;             /* Before cleanup, not overwritten by recovery. */
  uint32_t actual_frequency;   /* Calculated fixed-parent rate, not measured.
                               * Zero when only a parent ceiling is known.
                               */
  uint32_t frequency_ceiling;  /* Rounded UP, also valid for fixed parents. */
  bool frequency_is_ceiling;
  int error;
  int cleanup_error;
  bool restored;
};

struct bcm2711_bsc_s
{
  struct bcm2711_bsc_s *identity;
  struct bcm2711_bsc_ops_s ops;
  /* C, DLEN, A, DIV, DEL, CLKT. FIFO and W1C status are not snapshots. */
  uint32_t original[6];
  uint32_t parent_hz;          /* Fixed rate or guaranteed maximum. */
  unsigned int poll_limit;
  bool active;
  bool fault;
  bool last_read;
  bool parent_is_ceiling;
};

/* Zero-initialize a resident object; registration is serialized by the caller.
 * The BSP validates an enabled DTB node, unique >=0x20 MMIO mapping, stable
 * parent clock, exclusive/quiesced bus and pin lease before calling.
 * Initialize is read-only and requires C=0, empty FIFO, TA=0 and no pending
 * DONE/ERR/CLKT. Firmware-owned/active controllers are rejected.
 */
int bcm2711_bsc_initialize(struct bcm2711_bsc_s *controller,
                           const struct bcm2711_bsc_ops_s *ops,
                           uint32_t parent_hz, unsigned int poll_limit);
/* Alternative for a variable parent: the board guarantees 0 < parent <=
 * parent_ceiling_hz throughout all operations and recovery. No instantaneous
 * observed rate may be substituted for that guarantee. Lower rates lengthen
 * bus timing; wall-clock deadlines still apply. The frequency result is an
 * upper bound, not a measured rate or a minimum-throughput promise.
 * The board must validate DEL/electrical timing over the actual clock range.
 * This grants no clock/pin lease and never changes the parent clock.
 */
int bcm2711_bsc_initialize_ceiling(struct bcm2711_bsc_s *controller,
                                   const struct bcm2711_bsc_ops_s *ops,
                                   uint32_t parent_ceiling_hz,
                                   unsigned int poll_limit);
int bcm2711_bsc_uninitialize(struct bcm2711_bsc_s *controller);

/* 1..MAX_MESSAGES 7-bit messages, length 1..65535 each, at one rate <=400kHz.
 * All non-final messages must be WRITE; the final may be READ or WRITE.
 * Multiple messages use repeated START and one final STOP. This requires the
 * transition callback pair. A read before the final message, zero-length
 * probes, reserved addresses and rate changes are rejected before MMIO.
 * Never split a combined request into STOP transactions. Early DONE causes
 * failure; an error can follow an actual partial/STOP-split bus operation.
 * timeout_us=1..1000000; poll_limit also bounds a stalled time source.
 * No automatic retry: an error can follow externally visible bytes.
 */
int bcm2711_bsc_transfer(struct bcm2711_bsc_s *controller,
                         const struct bcm2711_bsc_message_s *messages,
                         unsigned int count, unsigned int timeout_us,
                         struct bcm2711_bsc_result_s *result);

/* Explicit recovery after the owner has confirmed exclusive bus/pin/clock
 * ownership. Failure retains FAULT. No GPIO bus-clear pulses are generated.
 */
int bcm2711_bsc_recover(struct bcm2711_bsc_s *controller);
