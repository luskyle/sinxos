/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"

#include "raspi4b_bus_dtb.h"
#include "raspi4b_uart_resources.h"

#define PL011_COMPAT "arm,pl011"
#define PRIMECELL_COMPAT "arm,primecell"
#define PL011_PERIPHID 0x241011u

struct uart_s
{
  unsigned int id;
  const char *path;
  uint32_t offset;
  unsigned int tx;
};

static const struct uart_s g_uarts[] =
{
  { 2, "/soc/serial@7e201400", 0x201400, 0 },
  { 3, "/soc/serial@7e201600", 0x201600, 4 },
  { 4, "/soc/serial@7e201800", 0x201800, 8 },
  { 5, "/soc/serial@7e201a00", 0x201a00, 12 }
};

static const uint8_t g_pulls[RASPI4B_UART_MAX_PINS] =
  { 0u, 1u, 1u, 0u }; /* TX none, RX/CTS up, RTS none. */

static void sort_pins(struct raspi4b_bus_dtb_s *pins)
{
  for (unsigned int i = 1; i < pins->pin_count; i++)
    {
      struct raspi4b_bus_pin_s value = pins->pins[i];
      unsigned int j = i;
      while (j > 0 && pins->pins[j - 1].pin > value.pin)
        {
          pins->pins[j] = pins->pins[j - 1];
          j--;
        }
      pins->pins[j] = value;
    }
}

