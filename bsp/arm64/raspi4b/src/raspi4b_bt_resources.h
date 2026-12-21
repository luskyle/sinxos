/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_bus_dtb.h"

struct raspi4b_bt_resources_s
{
  uintptr_t base;
  size_t size;
  uintptr_t aux_base;
  size_t aux_size;
  uintptr_t gpio_base;
  size_t gpio_size;
  unsigned int irq; /* GIC SPI93, shared by AUX SPI/UART. */
  unsigned int max_speed;
  unsigned int shutdown_gpio;
  uint64_t pin_mask;
  uint64_t console_pin_mask;
  int node;
  int child;
  int clock_node;
  int aux_node;
  int gpio_node;
  int firmware_gpio_node;
  int console_node;
  struct raspi4b_bus_pin_s pins[4];
};

/* Read-only admission for the console-safe Pi 4B AUX UART1 Bluetooth path.
 * Requires exact AUX UART/aux/CPRMAN mappings, IRQ93, AUX clock gate0, firmware
 * GPIO0 shutdown, BCM43438 child at 230400, and the GPIO30..33 ALT5 route.
 * Shared pin/GPIO/MMIO conflicts are rejected; in particular the stock
 * PL011 console's GPIO32/33 claim makes the unmodified runtime DTB return
 * -EBUSY. No MMIO, GPIO/clock acquisition, firmware request or DTB write.
 */
int raspi4b_bt_resources(const void *fdt, unsigned int fdt_size,
                         struct raspi4b_bt_resources_s *resources);
