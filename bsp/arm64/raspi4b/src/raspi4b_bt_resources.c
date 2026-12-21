/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bt_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"
#include "raspi4b_bt_resources.h"

#define UART_PATH "/soc/serial@7e215040"
#define UART_OFFSET 0x215040u
#define UART_SIZE 0x40u
#define AUX_PATH "/soc/aux@7e215000"
#define AUX_OFFSET 0x215000u
#define AUX_SIZE 8u
#define BT_PIN_MASK (UINT64_C(15) << 30)

static int firmware_gpio(const void *fdt, int soc,
                         struct raspi4b_bt_resources_s *r)
{
  int firmware = dtb_path_offset(fdt, "/soc/firmware");
  int node = dtb_next_compatible(fdt, -1, "raspberrypi,firmware-gpio");
  if (firmware < 0 || dtb_parent(fdt, firmware) != soc ||
      node < 0 || dtb_parent(fdt, node) != firmware ||
      raspi4b_bus_dtb_compatible(fdt, firmware,
                                 "raspberrypi,bcm2835-firmware") != 1 ||
      raspi4b_bus_dtb_compatible(fdt, node,
                                 "raspberrypi,firmware-gpio") != 1 ||
      dtb_next_compatible(fdt, node, "raspberrypi,firmware-gpio") !=
      DTB_ERR_NOTFOUND || raspi4b_bus_dtb_available(fdt, node) < 0)
    {
      return -ENODEV;
    }
  int length;
  const void *p = dtb_property(fdt, node, "gpio-controller", &length);
  uint32_t cells;
  if (p == NULL || length != 0 ||
      raspi4b_bus_dtb_u32(fdt, node, "#gpio-cells", &cells) < 0 || cells != 2u)
    {
      return -EINVAL;
    }
  r->firmware_gpio_node = node;
  return 0;
}

static int child(const void *fdt, int parent,
                 struct raspi4b_bt_resources_s *r)
{
  int node = dtb_first_child(fdt, parent);
  if (node < 0 || dtb_next_child(fdt, node) != DTB_ERR_NOTFOUND)
    {
      return -ENODEV;
    }
  int ret = raspi4b_bus_dtb_available(fdt, node);
  if (raspi4b_bus_dtb_compatible(fdt, node, "brcm,bcm43438-bt") != 1)
    {
      return -ENODEV;
    }
  if (ret < 0)
    {
      return ret;
    }
  uint32_t speed;
  int length;
  const void *p = dtb_property(fdt, node, "max-speed", &length);
  if (p == NULL || length != 4 ||
      raspi4b_bus_dtb_be32(p) != 230400u)
    {
      return !length ? -ENODEV : -EINVAL;
    }
  speed = raspi4b_bus_dtb_be32(p);
  p = dtb_property(fdt, node, "shutdown-gpios", &length);
  if (p == NULL || length != 12 ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p)) !=
      r->firmware_gpio_node || raspi4b_bus_dtb_be32(p + 4) != 0 ||
      raspi4b_bus_dtb_be32(p + 8) != 0)
    {
      return p == NULL && length == DTB_ERR_NOTFOUND ? -ENODEV : -EINVAL;
    }
  r->child = node;
  r->max_speed = speed;
  r->shutdown_gpio = 0;
  return 0;
}

static int console_pins(const void *fdt, int soc,
                        struct raspi4b_bt_resources_s *out)
{
  int node = dtb_path_offset(fdt, "/soc/serial@7e201000");
  if (node < 0 || dtb_parent(fdt, node) != soc ||
      raspi4b_bus_dtb_compatible(fdt, node, "arm,pl011") != 1 ||
      raspi4b_bus_dtb_compatible(fdt, node, "arm,primecell") != 1)
    {
      return -ENODEV;
    }
  int ret = raspi4b_bus_dtb_available(fdt, node);
  if (ret < 0)
    {
      return ret;
    }
  int length;
  const unsigned char *p = dtb_property(fdt, node, "pinctrl-0", &length);
  if (p == NULL || length <= 0 || length % 4 != 0 || length > 32)
    {
      return -EINVAL;
    }
  bool wanted = false;
  for (int offset = 0; offset < length; offset += 4)
    {
      int group = dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p + offset));
      int pins_length, function_length;
      const unsigned char *pins = group < 0 ? NULL :
        dtb_property(fdt, group, "brcm,pins", &pins_length);
      const unsigned char *function = group < 0 ? NULL :
        dtb_property(fdt, group, "brcm,function", &function_length);
      if (pins == NULL || function == NULL || pins_length != 8 ||
          (function_length != 4 && function_length != 8))
        {
          continue;
        }
      uint32_t first = raspi4b_bus_dtb_be32(pins);
      uint32_t second = raspi4b_bus_dtb_be32(pins + 4);
      uint32_t fn = raspi4b_bus_dtb_be32(function);
      if (first == 32u && second == 33u)
        {
          return -EBUSY;
        }
      if (first == 14u && second == 15u && fn == 4u)
        {
          wanted = true;
        }
      else if (first == 14u && second == 15u)
        {
          return -ENOTSUP;
        }
    }
  if (!wanted)
    {
      return -EINVAL;
    }
  out->console_node = node;
  out->console_pin_mask = UINT64_C(3) << 14;
  return 0;
}

