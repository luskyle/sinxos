/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_mailbox.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "raspi4b_mailbox.h"

extern char _sbss[];
extern char _ebss[];

int raspi4b_mailbox_resources(const void *fdt, unsigned int fdt_size,
                              uintptr_t buffer, uintptr_t *base,
                              uint32_t *bus_address)
{
  static const unsigned char expected_ranges[] =
    {
      0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00,
      0x7c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0xfc, 0x00, 0x00, 0x00, 0x03, 0x80, 0x00, 0x00
    };
  unsigned long long address;
  unsigned long long size;
  unsigned long long extra_address;
  unsigned long long extra_size;
  const void *ranges;
  int node;
  int soc;
  int simple;
  int length;
  int current;

  if (fdt == NULL || base == NULL || bus_address == NULL ||
      buffer == 0 || (buffer & (BCM2835_MAILBOX_BUFFER_SIZE - 1u)) != 0 ||
      buffer > 0x30000000u - BCM2835_MAILBOX_BUFFER_SIZE ||
      dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  node = dtb_next_compatible(fdt, -1, "brcm,bcm2835-mbox");
  soc = dtb_path_offset(fdt, "/soc");
  if (node < 0 || soc < 0 || dtb_parent(fdt, node) != soc ||
      dtb_parent(fdt, soc) != 0 ||
      dtb_next_compatible(fdt, node, "brcm,bcm2835-mbox") != DTB_ERR_NOTFOUND ||
      dtb_node_available_recursive(fdt, node) != 1 ||
      dtb_address_cells(fdt, soc) != 1 || dtb_size_cells(fdt, soc) != 1 ||
      dtb_address_cells(fdt, 0) != 2 ||
      dtb_translate_reg(fdt, node, 0, &address, &size) < 0 ||
      dtb_reg(fdt, node, 1, &extra_address, &extra_size) != DTB_ERR_NOTFOUND ||
      address != 0xfe00b880u || size != 0x40u)
    {
      return -ENODEV;
    }

  simple = -1;
  while ((simple = dtb_next_compatible(fdt, simple, "simple-bus")) >= 0 &&
         simple != soc)
    {
    }

  if (simple != soc ||
      dtb_property(fdt, node, "dma-ranges", &length) != NULL ||
      length != DTB_ERR_NOTFOUND)
    {
      return -ENOTSUP;
    }

  for (current = node; current >= 0; current = dtb_parent(fdt, current))
    {
      if (dtb_property(fdt, current, "iommus", &length) != NULL ||
          length != DTB_ERR_NOTFOUND ||
          dtb_property(fdt, current, "iommu-map", &length) != NULL ||
          length != DTB_ERR_NOTFOUND)
        {
          return -ENOTSUP;
        }

      if (current == 0)
        {
          break;
        }
    }

  ranges = dtb_property(fdt, soc, "dma-ranges", &length);
  if (ranges == NULL || length != (int)sizeof(expected_ranges) ||
      memcmp(ranges, expected_ranges, sizeof(expected_ranges)) != 0)
    {
      return -ENOTSUP;
    }

  *base = (uintptr_t)address;
  *bus_address = 0xc0000000u + (uint32_t)buffer;
  return 0;
}

int raspi4b_mailbox_initialize(uintptr_t *base, uint32_t *bus_address)
{
  uintptr_t buffer = bcm2835_mailbox_buffer_address();

  if (base == NULL || bus_address == NULL ||
      buffer < (uintptr_t)_sbss ||
      buffer > (uintptr_t)_ebss ||
      (uintptr_t)_ebss - buffer < BCM2835_MAILBOX_BUFFER_SIZE)
    {
      return -EINVAL;
    }

  return raspi4b_mailbox_resources(fdt_get(), fdt_get_size(), buffer,
                                   base, bus_address);
}

int raspi4b_mailbox_selftest(uint32_t *revision, uint32_t *millidegrees,
                             uint32_t *uart_hz)
{
  uintptr_t base;
  uint32_t bus_address;
  uint32_t result_revision;
  uint32_t result_temperature;
  uint32_t result_uart_hz;
  int ret;

  if (revision == NULL || millidegrees == NULL || uart_hz == NULL)
    {
      return -EINVAL;
    }

  ret = raspi4b_mailbox_initialize(&base, &bus_address);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcm2835_mailbox_firmware_revision(base, bus_address, &result_revision);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcm2835_mailbox_temperature(base, bus_address, &result_temperature);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcm2835_mailbox_clock_rate(base, bus_address, 2, &result_uart_hz);
  if (ret == 0)
    {
      *revision = result_revision;
      *millidegrees = result_temperature;
      *uart_hz = result_uart_hz;
    }

  return ret;
}
