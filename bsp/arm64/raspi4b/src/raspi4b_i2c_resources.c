/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_i2c_resources.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"

#include "raspi4b_i2c_resources.h"

#define PIN_COUNT 58u
#define VPU_CLOCK 20u
#define BSC_IRQ   149u

struct bus_s
{
  unsigned int id;
  const char *path;
  uint32_t offset;
  uint32_t maximum_size;
};

static const struct bus_s g_buses[] =
{
  { 0, "/soc/i2c@7e205000", 0x205000, 0x200 },
  { 1, "/soc/i2c@7e804000", 0x804000, 0x1000 },
  { 3, "/soc/i2c@7e205600", 0x205600, 0x200 },
  { 4, "/soc/i2c@7e205800", 0x205800, 0x200 },
  { 5, "/soc/i2c@7e205a00", 0x205a00, 0x200 },
  { 6, "/soc/i2c@7e205c00", 0x205c00, 0x200 }
};

struct pair_s
{
  unsigned int bus;
  uint8_t sda;
  uint8_t function;
};

/* BCM2711 functions, as described by the board's pinctrl groups.
 * Each SDA has the following GPIO as SCL. GPIO0/1 and non-header pins are
 * described here, but this is not permission to take them from firmware.
 */
static const struct pair_s g_pairs[] =
{
  { 0, 0, 4 }, { 0, 28, 4 }, { 0, 44, 5 }, { 0, 46, 4 },
  { 1, 2, 4 }, { 1, 44, 6 }, { 1, 46, 5 },
  { 3, 2, 2 }, { 3, 4, 2 }, { 4, 6, 2 }, { 4, 8, 2 },
  { 5, 10, 2 }, { 5, 12, 2 }, { 6, 0, 2 }, { 6, 22, 2 }
};

static uint32_t be32(const unsigned char *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | p[3];
}

static int u32(const void *fdt, int node, const char *name, uint32_t *value)
{
  int length;
  const unsigned char *p = dtb_property(fdt, node, name, &length);
  if (p == NULL || length != 4)
    {
      return -EINVAL;
    }
  *value = be32(p);
  return 0;
}

static int compatible(const void *fdt, int node, const char *name)
{
  int match = -1;
  while ((match = dtb_next_compatible(fdt, match, name)) >= 0)
    {
      if (match == node)
        {
          return 1;
        }
    }
  return match == DTB_ERR_NOTFOUND ? 0 : -EINVAL;
}

static int available(const void *fdt, int node)
{
  int ret = dtb_node_available_recursive(fdt, node);
  return ret == 1 ? 0 : ret == 0 ? -ENODEV : -EINVAL;
}

static int unique_provider(const void *fdt, const char *path,
                             const char *name, uint32_t offset,
                             uint32_t minimum_size, int *result)
{
  unsigned long long address;
  unsigned long long size;
  int node = dtb_path_offset(fdt, path);
  int found = dtb_next_compatible(fdt, -1, name);
  if (node < 0 || node != found ||
      dtb_next_compatible(fdt, found, name) != DTB_ERR_NOTFOUND)
    {
      return -ENODEV;
    }
  if (available(fdt, node) < 0)
    {
      return -ENODEV;
    }
  if (dtb_translate_reg(fdt, node, 0, &address, &size) < 0 ||
      address != CONFIG_DEVICEIO_BASEADDR + (uint64_t)offset ||
      size < minimum_size ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR) ||
      dtb_reg(fdt, node, 1, &address, &size) != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  *result = node;
  return 0;
}

static int add_pin(unsigned int pin, uint64_t *mask)
{
  if (pin >= PIN_COUNT || (*mask & (UINT64_C(1) << pin)) != 0)
    {
      return -EINVAL;
    }
  *mask |= UINT64_C(1) << pin;
  return 0;
}

