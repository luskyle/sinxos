/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_spi_resources.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_bus_dtb.h"

enum raspi4b_spi_signal_e
{
  RASPI4B_SPI_MISO,
  RASPI4B_SPI_MOSI,
  RASPI4B_SPI_SCLK,
  RASPI4B_SPI_CS0,
  RASPI4B_SPI_CS1,
  RASPI4B_SPI_SIGNAL_COUNT
};

struct raspi4b_spi_device_s
{
  int node; /* -1 when absent; otherwise an offset in the supplied DTB. */
  uint32_t maximum_frequency; /* Device limit, not a parent clock/rate lease. */
  unsigned int mode;
};

struct raspi4b_spi_resources_s
{
  uintptr_t base;
  size_t size;
  uintptr_t gpio_base;
  size_t gpio_size; /* Original DTB range, no silent pull-window extension. */
  unsigned int bus;
  unsigned int irq;
  unsigned int clock_id;
  unsigned int num_cs;
  unsigned int device_mask; /* Bit CS0/CS1; devices[] indexed by CS. */
  unsigned int signal_mask; /* Only these entries in signals[] are present. */
  int node;
  int clock_node;
  int gpio_node;
  struct raspi4b_bus_pin_s signals[RASPI4B_SPI_SIGNAL_COUNT];
  struct raspi4b_spi_device_s devices[2];
};

/* Pure DTB description for enabled normal SPI0/3/4/5/6, native active-low
 * CS0/1, eight-bit single-lane peripherals. AUX/slave, GPIO/active-high CS,
 * 3-wire/LSB/dual/quad and unimplemented SPI timing/features are rejected.
 * Requires 1..2 explicitly described enabled child devices, each with reg,
 * compatible and nonzero spi-max-frequency. No scan or default peripheral.
 *
 * The blob stays immutable. Publish only after MMIO/IRQ/CPRMAN/GPIO, legal
 * signal routes, child modes and declared pin/GPIO/MMIO conflicts validate.
 * This performs NO MMIO, clock/pin/controller acquisition or DTB writes.
 * It neither registers a bus/node nor binds a device. Runtime providers,
 * fixed clock guarantee, wiring and physical acceptance remain mandatory.
 */
int raspi4b_spi_resources(const void *fdt, unsigned int fdt_size,
                           unsigned int bus,
                           struct raspi4b_spi_resources_s *resources);