int raspi4b_uart_resources(const void *fdt, unsigned int fdt_size,
                            unsigned int uart,
                            struct raspi4b_uart_resources_s *resources)
{
  struct raspi4b_uart_resources_s r = { 0 };
  const struct uart_s *selected = NULL;
  const unsigned char *p;
  unsigned long long address;
  unsigned long long size;
  unsigned int flags;
  unsigned int i;
  uint32_t value;
  int length;
  int soc;
  int ret;
  static const char clock_names[] = "uartclk\0apb_pclk";

  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  for (i = 0; i < sizeof(g_uarts) / sizeof(g_uarts[0]); i++)
    {
      if (g_uarts[i].id == uart)
        {
          selected = &g_uarts[i];
          break;
        }
    }
  if (selected == NULL)
    {
      return -ENOTSUP;
    }
  if (raspi4b_bus_dtb_compatible(fdt, 0, "raspberrypi,4-model-b") != 1)
    {
      return -ENODEV;
    }
  r.uart = uart;
  r.node = dtb_path_offset(fdt, selected->path);
  soc = dtb_path_offset(fdt, "/soc");
  if (r.node < 0 || soc < 0 || dtb_parent(fdt, r.node) != soc ||
      raspi4b_bus_dtb_compatible(fdt, r.node, PL011_COMPAT) != 1 ||
      raspi4b_bus_dtb_compatible(fdt, r.node, PRIMECELL_COMPAT) != 1 ||
      raspi4b_bus_dtb_compatible(fdt, soc, "simple-bus") != 1)
    {
      return -ENODEV;
    }
  ret = raspi4b_bus_dtb_available(fdt, r.node);
  if (ret < 0)
    {
      return ret;
    }
  if (dtb_address_cells(fdt, soc) != 1 || dtb_size_cells(fdt, soc) != 1 ||
      dtb_translate_reg(fdt, r.node, 0, &address, &size) < 0 ||
      address != CONFIG_DEVICEIO_BASEADDR + (uint64_t)selected->offset ||
      size != RASPI4B_UART_PL011_SIZE ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR) ||
      dtb_reg(fdt, r.node, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  r.base = CONFIG_DEVICEIO_BASEADDR + (uint64_t)selected->offset;
  r.size = RASPI4B_UART_PL011_SIZE;
  if (dtb_gicv2_interrupt(fdt, r.node, 0, &r.irq, &flags) < 0 ||
      r.irq != RASPI4B_UART_PL011_IRQ || flags != 4 ||
      dtb_gicv2_interrupt(fdt, r.node, 1, &i, &flags) != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }

  ret = raspi4b_bus_dtb_provider(fdt, "/soc/cprman@7e101000",
                                 "brcm,bcm2711-cprman", 0x101000, 0x2000,
                                 &r.clock_node);
  if (ret < 0)
    {
      return ret;
    }
  if (raspi4b_bus_dtb_u32(fdt, r.clock_node, "#clock-cells", &value) < 0 ||
      value != 1)
    {
      return -EINVAL;
    }
  p = dtb_property(fdt, r.node, "clocks", &length);
  if (p == NULL || length != 16 ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p)) != r.clock_node ||
      raspi4b_bus_dtb_be32(p + 4) != RASPI4B_UART_CLOCK ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p + 8)) != r.clock_node ||
      raspi4b_bus_dtb_be32(p + 12) != RASPI4B_UART_APB_CLOCK)
    {
      return -EINVAL;
    }
  p = dtb_property(fdt, r.node, "clock-names", &length);
  if (p == NULL || length != (int)sizeof(clock_names) ||
      memcmp(p, clock_names, sizeof(clock_names)) != 0)
    {
      return -EINVAL;
    }
  p = dtb_property(fdt, r.node, "arm,primecell-periphid", &length);
  if (p == NULL || length != 4 || raspi4b_bus_dtb_be32(p) != PL011_PERIPHID)
    {
      return -EINVAL;
    }
  p = dtb_property(fdt, r.node, "dmas", &length);
  if (p != NULL || length != DTB_ERR_NOTFOUND)
    {
      return -ENOTSUP;
    }
  p = dtb_property(fdt, r.node, "dma-names", &length);
  if (p != NULL || length != DTB_ERR_NOTFOUND)
    {
      return -ENOTSUP;
    }

  ret = raspi4b_bus_dtb_provider(fdt, "/soc/gpio@7e200000",
                                 "brcm,bcm2711-gpio", 0x200000, 0xb4,
                                 &r.gpio_node);
  if (ret < 0)
    {
      return ret;
    }
  if (dtb_translate_reg(fdt, r.gpio_node, 0, &address, &size) < 0 ||
      raspi4b_bus_dtb_u32(fdt, r.gpio_node, "#gpio-cells", &value) < 0 ||
      value != 2)
    {
      return -EINVAL;
    }
  r.gpio_base = address;
  r.gpio_size = size;
  p = dtb_property(fdt, r.gpio_node, "gpio-controller", &length);
  if (p == NULL || length != 0)
    {
      return -EINVAL;
    }

  struct raspi4b_bus_dtb_s bus =
    { .node = r.node, .gpio_node = r.gpio_node, .base = r.base,
      .size = r.size, .pin_capacity = RASPI4B_UART_MAX_PINS };
  ret = raspi4b_bus_dtb_pins(fdt, &bus, RASPI4B_UART_MAX_PINS);
  if (ret < 0)
    {
      return ret;
    }
  if (bus.pin_count != 2u && bus.pin_count != 4u)
    {
      return -ENOTSUP;
    }
  sort_pins(&bus);
  for (i = 0; i < bus.pin_count; i++)
    {
      const struct raspi4b_bus_pin_s *pin = &bus.pins[i];
      if (pin->pin != selected->tx + i || pin->function != 3u ||
          (pin->pull_present && pin->pull != g_pulls[i]))
        {
          return -ENOTSUP;
        }
      r.pins[i] = (struct raspi4b_uart_pin_s)
        { pin->pin, pin->function, pin->pull, pin->pull_present };
    }
  r.pin_count = bus.pin_count;
  r.flow_control = bus.pin_count == 4u;
  r.clock_id = RASPI4B_UART_CLOCK;
  r.apb_clock_id = RASPI4B_UART_APB_CLOCK;
  ret = raspi4b_bus_dtb_conflicts(fdt, soc, &bus);
  if (ret == 0)
    {
      *resources = r;
    }
  return ret;
}
