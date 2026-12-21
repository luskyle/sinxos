/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_node.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/ioexpander/gpio.h"

#include "raspi4b_pinctrl.h"

struct raspi4b_gpio_irq_s;

struct raspi4b_gpio_node_status_s
{
  unsigned int pin;
  enum gpio_pintype_e type;
  int last_error;
  bool ready;
  bool registered;
  bool acquired;
  bool output_value;
  bool fault;
};

struct raspi4b_gpio_node_s
{
  struct gpio_dev_s gpio; /* Must remain first for the lower callbacks. */
  struct raspi4b_gpio_node_s *identity;
  struct bcm2711_pinctrl_s *controller;
  struct bcm2711_pin_lease_s pins;
  unsigned int pin;
  int last_error;
  bool output_value;
  bool ready;
  bool registered;
  bool acquired;
  bool fault;
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  struct raspi4b_gpio_irq_s *irq;
  pin_interrupt_t interrupt;
  bool interrupt_attached;
#endif
};

/* Claim one explicit header pin 2..27 and publish /dev/gpioN where N is the
 * pin number. type may be input float/pull-up/pull-down or push-pull output;
 * open-drain and interrupt types are rejected. output_value is the initial
 * output value and the value restored on later output re-selection.
 * original_latch_known/value are caller assertions for the hidden GPIO latch,
 * required whenever the original pin is OUTPUT or the requested type is
 * OUTPUT. The node snapshots mux/pull, checks the lease before every ioctl
 * access and restores original pin state before release. No boot call,
 * automatic pin selection, interrupt registration or probe is performed. */
int raspi4b_gpio_node_initialize(
  struct raspi4b_gpio_node_s *node, unsigned int pin,
  enum gpio_pintype_e type, bool output_value,
  bool original_latch_known, bool original_latch_value);

/* Same lifecycle as initialize, with an already initialized healthy board IRQ
 * owner for the same GPIO controller. Edge interrupt pin types become valid;
 * level, wakeup, generic-alias, open-drain, ALT and out-of-range pins remain
 * rejected. The node owns only its per-pin attachment and never closes or
 * recovers the caller-owned IRQ route. */
int raspi4b_gpio_node_initialize_irq(
  struct raspi4b_gpio_node_s *node, struct raspi4b_gpio_irq_s *irq,
  unsigned int pin, enum gpio_pintype_e type, bool output_value,
  bool original_latch_known, bool original_latch_value);

int raspi4b_gpio_node_close(struct raspi4b_gpio_node_s *node);
int raspi4b_gpio_node_recover_close(struct raspi4b_gpio_node_s *node);

int raspi4b_gpio_node_status(
  const struct raspi4b_gpio_node_s *node,
  struct raspi4b_gpio_node_status_s *status);
