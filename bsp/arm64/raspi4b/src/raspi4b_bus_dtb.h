/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bus_dtb.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#define RASPI4B_BUS_MAX_PINS 8u

struct raspi4b_bus_pin_s
{
  uint8_t pin;
  uint8_t function; /* Raw BCM2711 FSEL encoding. */
  uint8_t pull;     /* Raw BCM2711 PUP_PDN encoding. */
  bool pull_present;
};

/* Internal BSP description shared by I2C/SPI validators, never a resource
 * lease. Callers validate the blob, board, bus topology and provider first.
 */
struct raspi4b_bus_dtb_s
{
  int node;
  int gpio_node;
  uintptr_t base;
  size_t size;
  struct raspi4b_bus_pin_s pins[RASPI4B_BUS_MAX_PINS];
  unsigned int pin_count;
  unsigned int pin_capacity;
  uint64_t pin_mask;
};

uint32_t raspi4b_bus_dtb_be32(const unsigned char *data);
int raspi4b_bus_dtb_u32(const void *fdt, int node, const char *name,
                       uint32_t *value);
int raspi4b_bus_dtb_compatible(const void *fdt, int node, const char *name);
int raspi4b_bus_dtb_available(const void *fdt, int node);
int raspi4b_bus_dtb_provider(const void *fdt, const char *path,
                            const char *compatible, uint32_t offset,
                            uint32_t minimum_size, int *node);

/* Parse only one default state, legacy or generic BCM2711 pin groups. Unknown
 * electrical/inherited settings and duplicate pins are rejected. Publish
 * normalized pins only on success. No GPIO window extension, MMIO or writes.
 */
int raspi4b_bus_dtb_pins(const void *fdt, struct raspi4b_bus_dtb_s *bus,
                        unsigned int maximum_pins);

/* Check all enabled nodes' pinctrl states, GPIO consumers/hogs and direct
 * /soc sibling MMIO windows. No runtime clock/pin/controller ownership is
 * acquired; disabled nodes stay disabled. Metadata paths are not consumers.
 */
int raspi4b_bus_dtb_conflicts(const void *fdt, int soc,
                             const struct raspi4b_bus_dtb_s *bus);
