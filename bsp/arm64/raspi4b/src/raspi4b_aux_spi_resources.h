/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_spi_resources.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_bus_dtb.h"

#define RASPI4B_AUX_SPI_MAX_CS 32u

enum raspi4b_aux_spi_signal_e
{
  RASPI4B_AUX_SPI_MISO,
  RASPI4B_AUX_SPI_MOSI,
  RASPI4B_AUX_SPI_SCLK,
  RASPI4B_AUX_SPI_SIGNAL_COUNT
};

struct raspi4b_aux_spi_device_s
{
  int node; /* -1 when absent; otherwise an offset in the supplied DTB. */
  uint32_t maximum_frequency; /* Device limit, not a clock guarantee. */
  uint8_t gpio_pin; /* Explicit external GPIO CS, never a native AUX CS. */
  unsigned int mode; /* Only 0 or 2; CPHA1 is not implemented by the core. */
};

struct raspi4b_aux_spi_resources_s
{
  uintptr_t base;
  size_t size;
  uintptr_t aux_base; /* Shared AUX_IRQ/AUX_ENABLES block. */
  size_t aux_size;
  uintptr_t gpio_base;
  size_t gpio_size; /* Raw provider range, never extended by this parser. */
  unsigned int bus; /* AUX SPI1 or SPI2. */
  unsigned int irq; /* Shared AUX IRQ; polling core does not register it. */
  unsigned int clock_id; /* AUX clock gate index, equal to bus. */
  uint32_t aux_enable_mask; /* Bit BSP must own/read-modify-write iff enabled. */
  uint32_t chip_select_mask; /* Logical CS indices backed by GPIO entries. */
  uint64_t cs_pin_mask; /* Physical GPIO pins named by cs-gpios. */
  unsigned int num_cs;
  unsigned int device_mask; /* Subset of chip_select_mask with enabled child. */
  unsigned int signal_mask;
  int node;
  int aux_node;
  int gpio_node;
  int clock_node;
  unsigned int cs_gpios[RASPI4B_AUX_SPI_MAX_CS];
  struct raspi4b_bus_pin_s signals[RASPI4B_AUX_SPI_SIGNAL_COUNT];
  struct raspi4b_aux_spi_device_s devices[RASPI4B_AUX_SPI_MAX_CS];
};

/* Pure DTB admission for enabled Broadcom AUX SPI on Raspberry Pi 4B.
 *
 * The shared AUX provider must be enabled and uniquely describe the 8-byte
 * AUX block whose clock bits are mini UART=0, SPI1=1 and SPI2=2. The target
 * must match the exact block, shared level-high IRQ, aux clock index and
 * CPRMAN parent clock20. The core uses polling and never enables the shared
 * IRQ; resources retain the IRQ only to prove the DTB topology.
 *
 * Native AUX CS is not supported. cs-gpios must list one distinct GPIO per
 * logical CS with Linux GPIO_ACTIVE_LOW (raw flags one); every enabled
 * child must use a listed index, mode0/2, MSB-first and single-lane width1.
 * CPHA1/native/unknown features are rejected. This parser currently admits
 * only SPI1 on Pi 4B (GPIO19 MISO, GPIO20 MOSI, GPIO21 SCLK, all ALT4); SPI2
 * has no verified usable Pi 4B pin route and returns ENOTSUP.
 *
 * The blob stays immutable and output is published only after provider,
 * route, child and declared pin/GPIO/MMIO conflict checks succeed. This reads
 * no MMIO, does not configure the AUX gate, acquire clocks/IRQs, claim pins
 * or write DTB nodes. A provider must preserve the other AUX enable bits.
 */
int raspi4b_aux_spi_resources(const void *fdt, unsigned int fdt_size,
                               unsigned int bus,
                               struct raspi4b_aux_spi_resources_s *resources);
