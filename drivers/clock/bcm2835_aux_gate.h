/****************************************************************************
 * drivers/clock/bcm2835_aux_gate.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define BCM2835_AUX_GATE_COUNT 3u
#define BCM2835_AUX_GATE_REGISTER 4u
#define BCM2835_AUX_UART_GATE 0u
#define BCM2835_AUX_SPI1_GATE 1u
#define BCM2835_AUX_SPI2_GATE 2u

struct bcm2835_aux_gate_ops_s
{
  /* Serialized, bounded, nonreentrant access to the 8-byte AUX block. Only
   * offset 4 (AUX_ENABLES) is ever requested. Writes may have taken effect
   * when returning an error. Barrier follows reads/writes as well.
   */
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

struct bcm2835_aux_gate_controller_s;

struct bcm2835_aux_gate_s
{
  struct bcm2835_aux_gate_controller_s *controller;
  struct bcm2835_aux_gate_s *next;
  unsigned int index; /* 0=UART, 1=SPI1, 2=SPI2. */
  bool active;
  bool enabled;
};

struct bcm2835_aux_gate_controller_s
{
  struct bcm2835_aux_gate_controller_s *identity;
  struct bcm2835_aux_gate_ops_s ops;
  struct bcm2835_aux_gate_s *leases;
  struct bcm2835_aux_gate_s *fault_gate;
  uint32_t original;
  uint32_t current;
  bool fault;
};

/* Resident zero-initialized controller/lease objects, never copied. The BSP
 * serializes all calls and owns the validated AUX mapping. Initialize reads
 * AUX_ENABLES once to preserve every bit. Acquire admits one of the three
 * distinct gate bits without writing; a failed acquisition read retains the
 * lease so recover_release can restore that single bit explicitly.
 */
int bcm2835_aux_gate_initialize(struct bcm2835_aux_gate_controller_s *ctl,
                                const struct bcm2835_aux_gate_ops_s *ops);
int bcm2835_aux_gate_acquire(struct bcm2835_aux_gate_controller_s *ctl,
                             struct bcm2835_aux_gate_s *gate,
                             unsigned int index);

/* RMW only the leased bit through the common locked register. A no-op is
 * verified without a write. Any read/write/readback failure latches
 * controller FAULT and retains ownership. No automatic blind rollback is
 * attempted because it could overwrite another AUX bit.
 */
int bcm2835_aux_gate_enable(struct bcm2835_aux_gate_s *gate);
int bcm2835_aux_gate_disable(struct bcm2835_aux_gate_s *gate);
/* Restore this bit to its value observed at controller initialization. */
int bcm2835_aux_gate_restore(struct bcm2835_aux_gate_s *gate);
/* Healthy release requires the bit already restored and the full register at
 * the tracked value, then unlinks the lease without another write.
 */
int bcm2835_aux_gate_release(struct bcm2835_aux_gate_s *gate);

/* Owner-only after fixing the cause. Verify that every non-owned bit still
 * matches tracked state, restore only this lease's original bit with a fresh
 * readback and unlink it. Refuses when another bit drifted or I/O persists.
 */
int bcm2835_aux_gate_recover_release(struct bcm2835_aux_gate_s *gate);

/* Requires no leases, no fault and AUX_ENABLES still exactly at the tracked
 * original value. Never writes or assumes recovery.
 */
int bcm2835_aux_gate_uninitialize(struct bcm2835_aux_gate_controller_s *ctl);