/* Read either legacy brcm,pins cells or generic "gpioN" string lists. */
static int leaf_pins(const void *fdt, int node, uint8_t *pins,
                       unsigned int *count, bool *legacy)
{
  int length;
  int generic_length;
  const unsigned char *p = dtb_property(fdt, node, "brcm,pins", &length);
  const char *names = dtb_property(fdt, node, "pins", &generic_length);
  uint64_t mask = 0;
  unsigned int n = 0;
  if (p != NULL && names != NULL)
    {
      return -EINVAL;
    }
  if (p == NULL && length != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  if (names == NULL && generic_length != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  if (p != NULL)
    {
      int i;
      if (length < 0 || length % 4 != 0 || length > (int)PIN_COUNT * 4)
        {
          return -EINVAL;
        }
      for (i = 0; i < length; i += 4)
        {
          unsigned int pin = be32(p + i);
          if (add_pin(pin, &mask) < 0)
            {
              return -EINVAL;
            }
          pins[n++] = pin;
        }
    }
  else if (names != NULL)
    {
      int offset = 0;
      if (generic_length < 0)
        {
          return -EINVAL;
        }
      while (offset < generic_length)
        {
          unsigned int pin = 0;
          int digits = 0;
          if (generic_length - offset < 6 ||
              memcmp(names + offset, "gpio", 4) != 0)
            {
              return -EINVAL;
            }
          offset += 4;
          while (offset < generic_length && names[offset] != '\0')
            {
              if (names[offset] < '0' || names[offset] > '9' || ++digits > 2)
                {
                  return -EINVAL;
                }
              pin = pin * 10 + names[offset++] - '0';
            }
          if (digits == 0 || offset == generic_length ||
              add_pin(pin, &mask) < 0 || n >= PIN_COUNT)
            {
              return -EINVAL;
            }
          pins[n++] = pin;
          offset++;
        }
    }
  *legacy = p != NULL;
  *count = n;
  return 0;
}

static int pin_setting(const void *fdt, int node, bool legacy,
                         unsigned int index, unsigned int count,
                         struct raspi4b_i2c_pin_s *pin)
{
  const unsigned char *p;
  int length;
  int property;
  /* Unknown electrical settings must not be silently lost by a later
   * adapter consuming this normalized configuration.
   */
  for (property = dtb_first_property(fdt, node); property >= 0;
       property = dtb_next_property(fdt, property))
    {
      static const char *allowed[] =
      {
        "brcm,pins", "brcm,function", "brcm,pull", "pins", "function",
        "bias-disable", "bias-pull-up", "bias-pull-down",
        "phandle", "linux,phandle", "status"
      };
      const char *name;
      unsigned int i;
      if (dtb_property_by_offset(fdt, property, &name, &length) == NULL)
        {
          return -EINVAL;
        }
      for (i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++)
        {
          if (strcmp(name, allowed[i]) == 0)
            {
              break;
            }
        }
      if (i == sizeof(allowed) / sizeof(allowed[0]))
        {
          return -ENOTSUP;
        }
      if ((legacy && (strcmp(name, "function") == 0 ||
                       strncmp(name, "bias-", 5) == 0)) ||
          (!legacy && strncmp(name, "brcm,", 5) == 0))
        {
          return -ENOTSUP;
        }
    }
  if (property != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  if (legacy)
    {
      uint32_t value;
      p = dtb_property(fdt, node, "brcm,function", &length);
      if (p == NULL || (length != 4 && length != (int)count * 4))
        {
          return -EINVAL;
        }
      value = be32(p + (length == 4 ? 0 : index * 4));
      if (value > 7)
        {
          return -EINVAL;
        }
      pin->function = value;
      p = dtb_property(fdt, node, "brcm,pull", &length);
      if (p == NULL)
        {
          return length == DTB_ERR_NOTFOUND ? 0 : -EINVAL;
        }
      if (length != 4 && length != (int)count * 4)
        {
          return -EINVAL;
        }
      value = be32(p + (length == 4 ? 0 : index * 4));
      if (value > 2)
        {
          return -EINVAL;
        }
      pin->pull_present = true;
      pin->pull = value == 1 ? 2 : value == 2 ? 1 : 0;
    }
  else
    {
      static const uint8_t functions[] = { 4, 5, 6, 7, 3, 2 };
      static const char *biases[] =
      {
        "bias-disable", "bias-pull-up", "bias-pull-down"
      };
      unsigned int i;
      p = dtb_property(fdt, node, "function", &length);
      if (p == NULL || length != 5 || memcmp(p, "alt", 3) != 0 ||
          p[3] < '0' || p[3] > '5' || p[4] != '\0')
        {
          return -ENOTSUP;
        }
      pin->function = functions[p[3] - '0'];
      for (i = 0; i < 3; i++)
        {
          p = dtb_property(fdt, node, biases[i], &length);
          if (p == NULL && length == DTB_ERR_NOTFOUND)
            {
              continue;
            }
          if (p == NULL || length != 0 || pin->pull_present)
            {
              return -EINVAL;
            }
          pin->pull_present = true;
          pin->pull = i;
        }
    }
  return 0;
}

/* A group is a leaf, or contains generic pin configuration leaves. */
static int pin_group(const void *fdt, int group, int gpio, uint64_t *mask,
                       struct raspi4b_i2c_resources_s *r,
                       unsigned int *configured)
{
  uint8_t pins[PIN_COUNT];
  unsigned int count;
  unsigned int i;
  bool legacy;
  int child;
  int ret;
  if (dtb_parent(fdt, group) != gpio || available(fdt, group) < 0)
    {
      return -ENOTSUP;
    }
  ret = leaf_pins(fdt, group, pins, &count, &legacy);
  if (ret < 0)
    {
      return ret;
    }
  child = dtb_first_child(fdt, group);
  if (count != 0 && child != DTB_ERR_NOTFOUND)
    {
      return -ENOTSUP;
    }
  if (count == 0 && child == DTB_ERR_NOTFOUND && r == NULL)
    {
      int length;
      const void *p = dtb_property(fdt, group, legacy ? "brcm,pins" : "pins",
                                    &length);
      /* An explicitly empty pin list on another owner is a no-op state.
       * This is distinct from an absent or malformed list. The target bus
       * must still provide exactly two legal, configured pins.
       */
      return p != NULL && length == 0 ? 0 : -EINVAL;
    }
  if (count == 0)
    {
      if (r != NULL)
        {
          int property;
          /* Inherited electrical settings need explicit implementation.
           * Known board containers only label their configuration leaves.
           */
          for (property = dtb_first_property(fdt, group); property >= 0;
               property = dtb_next_property(fdt, property))
            {
              const char *name;
              int length;
              if (dtb_property_by_offset(fdt, property, &name, &length) == NULL)
                {
                  return -EINVAL;
                }
              if (strcmp(name, "phandle") != 0 &&
                  strcmp(name, "linux,phandle") != 0 &&
                  strcmp(name, "status") != 0)
                {
                  return -ENOTSUP;
                }
            }
          if (property != DTB_ERR_NOTFOUND)
            {
              return -EINVAL;
            }
        }
      /* Do not accept an empty state as evidence of configured bus pins. */
      if (child < 0)
        {
          return -EINVAL;
        }
      for (; child >= 0; child = dtb_next_child(fdt, child))
        {
          if (available(fdt, child) < 0 ||
              dtb_first_child(fdt, child) != DTB_ERR_NOTFOUND ||
              leaf_pins(fdt, child, pins, &count, &legacy) < 0 ||
              count == 0)
            {
              return -EINVAL;
            }
          for (i = 0; i < count; i++)
            {
              if (add_pin(pins[i], mask) < 0)
                {
                  return -EINVAL;
                }
              if (r != NULL)
                {
                  struct raspi4b_i2c_pin_s *pin;
                  if (*configured >= 2)
                    {
                      return -ENOTSUP;
                    }
                  pin = &r->pins[(*configured)++];
                  pin->pin = pins[i];
                  ret = pin_setting(fdt, child, legacy, i, count, pin);
                  if (ret < 0)
                    {
                      return ret;
                    }
                }
            }
        }
      return child == DTB_ERR_NOTFOUND ? 0 : -EINVAL;
    }
  for (i = 0; i < count; i++)
    {
      if (add_pin(pins[i], mask) < 0)
        {
          return -EINVAL;
        }
      if (r != NULL)
        {
          struct raspi4b_i2c_pin_s *pin;
          if (*configured >= 2)
            {
              return -ENOTSUP;
            }
          pin = &r->pins[(*configured)++];
          pin->pin = pins[i];
          ret = pin_setting(fdt, group, legacy, i, count, pin);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  return 0;
}

static bool pinctrl_state(const char *name)
{
  const char *p;
  if (strncmp(name, "pinctrl-", 8) != 0 || name[8] == '\0')
    {
      return false;
    }
  for (p = name + 8; *p != '\0'; p++)
    {
      if (*p < '0' || *p > '9')
        {
          return false;
        }
    }
  return true;
}

static bool gpio_property(const char *name)
{
  size_t length = strlen(name);
  return strcmp(name, "gpio") == 0 || strcmp(name, "gpios") == 0 ||
         (length > 6 && strcmp(name + length - 6, "-gpios") == 0);
}

static int check_gpio_consumer(const void *fdt, int node,
                                const unsigned char *p, int length,
                                const struct raspi4b_i2c_resources_s *r,
                                uint64_t used)
{
  const void *hog;
  int hog_length;
  int offset = 0;
  if (length <= 0 || length % 4 != 0)
    {
      return -EINVAL;
    }
  hog = dtb_property(fdt, node, "gpio-hog", &hog_length);
  if (hog != NULL && hog_length != 0)
    {
      return -ENOTSUP;
    }
  if (hog == NULL && hog_length != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  while (offset < length)
    {
      uint32_t count;
      int provider = dtb_parent(fdt, node);
      if (hog == NULL)
        {
          uint32_t phandle = be32(p + offset);
          offset += 4;
          if (phandle == 0)
            {
              continue; /* Empty optional GPIO specifier. */
            }
          provider = dtb_phandle_node(fdt, phandle);
        }
      if (provider < 0 || available(fdt, provider) < 0 ||
          u32(fdt, provider, "#gpio-cells", &count) < 0 ||
          count == 0 || count > 4 || count > (unsigned int)(length - offset) / 4)
        {
          return -EINVAL;
        }
      if (provider == r->gpio_node)
        {
          unsigned int pin = be32(p + offset);
          if (count != 2 || pin >= PIN_COUNT)
            {
              return -EINVAL;
            }
          if ((used & (UINT64_C(1) << pin)) != 0)
            {
              return -EBUSY;
            }
        }
      offset += count * 4;
    }
  return 0;
}

static int check_pin_conflicts(const void *fdt,
                                const struct raspi4b_i2c_resources_s *r,
                                uint64_t used)
{
  int node = -1;
  while ((node = dtb_next_node(fdt, node, NULL)) >= 0)
    {
      int property;
      int ancestor = node;
      int ret;
      while (ancestor > 0 && dtb_parent(fdt, ancestor) > 0)
        {
          ancestor = dtb_parent(fdt, ancestor);
        }
      if (ancestor > 0)
        {
          const char *name = dtb_node_name(fdt, ancestor);
          if (name == NULL)
            {
              return -EINVAL;
            }
          if (strcmp(name, "aliases") == 0 ||
              strcmp(name, "__symbols__") == 0 ||
              strcmp(name, "__overrides__") == 0 ||
              strcmp(name, "__fixups__") == 0 ||
              strcmp(name, "__local_fixups__") == 0)
            {
              continue; /* Metadata names are not GPIO consumer bindings. */
            }
        }
      ret = available(fdt, node);
      if (node == r->node || ret == -ENODEV)
        {
          continue;
        }
      if (ret < 0)
        {
          return ret;
        }
      for (property = dtb_first_property(fdt, node); property >= 0;
           property = dtb_next_property(fdt, property))
        {
          const unsigned char *p;
          const char *name;
          int length;
          int offset;
          p = dtb_property_by_offset(fdt, property, &name, &length);
          if (p == NULL)
            {
              return -EINVAL;
            }
          if (gpio_property(name))
            {
              ret = check_gpio_consumer(fdt, node, p, length, r, used);
              if (ret < 0)
                {
                  return ret;
                }
              continue;
            }
          if (!pinctrl_state(name))
            {
              continue;
            }
          if (length < 0 || length % 4 != 0 || length > (int)PIN_COUNT * 4)
            {
              return -EINVAL;
            }
          for (offset = 0; offset < length; offset += 4)
            {
              uint64_t pins = 0;
              unsigned int count = 0;
              int group = dtb_phandle_node(fdt, be32(p + offset));
              if (group < 0)
                {
                  return -EINVAL;
                }
              if (dtb_parent(fdt, group) != r->gpio_node)
                {
                  return -ENOTSUP; /* Unknown pin provider or topology. */
                }
              ret = pin_group(fdt, group, r->gpio_node, &pins, NULL, &count);
              if (ret < 0)
                {
                  return ret;
                }
              if ((pins & used) != 0)
                {
                  return -EBUSY;
                }
            }
        }
      if (property != DTB_ERR_NOTFOUND)
        {
          return -EINVAL;
        }
    }
  return node == DTB_ERR_NOTFOUND ? 0 : -EINVAL;
}

static int check_mmio_conflicts(const void *fdt, int soc,
                                 const struct raspi4b_i2c_resources_s *r)
{
  int node;
  for (node = dtb_first_child(fdt, soc); node >= 0;
       node = dtb_next_child(fdt, node))
    {
      const void *reg;
      unsigned int index;
      int length;
      int ret = available(fdt, node);
      if (node == r->node || ret == -ENODEV)
        {
          continue;
        }
      if (ret < 0)
        {
          return ret;
        }
      reg = dtb_property(fdt, node, "reg", &length);
      if (reg == NULL && length == DTB_ERR_NOTFOUND)
        {
          continue;
        }
      if (reg == NULL || length <= 0 || length % 8 != 0)
        {
          return -EINVAL;
        }
      for (index = 0; index < (unsigned int)length / 8; index++)
        {
          unsigned long long address;
          unsigned long long size;
          if (dtb_translate_reg(fdt, node, index, &address, &size) < 0)
            {
              return -EINVAL;
            }
          if (size != 0 && address < (uint64_t)r->base + r->size &&
              (uint64_t)r->base < address + size)
            {
              return -EBUSY;
            }
        }
    }
  return node == DTB_ERR_NOTFOUND ? 0 : -EINVAL;
}

int raspi4b_i2c_resources(const void *fdt, unsigned int fdt_size,
                           unsigned int bus,
                           struct raspi4b_i2c_resources_s *resources)
{
  struct raspi4b_i2c_resources_s r = { 0 };
  const struct bus_s *selected = NULL;
  const unsigned char *p;
  unsigned long long address;
  unsigned long long size;
  unsigned int configured = 0;
  unsigned int flags;
  unsigned int i;
  uint64_t pins = 0;
  uint32_t value;
  int length;
  int offset;
  int soc;
  int ret;
  if (fdt == NULL || resources == NULL || dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }
  for (i = 0; i < sizeof(g_buses) / sizeof(g_buses[0]); i++)
    {
      if (bus == g_buses[i].id)
        {
          selected = &g_buses[i];
        }
    }
  if (selected == NULL)
    {
      return -ENOTSUP;
    }
  if (compatible(fdt, 0, "raspberrypi,4-model-b") != 1)
    {
      return -ENODEV;
    }
  r.bus = bus;
  r.node = dtb_path_offset(fdt, selected->path);
  soc = dtb_path_offset(fdt, "/soc");
  if (r.node < 0 || soc < 0 || dtb_parent(fdt, r.node) != soc ||
      compatible(fdt, r.node, "brcm,bcm2711-i2c") != 1 ||
      compatible(fdt, soc, "simple-bus") != 1)
    {
      return -ENODEV;
    }
  ret = available(fdt, r.node);
  if (ret < 0)
    {
      return ret;
    }
  if (dtb_address_cells(fdt, soc) != 1 || dtb_size_cells(fdt, soc) != 1 ||
      u32(fdt, r.node, "#address-cells", &value) < 0 || value != 1 ||
      u32(fdt, r.node, "#size-cells", &value) < 0 || value != 0 ||
      dtb_translate_reg(fdt, r.node, 0, &address, &size) < 0 ||
      address != CONFIG_DEVICEIO_BASEADDR + (uint64_t)selected->offset ||
      size < 0x20 || size > selected->maximum_size ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR))
    {
      return -EINVAL;
    }
  r.base = address;
  r.size = size;
  if (dtb_reg(fdt, r.node, 1, &address, &size) != DTB_ERR_NOTFOUND ||
      dtb_gicv2_interrupt(fdt, r.node, 0, &r.irq, &flags) < 0 ||
      r.irq != BSC_IRQ || flags != 4 ||
      dtb_gicv2_interrupt(fdt, r.node, 1, &i, &flags) != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  ret = unique_provider(fdt, "/soc/cprman@7e101000", "brcm,bcm2711-cprman",
                          0x101000, 0x2000, &r.clock_node);
  if (ret < 0)
    {
      return ret;
    }
  if (u32(fdt, r.clock_node, "#clock-cells", &value) < 0 || value != 1)
    {
      return -EINVAL;
    }
  p = dtb_property(fdt, r.node, "clocks", &length);
  if (p == NULL || length != 8 ||
      dtb_phandle_node(fdt, be32(p)) != r.clock_node ||
      be32(p + 4) != VPU_CLOCK)
    {
      return -EINVAL;
    }
  r.clock_id = VPU_CLOCK;
  p = dtb_property(fdt, r.node, "clock-frequency", &length);
  if (p == NULL && length == DTB_ERR_NOTFOUND)
    {
      r.frequency = 100000;
    }
  else if (p == NULL || length != 4 || be32(p) == 0 || be32(p) > 400000)
    {
      return -EINVAL;
    }
  else
    {
      r.frequency = be32(p);
    }
  ret = unique_provider(fdt, "/soc/gpio@7e200000", "brcm,bcm2711-gpio",
                          0x200000, 0xb4, &r.gpio_node);
  if (ret < 0)
    {
      return ret;
    }
  if (dtb_translate_reg(fdt, r.gpio_node, 0, &address, &size) < 0 ||
      u32(fdt, r.gpio_node, "#gpio-cells", &value) < 0 || value != 2)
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
  for (offset = dtb_first_property(fdt, r.node); offset >= 0;
       offset = dtb_next_property(fdt, offset))
    {
      const char *name;
      if (dtb_property_by_offset(fdt, offset, &name, &length) == NULL)
        {
          return -EINVAL;
        }
      if (pinctrl_state(name) && strcmp(name, "pinctrl-0") != 0)
        {
          return -ENOTSUP;
        }
    }
  if (offset != DTB_ERR_NOTFOUND)
    {
      return -EINVAL;
    }
  p = dtb_property(fdt, r.node, "pinctrl-names", &length);
  if (p == NULL || length != 8 || memcmp(p, "default", 8) != 0)
    {
      return -ENOTSUP;
    }
  p = dtb_property(fdt, r.node, "pinctrl-0", &length);
  if (p == NULL || length <= 0 || length % 4 != 0 || length > 8)
    {
      return -EINVAL;
    }
  for (offset = 0; offset < length; offset += 4)
    {
      int group = dtb_phandle_node(fdt, be32(p + offset));
      if (group < 0)
        {
          return -EINVAL;
        }
      ret = pin_group(fdt, group, r.gpio_node, &pins, &r, &configured);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (configured != 2)
    {
      return -EINVAL;
    }
  if (r.pins[0].pin > r.pins[1].pin)
    {
      struct raspi4b_i2c_pin_s swap = r.pins[0];
      r.pins[0] = r.pins[1];
      r.pins[1] = swap;
    }
  for (i = 0; i < sizeof(g_pairs) / sizeof(g_pairs[0]); i++)
    {
      if (g_pairs[i].bus == bus && r.pins[0].pin == g_pairs[i].sda &&
          r.pins[1].pin == g_pairs[i].sda + 1 &&
          r.pins[0].function == g_pairs[i].function &&
          r.pins[1].function == g_pairs[i].function)
        {
          break;
        }
    }
  if (i == sizeof(g_pairs) / sizeof(g_pairs[0]))
    {
      return -ENOTSUP;
    }
  ret = check_pin_conflicts(fdt, &r, pins);
  if (ret == 0)
    {
      ret = check_mmio_conflicts(fdt, soc, &r);
    }
  if (ret == 0)
    {
      *resources = r;
    }
  return ret;
}
