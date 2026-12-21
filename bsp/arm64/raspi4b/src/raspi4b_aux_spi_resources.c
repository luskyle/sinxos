/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_spi_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"
#include "raspi4b_aux_spi_resources.h"

#define AUX_BASE_OFFSET 0x215000u
#define PIN_COUNT 58u

struct route_s
{
  uint8_t bus, pin, function, signal;
};

/* Official BCM2711 peripherals table94: SPI1 data/clock use ALT4 (raw FSEL3)
 * on GPIO19..21. Native CE pins16..18 are deliberately absent because the
 * AUX controller has documented native-CS limits and this core uses GPIO CS.
 * No BCM2711 Pi 4B route is admitted for SPI2.
 */
static const struct route_s g_routes[] =
{
  {1, 19, 3, RASPI4B_AUX_SPI_MISO},
  {1, 20, 3, RASPI4B_AUX_SPI_MOSI},
  {1, 21, 3, RASPI4B_AUX_SPI_SCLK}
};

static int boolean(const void *fdt, int node, const char *name, bool *value)
{
  int length;
  const void *p = dtb_property(fdt, node, name, &length);
  if (p == NULL && length == DTB_ERR_NOTFOUND)
    {
      *value = false;
      return 0;
    }
  if (p == NULL || length != 0)
    {
      return -EINVAL;
    }
  *value = true;
  return 0;
}

static int controller_options(const void *fdt, int node)
{
  bool present;
  int ret = boolean(fdt, node, "spi-slave", &present);
  if (ret < 0)
    {
      return ret;
    }
  if (present)
    {
      return -ENOTSUP;
    }
  ret = boolean(fdt, node, "spi-controller", &present);
  if (ret < 0)
    {
      return ret;
    }
  int property;
  for (property = dtb_first_property(fdt, node); property >= 0;
       property = dtb_next_property(fdt, property))
    {
      const char *name;
      int length;
      if (dtb_property_by_offset(fdt, property, &name, &length) == NULL)
        {
          return -EINVAL;
        }
      if (strncmp(name, "spi-", 4) == 0 &&
          strcmp(name, "spi-controller") && strcmp(name, "spi-slave"))
        {
          return -ENOTSUP;
        }
    }
  return property == DTB_ERR_NOTFOUND ? 0 : -EINVAL;
}

