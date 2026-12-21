/****************************************************************************
 * drivers/gpio/bcm2711_gpio_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

struct bcm2711_gpio_s;

enum bcm2711_gpio_irq_trigger_e
{
  BCM2711_GPIO_IRQ_NONE = 0,
  BCM2711_GPIO_IRQ_RISING,
  BCM2711_GPIO_IRQ_FALLING,
  BCM2711_GPIO_IRQ_BOTH,
  BCM2711_GPIO_IRQ_ASYNC_RISING,
  BCM2711_GPIO_IRQ_ASYNC_FALLING,
  BCM2711_GPIO_IRQ_ASYNC_BOTH
};

struct bcm2711_gpio_irq_io_s
{
  /* Bounded, serialized register access bound to gpio->base. */
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  void *context;
};

typedef void (*bcm2711_gpio_irq_callback_t)(
  void *argument, unsigned int pin, bool high);

#define BCM2711_GPIO_IRQ_PINS 58u
#define BCM2711_GPIO_IRQ_BANKS 2u

struct bcm2711_gpio_irq_s
{
  struct bcm2711_gpio_irq_s *identity;
  struct bcm2711_gpio_s *gpio;
  struct bcm2711_gpio_irq_io_s io;
  uint32_t original[BCM2711_GPIO_IRQ_BANKS * 6u];
  uint32_t active[BCM2711_GPIO_IRQ_BANKS];
  bcm2711_gpio_irq_callback_t callback[BCM2711_GPIO_IRQ_PINS];
  void *argument[BCM2711_GPIO_IRQ_PINS];
  uint8_t trigger[BCM2711_GPIO_IRQ_PINS];
  bool ready;
  bool fault;
};

/* Zero-initialize and retain a resident object.  Initialization snapshots all
 * trigger registers without writing hardware; no GIC/IRQ is registered here.
 * The platform must bind the verified GPIO mapping, serialize initialization
 * and close with all IRQs masked, and retain the GPIO object and mapping until
 * close succeeds. */
int bcm2711_gpio_irq_initialize(struct bcm2711_gpio_irq_s *irq,
                                struct bcm2711_gpio_s *gpio,
                                const struct bcm2711_gpio_irq_io_s *io);

/* Attach one callback for a claimed/reserved pin.  Synchronous and
 * asynchronous edge triggers are supported; level triggers are not.  The
 * callback runs in interrupt context after GPEDS is cleared and must not
 * block or call configuration/detach/uninitialize/recover APIs. */
int bcm2711_gpio_irq_attach(struct bcm2711_gpio_irq_s *irq,
                            unsigned int pin,
                            enum bcm2711_gpio_irq_trigger_e trigger,
                            bcm2711_gpio_irq_callback_t callback,
                            void *argument);

/* Disable and clear one attached pin while preserving all other pins. */
int bcm2711_gpio_irq_detach(struct bcm2711_gpio_irq_s *irq,
                            unsigned int pin);

/* Process one GPIO bank IRQ.  Only configured pins are cleared and delivered;
 * unrelated GPEDS bits stay untouched.  Returns -EUCLEAN after latching a
 * register failure so the platform ISR can mask that bank. */
int bcm2711_gpio_irq_dispatch(struct bcm2711_gpio_irq_s *irq,
                              unsigned int bank);

/* Read back one bank's GPEDS and all six trigger registers without modifying
 * them.  Report whether any Pending or trigger bit belongs to a pin that is
 * not currently attached.  A platform GIC router uses this before enabling
 * the shared bank line: an unrelated trigger or unhandled status would keep
 * the level-sensitive GIC input asserted and could create an interrupt storm.
 * A read failure latches FAULT and leaves *unhandled unchanged. */
int bcm2711_gpio_irq_unhandled(struct bcm2711_gpio_irq_s *irq,
                               unsigned int bank, bool *unhandled);

/* Restore every snapshotted trigger register.  Requires no attached pins and
 * no prior fault; a failed restore latches fault and retains the object. */
int bcm2711_gpio_irq_uninitialize(struct bcm2711_gpio_irq_s *irq);

/* Owner-only recovery from a register fault.  Restores the original trigger
 * snapshot and closes the object; it never re-enables callbacks or data. */
int bcm2711_gpio_irq_recover(struct bcm2711_gpio_irq_s *irq);
