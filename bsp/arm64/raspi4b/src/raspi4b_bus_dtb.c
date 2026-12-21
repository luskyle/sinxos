/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_bus_dtb.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Shared read-only bus/provider/pinctrl validation, extracted from the
 * Pi 4B I2C resource validator without granting runtime resource ownership.
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/string.h"
#include "raspi4b_bus_dtb.h"

#define PIN_COUNT 58u

uint32_t raspi4b_bus_dtb_be32(const unsigned char *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | p[3];
}

int raspi4b_bus_dtb_u32(const void *fdt, int node, const char *name, uint32_t *value)
{
  int length;
  const unsigned char *p = dtb_property(fdt, node, name, &length);
  if (p == NULL || length != 4)
    {
      return -EINVAL;
    }
  *value = raspi4b_bus_dtb_be32(p);
  return 0;
}

int raspi4b_bus_dtb_compatible(const void *fdt, int node, const char *name)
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

int raspi4b_bus_dtb_available(const void *fdt, int node)
{
  int ret = dtb_node_available_recursive(fdt, node);
  return ret == 1 ? 0 : ret == 0 ? -ENODEV : -EINVAL;
}

int raspi4b_bus_dtb_provider(const void *fdt, const char *path,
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
  if (raspi4b_bus_dtb_available(fdt, node) < 0)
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
          unsigned int pin = raspi4b_bus_dtb_be32(p + i);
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
                         struct raspi4b_bus_pin_s *pin)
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
      value = raspi4b_bus_dtb_be32(p + (length == 4 ? 0 : index * 4));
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
      value = raspi4b_bus_dtb_be32(p + (length == 4 ? 0 : index * 4));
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
                       struct raspi4b_bus_dtb_s *r,
                       unsigned int *configured)
{
  uint8_t pins[PIN_COUNT];
  unsigned int count;
  unsigned int i;
  bool legacy;
  int child;
  int ret;
  if (dtb_parent(fdt, group) != gpio || raspi4b_bus_dtb_available(fdt, group) < 0)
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
       * must still provide its required legal, configured pins.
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
          if (raspi4b_bus_dtb_available(fdt, child) < 0 ||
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
                  struct raspi4b_bus_pin_s *pin;
                  if (*configured >= r->pin_capacity)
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
          struct raspi4b_bus_pin_s *pin;
          if (*configured >= r->pin_capacity)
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
                                const struct raspi4b_bus_dtb_s *r,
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
          uint32_t phandle = raspi4b_bus_dtb_be32(p + offset);
          offset += 4;
          if (phandle == 0)
            {
              continue; /* Empty optional GPIO specifier. */
            }
          provider = dtb_phandle_node(fdt, phandle);
        }
      if (provider < 0 || raspi4b_bus_dtb_available(fdt, provider) < 0 ||
          raspi4b_bus_dtb_u32(fdt, provider, "#gpio-cells", &count) < 0 ||
          count == 0 || count > 4 || count > (unsigned int)(length - offset) / 4)
        {
          return -EINVAL;
        }
      if (provider == r->gpio_node)
        {
          unsigned int pin = raspi4b_bus_dtb_be32(p + offset);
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
                                const struct raspi4b_bus_dtb_s *r,
                                uint64_t used, int first_excluded,
                                int second_excluded)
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
      ret = raspi4b_bus_dtb_available(fdt, node);
      if (node == first_excluded || node == second_excluded ||
          node == r->node || ret == -ENODEV)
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
              int group = dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p + offset));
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
                                const struct raspi4b_bus_dtb_s *r,
                                int first_excluded, int second_excluded)
{
  int node;
  for (node = dtb_first_child(fdt, soc); node >= 0;
       node = dtb_next_child(fdt, node))
    {
      const void *reg;
      unsigned int index;
      int length;
      int ret = raspi4b_bus_dtb_available(fdt, node);
      if (node == first_excluded || node == second_excluded ||
          node == r->node || ret == -ENODEV)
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
          if (size != 0 && address > UINT64_MAX - size)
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

/* Parse into a local description: a failed electrical/state validation must
 * not publish a prefix that a caller could mistake for an admitted pin set.
 */
int raspi4b_bus_dtb_pins(const void *fdt, struct raspi4b_bus_dtb_s *bus,
                        unsigned int maximum_pins)
{
  if (bus == NULL || !maximum_pins || maximum_pins > RASPI4B_BUS_MAX_PINS)
    { return -EINVAL; }
  int length, offset;
  for (offset = dtb_first_property(fdt, bus->node); offset >= 0;
       offset = dtb_next_property(fdt, offset))
    {
      const char *name;
      if (dtb_property_by_offset(fdt, offset, &name, &length) == NULL)
        { return -EINVAL; }
      if (pinctrl_state(name) && strcmp(name, "pinctrl-0") != 0)
        { return -ENOTSUP; }
    }
  if (offset != DTB_ERR_NOTFOUND) { return -EINVAL; }
  const unsigned char *names =
    dtb_property(fdt, bus->node, "pinctrl-names", &length);
  if (names == NULL || length != 8 || memcmp(names, "default", 8) != 0)
    { return -ENOTSUP; }
  struct raspi4b_bus_dtb_s parsed;
  int ret = raspi4b_bus_dtb_pins_state(fdt, bus, "pinctrl-0", &parsed,
                                       maximum_pins);
  if (ret < 0) { return ret; }
  *bus = parsed;
  return 0;
}

int raspi4b_bus_dtb_pins_state(const void *fdt,
                               const struct raspi4b_bus_dtb_s *template,
                               const char *property,
                               struct raspi4b_bus_dtb_s *result,
                               unsigned int maximum_pins)
{
  if (fdt == NULL || template == NULL || property == NULL ||
      result == NULL || maximum_pins == 0 ||
      maximum_pins > RASPI4B_BUS_MAX_PINS)
    {
      return -EINVAL;
    }
  struct raspi4b_bus_dtb_s r = *template;
  r.pin_count = 0;
  r.pin_mask = 0;
  r.pin_capacity = maximum_pins;
  memset(r.pins, 0, sizeof(r.pins));
  int length, offset;
  const unsigned char *p =
    dtb_property(fdt, r.node, property, &length);
  if (p == NULL || length <= 0 || length % 4 != 0 ||
      (unsigned int)length > maximum_pins * 4u)
    {
      return -EINVAL;
    }
  for (offset = 0; offset < length; offset += 4)
    {
      int group = dtb_phandle_node(fdt, raspi4b_bus_dtb_be32(p + offset));
      if (group < 0) { return -EINVAL; }
      int ret = pin_group(fdt, group, r.gpio_node, &r.pin_mask, &r, &r.pin_count);
      if (ret < 0) { return ret; }
    }
  *result = r;
  return 0;
}

int raspi4b_bus_dtb_conflicts(const void *fdt, int soc,
                             const struct raspi4b_bus_dtb_s *bus)
{
  return raspi4b_bus_dtb_conflicts_except(fdt, soc, bus, bus->node, -1);
}

int raspi4b_bus_dtb_conflicts_except(const void *fdt, int soc,
                                     const struct raspi4b_bus_dtb_s *bus,
                                     int first_excluded,
                                     int second_excluded)
{
  int ret = check_pin_conflicts(fdt, bus, bus->pin_mask,
                                first_excluded, second_excluded);
  return ret == 0 ?
         check_mmio_conflicts(fdt, soc, bus, first_excluded,
                              second_excluded) : ret;
}
