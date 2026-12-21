/****************************************************************************
 * drivers/pinctrl/bcm2711_pinctrl.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpio/bcm2711_gpio.h"

#define BCM2711_PIN_COUNT 58u
#define BCM2711_PINCTRL_SIZE 0xf4u

enum bcm2711_pin_function_e
{
  BCM2711_PIN_INPUT = 0,
  BCM2711_PIN_OUTPUT = 1,
  BCM2711_PIN_ALT5 = 2,
  BCM2711_PIN_ALT4 = 3,
  BCM2711_PIN_ALT0 = 4,
  BCM2711_PIN_ALT1 = 5,
  BCM2711_PIN_ALT2 = 6,
  BCM2711_PIN_ALT3 = 7
};

enum bcm2711_pin_pull_e
{
  BCM2711_PIN_PULL_NONE = 0,
  BCM2711_PIN_PULL_UP = 1,
  BCM2711_PIN_PULL_DOWN = 2
};

struct bcm2711_pin_state_s
{
  uint8_t function;
  uint8_t pull;
  /* Output latches are not readable. The owner must explicitly know the
   * original latch before permitting any preload/output operation.
   * A level read is never used to invent the hidden latch value.
   */
  bool latch_known;
  bool latch_value;
};

struct bcm2711_pin_config_s
{
  unsigned int pin;
  struct bcm2711_pin_state_s state;
};

struct bcm2711_pinctrl_ops_s
{
  /* Bounded, nonblocking, nonreentrant callbacks under the common GPIO
   * spin lock. Failed writes may already have changed the hardware.
   */
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

struct bcm2711_pin_lease_s;
struct bcm2711_pinctrl_s
{
  struct bcm2711_gpio_s *gpio;
  struct bcm2711_pinctrl_ops_s ops;
  struct bcm2711_pin_lease_s *leases;
};

struct bcm2711_pin_lease_s
{
  struct bcm2711_pinctrl_s *controller;
  struct bcm2711_pin_lease_s *next;
  struct bcm2711_pin_config_s original[BCM2711_PIN_COUNT];
  struct bcm2711_pin_state_s current[BCM2711_PIN_COUNT];
  uint64_t mask;
  unsigned int count;
  bool active;
  bool fault;
};

/* One GPIO object and one controller per physical mapping. Zero-initialize
 * controller, GPIO and lease objects before their first use. Objects and leases
 * stay resident until release/uninitialize succeed; serialize registration.
 * The BSP reserves firmware/other owners' pins before initialization and
 * validates DTB, wiring and device ownership before admitting a lease.
 */
int bcm2711_pinctrl_initialize(struct bcm2711_pinctrl_s *controller,
                               struct bcm2711_gpio_s *gpio,
                               const struct bcm2711_pinctrl_ops_s *ops);
int bcm2711_pinctrl_uninitialize(struct bcm2711_pinctrl_s *controller);
int bcm2711_pinctrl_read(struct bcm2711_pinctrl_s *controller, unsigned int pin,
                         struct bcm2711_pin_state_s *state);

/* Acquire verifies exact original function/pull for the complete group and
 * performs no writes. Ordinary GPIO mutators reject leased/reserved pins.
 * Quiesce the peripheral before changing mux/pull or restoring its pins.
 */
int bcm2711_pinctrl_acquire(struct bcm2711_pinctrl_s *controller,
                            struct bcm2711_pin_lease_s *lease,
                            const struct bcm2711_pin_config_s *expected,
                            unsigned int count);
/* Keep the acquired pin order. Latch fields on non-OUTPUT desired states are
 * ignored: their current hidden latch is preserved, then restored on restore.
 */
int bcm2711_pinctrl_apply(struct bcm2711_pin_lease_s *lease,
                          const struct bcm2711_pin_config_s *desired,
                          unsigned int count);
/* Change one already leased and applied OUTPUT pin through the atomic
 * set/clear register, then verify its level and complete recorded state.
 * The pin must be active OUTPUT with a known latch. A mismatch before the
 * write retains the lease with FAULT and performs no write. Any write/verify
 * uncertainty also retains FAULT; explicit restore recovers the original
 * mux/pull and known latch. Setting the recorded value is a verified no-op.
 * Caller owns peripheral quiescence and external setup/hold timing; this is
 * not a glitch-free multi-pin or line-level electrical guarantee.
 */
int bcm2711_pinctrl_output(struct bcm2711_pin_lease_s *lease,
                           unsigned int pin, bool value);
/* Read-only check of the complete current group under the common GPIO lock.
 * Unexpected function/pull or known-output level mismatches retain ownership
 * and set FAULT. Hidden latches are not read or inferred.
 * A read error is returned without inventing a state or clearing any fault.
 * This is a sample, not a substitute for continuous exclusive ownership.
 */
int bcm2711_pinctrl_check(struct bcm2711_pin_lease_s *lease);
/* Apply failures attempt one complete restoration. Failed restoration or
 * unexpected external changes retain ownership/FAULT. An explicit restore
 * is recovery only after confirming no other owner is touching these pins.
 */
int bcm2711_pinctrl_restore(struct bcm2711_pin_lease_s *lease);
int bcm2711_pinctrl_release(struct bcm2711_pin_lease_s *lease);
