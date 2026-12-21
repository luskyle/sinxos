/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RASPI4B_UART_PL011_SIZE 0x200u
#define RASPI4B_UART_PL011_IRQ 153u
#define RASPI4B_UART_CLOCK 19u
#define RASPI4B_UART_APB_CLOCK 20u
#define RASPI4B_UART_MAX_PINS 4u

struct raspi4b_uart_pin_s
{
  uint8_t pin;
  uint8_t function; /* BCM2711 raw FSEL encoding. */
  uint8_t pull; /* BCM2711 raw PUP_PDN encoding, not brcm,pull. */
  bool pull_present;
};

struct raspi4b_uart_resources_s
{
  uintptr_t base;
  size_t size;
  uintptr_t gpio_base;
  size_t gpio_size; /* Original DTB range, never silently extended. */
  unsigned int uart; /* 2..5 */
  unsigned int irq; /* Shared GIC 153 (DTB SPI 121 + 32). */
  unsigned int clock_id; /* CPRMAN UART clock19. */
  unsigned int apb_clock_id; /* CPRMAN VPU/APB clock20. */
  unsigned int pin_count; /* 2 (TX/RX) or 4 (TX/RX/CTS/RTS). */
  bool flow_control;
  int node;
  int clock_node;
  int gpio_node;
  struct raspi4b_uart_pin_s pins[RASPI4B_UART_MAX_PINS];
};

/* Pure DTB validation for an enabled Pi 4B PL011 UART2..5.  Validates exact
 * 0x200 MMIO windows, shared level-high GIC153, CPRMAN clock19+20 and their
 * names, PrimeCell ID 0x241011, active /soc topology, GPIO provider and the
 * exact ALT4 TX/RX (optionally CTS/RTS) pin set.  It rejects DMA properties,
 * disabled nodes and pinctrl/GPIO/MMIO conflicts.  No MMIO, clock, IRQ or pin
 * lease is acquired and the DTB/output is unchanged on failure.
 */
int raspi4b_uart_resources(const void *fdt, unsigned int fdt_size,
                            unsigned int uart,
                            struct raspi4b_uart_resources_s *resources);
