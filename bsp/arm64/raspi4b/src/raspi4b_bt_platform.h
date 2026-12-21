/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_platform.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/bcm2711_cprman.h"
#include "drivers/clock/bcm2835_aux_gate.h"
#include "drivers/gpio/bcm2835_firmware_gpio.h"
#include "raspi4b_bt_bus.h"

struct raspi4b_bt_provider_ops_s
{
  int (*gate_read)(void *context, unsigned int offset, uint32_t *value);
  int (*gate_write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  int (*parent_hz)(void *context, uint32_t *value);
  int (*radio_get)(void *context, bool *enabled);
  int (*radio_set)(void *context, bool enabled);
  void (*delay_us)(void *context, uint32_t microseconds);
  void *context;
};

struct raspi4b_bt_provider_config_s
{
  uintptr_t aux_base;
  size_t aux_size;
  uint32_t parent_hz; /* Caller-owned continuous stability contract. */
  struct raspi4b_bt_provider_ops_s ops;
};

struct raspi4b_bt_provider_s
{
  struct raspi4b_bt_provider_s *identity;
  struct raspi4b_bt_provider_ops_s ops;
  struct bcm2835_aux_gate_controller_s gates;
  struct bcm2835_aux_gate_s uart_gate;
  uintptr_t aux_base;
  size_t aux_size;
  uint32_t parent_hz;
  bool ready;
  bool held;
  bool powered;
  bool radio_uncertain; /* Set before a radio write whose result is unknown. */
  /* Embedded default board context; unused by injected operations. */
  volatile uint32_t *board_aux;
  struct bcm2711_cprman_s *board_cprman;
  struct bcm2835_firmware_gpio_s board_gpio;
};

/* Resident zero-initialized provider. Injected operations must be complete.
 * Initialize publishes only after all configuration checks and performs no
 * hardware access. The expected parent rate is a caller contract: acquire
 * observes it and refuses mismatch, but observations do not prove continuous
 * stability during UART traffic.
 */
int raspi4b_bt_provider_initialize(
  struct raspi4b_bt_provider_s *provider,
  const struct raspi4b_bt_provider_config_s *config);

/* Bind the default identity-mapped AUX window (8 bytes), already validated
 * CPRMAN object and firmware expgpio object. No register, clock or mailbox
 * request occurs until platform.acquire. Firmware GPIO line is BT_ON (0).
 */
int raspi4b_bt_provider_initialize_board(
  struct raspi4b_bt_provider_s *provider,
  uintptr_t aux_base, struct bcm2711_cprman_s *cprman,
  const struct bcm2835_firmware_gpio_s *gpio, uint32_t parent_hz);

/* Fill the callbacks consumed by raspi4b_bt_bus_initialize. Acquire observes
 * parent before/after AUX gate0 enable, forces BT_ON off, and owns one
 * BCM2835_AUX_GATE lease. power_on asserts BT_ON, verifies it, waits 120 ms,
 * and rechecks the parent. power_off verifies off. release powers off first,
 * then restores/releases AUX gate0 and leaves BT_ON off; it never restores an
 * originally enabled radio. Failures retain gate/radio state for retry.
 */
int raspi4b_bt_provider_platform(struct raspi4b_bt_provider_s *provider,
                                 struct raspi4b_bt_platform_s *platform);
