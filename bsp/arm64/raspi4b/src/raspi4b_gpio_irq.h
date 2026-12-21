/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/gpio/bcm2711_gpio.h"
#include "drivers/gpio/bcm2711_gpio_irq.h"
#include "raspi4b_gpio_irq_resources.h"

struct raspi4b_gpio_irq_config_s
{
  const void *fdt; /* Immutable through initialize; not retained. */
  unsigned int fdt_size;
  struct bcm2711_gpio_s *gpio;
  uintptr_t mmio_base;
  size_t mmio_size;
  struct bcm2711_gpio_irq_io_s io; /* Bounded, serialized access to the map. */
};

struct raspi4b_gpio_irq_s
{
  struct raspi4b_gpio_irq_s *identity;
  struct bcm2711_gpio_irq_s core;
  struct raspi4b_gpio_irq_resources_s resources;
  struct bcm2711_gpio_s *gpio;
  struct bcm2711_gpio_irq_io_s io;
  uint8_t handlers; /* Bits 0/1: exclusive bank handlers installed. */
  uint8_t enabled;  /* Bits 0/1: GIC bank lines enabled. */
  bool ready;
  bool fault;
};

/* Bind the core register callbacks to a resident BCM2711 GPIO mapping.  The
 * mapping and a barrier implementation must remain valid while the object is
 * open.  No register is accessed by this helper. */
int raspi4b_gpio_irq_mmio_io(struct bcm2711_gpio_s *gpio,
                             struct bcm2711_gpio_irq_io_s *io);

/* Explicit single-core board lifecycle, serialized by its BSP owner.  Validate
 * the runtime DTB, bind the existing GPIO controller/IO, snapshot the core
 * triggers and attach exclusive handlers for GIC IRQ145/146.  Every GIC bank
 * line remains masked after initialization.  No callback can be installed and
 * no boot path calls this API.  A pin must already be claimed/reserved in the
 * shared GPIO object before attach.  Initialization failure restores the
 * snapshot and removes every handler it installed; an uncertain cleanup is
 * retained with identity/fault for recover_close. */
int raspi4b_gpio_irq_initialize(struct raspi4b_gpio_irq_s *owner,
                                const struct raspi4b_gpio_irq_config_s *config);

/* Bind the explicit route to the current runtime FDT and the unique BSP GPIO
 * provider. Initialize that provider if it has not been mapped yet; an
 * existing provider is never replaced while another owner may use it. The
 * helper validates the complete IRQ resource/window policy through
 * raspi4b_gpio_irq_initialize and performs no pin claim, trigger change,
 * callback attach or GIC enable beyond the existing owner lifecycle. */
int raspi4b_gpio_irq_initialize_board(struct raspi4b_gpio_irq_s *owner);

/* Attach one edge callback and enable its bank only when the bank has no
 * unhandled pending status or live trigger bit.  This prevents an unrelated
 * GPIO interrupt from holding the level-sensitive GIC input asserted.  The
 * bank is masked around the transition.  Original triggers outside owned
 * attached pins are never cleared or overwritten; an unsafe bank is rejected
 * with -EBUSY and the newly attached pin is rolled back. */
int raspi4b_gpio_irq_attach(struct raspi4b_gpio_irq_s *owner,
                            unsigned int pin,
                            enum bcm2711_gpio_irq_trigger_e trigger,
                            bcm2711_gpio_irq_callback_t callback,
                            void *argument);

/* Mask one bank, restore the pin's original triggers and clear only its
 * status.  If other callbacks remain on the same bank, detaching is rejected
 * with -EBUSY before any change whenever restoring this pin would expose an
 * unhandled trigger on the still-enabled bank.  A dispatch/register fault
 * keeps the bank masked for recover_close. */
int raspi4b_gpio_irq_detach(struct raspi4b_gpio_irq_s *owner,
                            unsigned int pin);

/* Healthy close requires no attached pins and no latched fault.  Mask both
 * GIC lines, detach both exact exclusive handlers, restore every original
 * trigger register and then release the resident lifecycle.  Any detach or
 * restore failure retains the masked object with fault=true so recover_close
 * can finish only after the cause is repaired. */
int raspi4b_gpio_irq_close(struct raspi4b_gpio_irq_s *owner);

/* Owner-only close after a fault or partial failed close.  Mask both banks,
 * detach any handlers still owned, restore/recover the core snapshot and clear
 * the object.  It never re-enables GIC lines or replays callbacks/business. */
int raspi4b_gpio_irq_recover_close(struct raspi4b_gpio_irq_s *owner);
