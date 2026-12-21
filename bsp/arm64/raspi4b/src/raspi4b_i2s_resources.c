/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2s_resources.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"
#include "raspi4b_i2s_resources.h"

#define I2S_PATH "/soc/i2s@7e203000"
#define I2S_OFFSET 0x203000u
#define I2S_SIZE 0x24u
#define PCM_CLOCK_ID 31u

struct route_s
{
  uint8_t pin[4]; /* CLK, FS, DIN, DOUT. */
  uint8_t function; /* Raw BCM2711 FSEL: ALT0=4, ALT2=6. */
};

/* BCM2711 Peripherals PCM alternate-function table. GPIO50..53 and other
 * internal/unproven routes are deliberately not admitted here.
 */
static const struct route_s g_routes[RASPI4B_I2S_ROUTE_COUNT] =
{
  { {18, 19, 20, 21}, 4 },
  { {28, 29, 30, 31}, 6 }
};

static int controller(const void *fdt, struct raspi4b_i2s_resources_s *r)
{
  int soc = dtb_path_offset(fdt, "/soc");
  int node = dtb_path_offset(fdt, I2S_PATH);
  int found = dtb_next_compatible(fdt, -1, "brcm,bcm2835-i2s");
  if (soc < 0 || node < 0 || dtb_parent(fdt, node) != soc ||
      found != node ||
      dtb_next_compatible(fdt, found, "brcm,bcm2835-i2s") !=
      DTB_ERR_NOTFOUND ||
      raspi4b_bus_dtb_compatible(fdt, soc, "simple-bus") != 1 ||
      raspi4b_bus_dtb_compatible(fdt, node, "brcm,bcm2835-i2s") != 1)
    {
      return -ENODEV;
    }
  r->node = node;
  int ret = raspi4b_bus_dtb_available(fdt, node);
  if (ret < 0)
    {
      return ret;
    }

  unsigned long long address;
  unsigned long long size;
  if (dtb_address_cells(fdt, soc) != 1 || dtb_size_cells(fdt, soc) != 1 ||
      dtb_translate_reg(fdt, node, 0, &address, &size) < 0 ||
      address != CONFIG_DEVICEIO_BASEADDR + (uint64_t)I2S_OFFSET ||
      size != I2S_SIZE ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR) ||
      dtb_reg(fdt, node, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  r->base = CONFIG_DEVICEIO_BASEADDR + I2S_OFFSET;
  r->size = I2S_SIZE;

  int length;
  const unsigned char *p = dtb_property(fdt, node, "#sound-dai-cells",
                                        &length);
  if (p != NULL && (length != 4 || raspi4b_bus_dtb_be32(p) != 0))
    {
      return -EINVAL;
    }
  return p == NULL && length != DTB_ERR_NOTFOUND ? -EINVAL : 0;
}

static int resolve_clock(const void *fdt, struct raspi4b_i2s_resources_s *r)
{
  int ret = raspi4b_bus_dtb_provider(fdt, "/soc/cprman@7e101000",
                                    "brcm,bcm2711-cprman", 0x101000u,
                                    0x2000u, &r->clock_node);
  if (ret < 0)
    {
      return ret;
    }
  uint32_t cells;
  if (raspi4b_bus_dtb_u32(fdt, r->clock_node, "#clock-cells", &cells) < 0 ||
      cells != 1u)
    {
      return -EINVAL;
    }
  int length;
  const unsigned char *p = dtb_property(fdt, r->node, "clocks", &length);
  if (p == NULL || length != 8 ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p)) != r->clock_node ||
      raspi4b_bus_dtb_be32(p + 4) != PCM_CLOCK_ID)
    {
      return -EINVAL;
    }
  r->clock_id = PCM_CLOCK_ID;
  return 0;
}

static int resolve_dma(const void *fdt, struct raspi4b_i2s_resources_s *r)
{
  int dma_length;
  int name_length;
  const unsigned char *dmas = dtb_property(fdt, r->node, "dmas",
                                           &dma_length);
  const char *names = dtb_property(fdt, r->node, "dma-names", &name_length);
  if (dmas == NULL && dma_length == DTB_ERR_NOTFOUND &&
      names == NULL && name_length == DTB_ERR_NOTFOUND)
    {
      return 0;
    }
  if (dmas == NULL || names == NULL || dma_length != 16 ||
      name_length != 6 || memcmp(names, "tx\0rx", 6) != 0)
    {
      return -EINVAL;
    }

  int node;
  int ret = raspi4b_bus_dtb_provider(fdt, "/soc/dma-controller@7e007000",
                                    "brcm,bcm2835-dma", 0x7000u, 0xb00u,
                                    &node);
  if (ret < 0)
    {
      return ret;
    }
  uint32_t cells;
  if (raspi4b_bus_dtb_u32(fdt, node, "#dma-cells", &cells) < 0 ||
      cells != 1u ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(dmas)) != node ||
      raspi4b_bus_dtb_be32(dmas + 4) != 2u ||
      dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(dmas + 8)) != node ||
      raspi4b_bus_dtb_be32(dmas + 12) != 3u)
    {
      return -EINVAL;
    }
  r->dma_node = node;
  r->dma_tx_channel = 2;
  r->dma_rx_channel = 3;
  r->dma_present = true;
  return 0;
}