int raspi4b_bt_resources(const void *fdt, unsigned int fdt_size,
                         struct raspi4b_bt_resources_s *resources)
{
  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  if (raspi4b_bus_dtb_compatible(fdt, 0, "raspberrypi,4-model-b") != 1)
    {
      return -ENODEV;
    }
  int soc = dtb_path_offset(fdt, "/soc");
  if (soc < 0 || raspi4b_bus_dtb_compatible(fdt, soc, "simple-bus") != 1)
    {
      return -ENODEV;
    }

  struct raspi4b_bt_resources_s r;
  memset(&r, 0, sizeof(r));
  int ret = raspi4b_bus_dtb_provider(fdt, UART_PATH,
                                     "brcm,bcm2835-aux-uart",
                                     UART_OFFSET, UART_SIZE, &r.node);
  if (ret < 0 || dtb_parent(fdt, r.node) != soc)
    {
      return ret < 0 ? ret : -ENODEV;
    }
  unsigned long long address, size;
  if (dtb_translate_reg(fdt, r.node, 0, &address, &size) < 0 ||
      address != CONFIG_DEVICEIO_BASEADDR + UART_OFFSET ||
      size != UART_SIZE || dtb_reg(fdt, r.node, 1, &address, &size) !=
      DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  r.base = CONFIG_DEVICEIO_BASEADDR + UART_OFFSET;
  r.size = UART_SIZE;
  int length;
  const void *p = dtb_property(fdt, r.node, "interrupts", &length);
  if (p == NULL || length != 12 || raspi4b_bus_dtb_be32(p) != 0 ||
      raspi4b_bus_dtb_be32(p + 4) != 93u ||
      raspi4b_bus_dtb_be32(p + 8) != 4u)
    {
      return -EINVAL;
    }
  r.irq = 93;

  ret = raspi4b_bus_dtb_provider(fdt, AUX_PATH, "brcm,bcm2835-aux",
                                 AUX_OFFSET, AUX_SIZE, &r.aux_node);
  if (ret == 0)
    ret = raspi4b_bus_dtb_provider(fdt, "/soc/cprman@7e101000",
                                   "brcm,bcm2711-cprman", 0x101000u,
                                   0x2000u, &r.clock_node);
  uint32_t cells;
  if (ret == 0 &&
      (dtb_translate_reg(fdt, r.aux_node, 0, &address, &size) < 0 ||
       address != CONFIG_DEVICEIO_BASEADDR + AUX_OFFSET || size != AUX_SIZE ||
       raspi4b_bus_dtb_u32(fdt, r.aux_node, "#clock-cells", &cells) < 0 ||
       cells != 1u))
    {
      ret = -EINVAL;
    }
  p = dtb_property(fdt, r.aux_node, "clocks", &length);
  if (ret == 0 && (p == NULL || length != 8 ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p)) != r.clock_node ||
      raspi4b_bus_dtb_be32(p + 4) != 20u))
    {
      ret = -EINVAL;
    }
  p = dtb_property(fdt, r.node, "clocks", &length);
  if (ret == 0 && (p == NULL || length != 8 ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p)) != r.aux_node ||
      raspi4b_bus_dtb_be32(p + 4) != 0u))
    {
      ret = -EINVAL;
    }
  if (ret == 0)
    ret = firmware_gpio(fdt, soc, &r);
  if (ret == 0)
    ret = child(fdt, r.node, &r);
  if (ret < 0)
    return ret;
  r.aux_base = CONFIG_DEVICEIO_BASEADDR + AUX_OFFSET;
  r.aux_size = AUX_SIZE;

  ret = raspi4b_bus_dtb_provider(fdt, "/soc/gpio@7e200000",
                                 "brcm,bcm2711-gpio", 0x200000u, 0xb4u,
                                 &r.gpio_node);
  if (ret < 0 ||
      dtb_translate_reg(fdt, r.gpio_node, 0, &address, &size) < 0 ||
      raspi4b_bus_dtb_u32(fdt, r.gpio_node, "#gpio-cells", &cells) < 0 ||
      cells != 2u || dtb_property(fdt, r.gpio_node, "gpio-controller",
                                  &length) == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  r.gpio_base = address;
  r.gpio_size = size;
  ret = console_pins(fdt, soc, &r);
  if (ret < 0)
    {
      return ret;
    }
  struct raspi4b_bus_dtb_s bus =
    {.node = r.node, .gpio_node = r.gpio_node, .base = r.base,
     .size = r.size};
  ret = raspi4b_bus_dtb_pins(fdt, &bus, 4);
  if (ret < 0 || bus.pin_count != 4)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  for (unsigned int i = 0; i < bus.pin_count; i++)
    {
      if (bus.pins[i].pin < 30 || bus.pins[i].pin > 33 ||
          bus.pins[i].function != 2u)
        {
          return -ENOTSUP;
        }
    }
  if (bus.pin_mask != BT_PIN_MASK)
    {
      return -EINVAL;
    }
  ret = raspi4b_bus_dtb_conflicts(fdt, soc, &bus);
  if (ret < 0)
    {
      return ret;
    }
  memcpy(r.pins, bus.pins, sizeof(r.pins));
  r.pin_mask = bus.pin_mask;
  *resources = r;
  return 0;
}