static int chip_selects(const void *fdt,
                         struct raspi4b_aux_spi_resources_s *r)
{
  int length;
  const unsigned char *p = dtb_property(fdt, r->node, "cs-gpios", &length);
  if (p == NULL || length <= 0 || length % 12)
    {
      return -EINVAL;
    }
  unsigned int count = (unsigned int)length / 12u;
  if (count > RASPI4B_AUX_SPI_MAX_CS)
    {
      return -ENOTSUP;
    }
  int num_length;
  const unsigned char *num = dtb_property(fdt, r->node, "num-cs", &num_length);
  if (num != NULL)
    {
      if (num_length != 4 || raspi4b_bus_dtb_be32(num) != count)
        {
          return -EINVAL;
        }
    }
  else if (num_length != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  for (unsigned int i = 0; i < count; i++)
    {
      uint32_t phandle = raspi4b_bus_dtb_be32(p + i * 12u);
      uint32_t pin = raspi4b_bus_dtb_be32(p + i * 12u + 4u);
      uint32_t flags = raspi4b_bus_dtb_be32(p + i * 12u + 8u);
      if (!phandle || dtb_phandle_node(fdt, phandle) != r->gpio_node ||
          pin >= PIN_COUNT || flags != 1u ||
          (r->cs_pin_mask & (UINT64_C(1) << pin)))
        {
          return -EINVAL;
        }
      r->cs_gpios[i] = pin;
      r->cs_pin_mask |= UINT64_C(1) << pin;
    }
  r->num_cs = count;
  r->chip_select_mask = count == 32u ? UINT32_MAX : (1u << count) - 1u;
  return 0;
}

static int device(const void *fdt, int node,
                  struct raspi4b_aux_spi_resources_s *r)
{
  uint32_t cs, frequency;
  if (raspi4b_bus_dtb_u32(fdt, node, "reg", &cs) < 0 ||
      raspi4b_bus_dtb_u32(fdt, node, "spi-max-frequency", &frequency) < 0 ||
      !frequency || cs >= r->num_cs || (r->device_mask & (1u << cs)))
    {
      return -EINVAL;
    }
  int length;
  const char *names = dtb_property(fdt, node, "compatible", &length);
  if (names == NULL || length < 2 || names[length - 1] != '\0')
    {
      return -EINVAL;
    }
  for (int offset = 0; offset < length;)
    {
      if (!names[offset])
        {
          return -EINVAL;
        }
      offset += strlen(names + offset) + 1;
    }
  for (int property = dtb_first_property(fdt, node); ;)
    {
      if (property == DTB_ERR_NOTFOUND)
        {
          break;
        }
      const char *name;
      if (property < 0 ||
          dtb_property_by_offset(fdt, property, &name, &length) == NULL)
        {
          return -EINVAL;
        }
      if (strncmp(name, "spi-", 4) == 0 &&
          strcmp(name, "spi-max-frequency") &&
          strcmp(name, "spi-cpol") && strcmp(name, "spi-cpha"))
        {
          if (!strcmp(name, "spi-rx-bus-width") ||
              !strcmp(name, "spi-tx-bus-width"))
            {
              uint32_t width;
              if (raspi4b_bus_dtb_u32(fdt, node, name, &width) < 0)
                {
                  return -EINVAL;
                }
              if (width != 1)
                {
                  return -ENOTSUP;
                }
            }
          else
            {
              return -ENOTSUP;
            }
        }
      property = dtb_next_property(fdt, property);
    }
  bool cpol, cpha;
  int ret = boolean(fdt, node, "spi-cpol", &cpol);
  if (ret == 0)
    {
      ret = boolean(fdt, node, "spi-cpha", &cpha);
    }
  if (ret != 0)
    {
      return ret;
    }
  unsigned int mode = (cpol ? 2u : 0u) | (cpha ? 1u : 0u);
  if (mode & 1u)
    {
      return -ENOTSUP;
    }
  r->devices[cs] = (struct raspi4b_aux_spi_device_s)
    {node, frequency, (uint8_t)r->cs_gpios[cs], mode};
  r->device_mask |= 1u << cs;
  return 0;
}

static int routes(struct raspi4b_aux_spi_resources_s *r,
                   const struct raspi4b_bus_dtb_s *pins)
{
  if (pins->pin_count != RASPI4B_AUX_SPI_SIGNAL_COUNT)
    {
      return -ENOTSUP;
    }
  for (unsigned int p = 0; p < pins->pin_count; p++)
    {
      const struct raspi4b_bus_pin_s *pin = &pins->pins[p];
      unsigned int route;
      for (route = 0; route < sizeof(g_routes) / sizeof(g_routes[0]); route++)
        {
          const struct route_s *t = &g_routes[route];
          if (t->bus == r->bus && t->pin == pin->pin &&
              t->function == pin->function)
            {
              break;
            }
        }
      if (route == sizeof(g_routes) / sizeof(g_routes[0]))
        {
          return -ENOTSUP;
        }
      unsigned int signal = g_routes[route].signal;
      if (r->signal_mask & (1u << signal))
        {
          return -EINVAL;
        }
      r->signals[signal] = *pin;
      r->signal_mask |= 1u << signal;
    }
  return r->signal_mask == (1u << RASPI4B_AUX_SPI_SIGNAL_COUNT) - 1u ? 0 : -EINVAL;
}

int raspi4b_aux_spi_resources(const void *fdt, unsigned int fdt_size,
                               unsigned int bus,
                               struct raspi4b_aux_spi_resources_s *resources)
{
  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  if (bus == 2u)
    {
      return -ENOTSUP; /* No verified usable Pi 4B SPI2 pin route. */
    }
  if (bus != 1u)
    {
      return -ENOTSUP;
    }
  if (raspi4b_bus_dtb_compatible(fdt, 0, "raspberrypi,4-model-b") != 1)
    {
      return -ENODEV;
    }
  struct raspi4b_aux_spi_resources_s r = {.bus = bus};
  for (unsigned int i = 0; i < RASPI4B_AUX_SPI_MAX_CS; i++)
    {
      r.devices[i].node = -1;
    }
  r.node = dtb_path_offset(fdt, "/soc/spi@7e215080");
  int soc = dtb_path_offset(fdt, "/soc");
  if (r.node < 0 || soc < 0 || dtb_parent(fdt, r.node) != soc ||
      raspi4b_bus_dtb_compatible(fdt, soc, "simple-bus") != 1 ||
      raspi4b_bus_dtb_compatible(fdt, r.node, "brcm,bcm2835-aux-spi") != 1)
    {
      return -ENODEV;
    }
  int ret = raspi4b_bus_dtb_available(fdt, r.node);
  if (ret < 0)
    {
      return ret;
    }
  ret = controller_options(fdt, r.node);
  if (ret < 0)
    {
      return ret;
    }
  uint32_t value;
  unsigned long long address, size;
  if (dtb_address_cells(fdt, soc) != 1 || dtb_size_cells(fdt, soc) != 1 ||
      raspi4b_bus_dtb_u32(fdt, r.node, "#address-cells", &value) < 0 ||
      value != 1u ||
      raspi4b_bus_dtb_u32(fdt, r.node, "#size-cells", &value) < 0 ||
      value != 0u ||
      dtb_translate_reg(fdt, r.node, 0, &address, &size) < 0 ||
      address != CONFIG_DEVICEIO_BASEADDR + 0x215080u || size != 0x40u ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR) ||
      dtb_reg(fdt, r.node, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  r.base = CONFIG_DEVICEIO_BASEADDR + 0x215080u;
  r.size = 0x40u;
  unsigned int irq, flags;
  /* DT encodes GIC_SPI input93; the common helper includes the 32-line
   * SPI base and publishes interrupt ID125. Polling does not register it.
   */
  if (dtb_gicv2_interrupt(fdt, r.node, 0, &r.irq, &flags) < 0 ||
      r.irq != 125u || flags != 4u ||
      dtb_gicv2_interrupt(fdt, r.node, 1, &irq, &flags) != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  ret = raspi4b_bus_dtb_provider(fdt, "/soc/cprman@7e101000",
                                "brcm,bcm2711-cprman", 0x101000u, 0x2000u,
                                &r.clock_node);
  if (ret < 0)
    {
      return ret;
    }
  if (raspi4b_bus_dtb_u32(fdt, r.clock_node, "#clock-cells", &value) < 0 ||
      value != 1u)
    {
      return -EINVAL;
    }
  ret = raspi4b_bus_dtb_provider(fdt, "/soc/aux@7e215000",
                                "brcm,bcm2835-aux", AUX_BASE_OFFSET, 8u,
                                &r.aux_node);
  if (ret < 0)
    {
      return ret;
    }
  if (dtb_translate_reg(fdt, r.aux_node, 0, &address, &size) < 0 ||
      size != 8u ||
      raspi4b_bus_dtb_u32(fdt, r.aux_node, "#clock-cells", &value) < 0 ||
      value != 1u)
    {
      return -EINVAL;
    }
  r.aux_base = address;
  r.aux_size = size;
  int length;
  const unsigned char *p = dtb_property(fdt, r.aux_node, "clocks", &length);
  if (p == NULL || length != 8 ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p)) != r.clock_node ||
      raspi4b_bus_dtb_be32(p + 4) != 20u)
    {
      return -EINVAL;
    }
  p = dtb_property(fdt, r.node, "clocks", &length);
  if (p == NULL || length != 8 ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p)) != r.aux_node ||
      raspi4b_bus_dtb_be32(p + 4) != bus)
    {
      return -EINVAL;
    }
  r.clock_id = bus;
  r.aux_enable_mask = 1u << bus;
  ret = raspi4b_bus_dtb_provider(fdt, "/soc/gpio@7e200000",
                                "brcm,bcm2711-gpio", 0x200000u, 0xb4u,
                                &r.gpio_node);
  if (ret < 0)
    {
      return ret;
    }
  if (dtb_translate_reg(fdt, r.gpio_node, 0, &address, &size) < 0 ||
      raspi4b_bus_dtb_u32(fdt, r.gpio_node, "#gpio-cells", &value) < 0 ||
      value != 2u)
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
  ret = chip_selects(fdt, &r);
  if (ret < 0)
    {
      return ret;
    }
  int child;
  for (child = dtb_first_child(fdt, r.node); child >= 0;
       child = dtb_next_child(fdt, child))
    {
      ret = raspi4b_bus_dtb_available(fdt, child);
      if (ret == -ENODEV)
        {
          continue;
        }
      if (ret == 0)
        {
          ret = device(fdt, child, &r);
        }
      if (ret < 0)
        {
          return ret;
        }
    }
  if (child != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  if (!r.device_mask)
    {
      return -ENODEV;
    }
  struct raspi4b_bus_dtb_s pins =
    {.node = r.node, .gpio_node = r.gpio_node, .base = r.base, .size = r.size};
  ret = raspi4b_bus_dtb_pins(fdt, &pins, RASPI4B_AUX_SPI_SIGNAL_COUNT);
  if (ret == 0)
    {
      ret = routes(&r, &pins);
    }
  if (ret == 0 && (pins.pin_mask & r.cs_pin_mask))
    {
      ret = -EINVAL;
    }
  if (ret == 0)
    {
      pins.pin_mask |= r.cs_pin_mask;
      ret = raspi4b_bus_dtb_conflicts(fdt, soc, &pins);
    }
  if (ret == 0)
    {
      *resources = r;
    }
  return ret;
}