static int pins(const void *fdt, struct raspi4b_i2s_resources_s *r)
{
  int ret = raspi4b_bus_dtb_provider(fdt, "/soc/gpio@7e200000",
                                    "brcm,bcm2711-gpio", 0x200000u, 0xb4u,
                                    &r->gpio_node);
  if (ret < 0)
    {
      return ret;
    }
  unsigned long long address;
  unsigned long long size;
  uint32_t cells;
  int length;
  const unsigned char *p;
  if (dtb_translate_reg(fdt, r->gpio_node, 0, &address, &size) < 0 ||
      raspi4b_bus_dtb_u32(fdt, r->gpio_node, "#gpio-cells", &cells) < 0 ||
      cells != 2u)
    {
      return -EINVAL;
    }
  r->gpio_base = address;
  r->gpio_size = size;
  p = dtb_property(fdt, r->gpio_node, "gpio-controller", &length);
  if (p == NULL || length != 0)
    {
      return -EINVAL;
    }

  struct raspi4b_bus_dtb_s bus =
    {.node = r->node, .gpio_node = r->gpio_node, .base = r->base,
     .size = r->size};
  ret = raspi4b_bus_dtb_pins(fdt, &bus, 4);
  if (ret < 0)
    {
      return ret;
    }
  if (bus.pin_count < 3 || bus.pin_count > 4)
    {
      return -EINVAL;
    }

  int route = -1;
  unsigned int mask = 0;
  struct raspi4b_bus_pin_s normalized[4];
  memset(normalized, 0, sizeof(normalized));
  for (unsigned int i = 0; i < bus.pin_count; i++)
    {
      int found_route = -1;
      unsigned int signal = 0;
      for (unsigned int candidate = 0;
           candidate < RASPI4B_I2S_ROUTE_COUNT; candidate++)
        {
          if (bus.pins[i].function != g_routes[candidate].function)
            {
              continue;
            }
          for (unsigned int role = 0; role < 4; role++)
            {
              if (bus.pins[i].pin == g_routes[candidate].pin[role])
                {
                  found_route = (int)candidate;
                  signal = 1u << role;
                  break;
                }
            }
        }
      if (found_route < 0 || (route >= 0 && route != found_route) ||
          (mask & signal) != 0)
        {
          return -ENOTSUP;
        }
      route = found_route;
      mask |= signal;
      normalized[signal == RASPI4B_I2S_SIGNAL_CLK ? 0 :
                 signal == RASPI4B_I2S_SIGNAL_FS ? 1 :
                 signal == RASPI4B_I2S_SIGNAL_DIN ? 2 : 3] =
        bus.pins[i];
    }
  if ((mask & RASPI4B_I2S_SIGNAL_CLKFS) != RASPI4B_I2S_SIGNAL_CLKFS ||
      (mask & RASPI4B_I2S_SIGNAL_DATA) == 0)
    {
      return -EINVAL;
    }

  int soc = dtb_path_offset(fdt, "/soc");
  ret = soc < 0 ? -EINVAL : raspi4b_bus_dtb_conflicts(fdt, soc, &bus);
  if (ret < 0)
    {
      return ret;
    }
  r->route = (enum raspi4b_i2s_route_e)route;
  r->signal_mask = mask;
  r->rx_supported = (mask & RASPI4B_I2S_SIGNAL_DIN) != 0;
  r->tx_supported = (mask & RASPI4B_I2S_SIGNAL_DOUT) != 0;
  memcpy(r->pins, normalized, sizeof(r->pins));
  return 0;
}

int raspi4b_i2s_resources(const void *fdt, unsigned int fdt_size,
                          struct raspi4b_i2s_resources_s *resources)
{
  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  if (raspi4b_bus_dtb_compatible(fdt, 0, "raspberrypi,4-model-b") != 1)
    {
      return -ENODEV;
    }
  struct raspi4b_i2s_resources_s r;
  memset(&r, 0, sizeof(r));
  int ret = controller(fdt, &r);
  if (ret == 0)
    {
      ret = resolve_clock(fdt, &r);
    }
  if (ret == 0)
    {
      ret = resolve_dma(fdt, &r);
    }
  if (ret == 0)
    {
      ret = pins(fdt, &r);
    }
  if (ret == 0)
    {
      *resources = r;
    }
  return ret;
}
