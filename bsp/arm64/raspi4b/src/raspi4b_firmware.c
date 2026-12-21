/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_firmware.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/errno.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "drivers/clock/firmware_clock.h"
#include "drivers/gpio/bcm2835_firmware_gpio.h"
#include "drivers/leds/gpio_led.h"
#include "drivers/regulator/regulator_gpio.h"
#include "drivers/reset/firmware_reset.h"

#include "raspi4b_firmware.h"
#include "raspi4b_firmware_internal.h"
#include "raspi4b_gpio.h"
#include "raspi4b_mailbox.h"

#define RASPI4B_FIRMWARE_EXPGPIO_NODE "/soc/firmware/gpio"

enum regulator_slot_e
{
  REGULATOR_SD_IO = 0,
  REGULATOR_SD_VCC,
  REGULATOR_CAM1,
  REGULATOR_3V3,
  REGULATOR_5V0,
  REGULATOR_SLOT_COUNT
};

struct raspi4b_firmware_state_s
{
  struct bcm2835_firmware_gpio_s gpio;
  struct firmware_clock_s clock;
  struct firmware_reset_s reset;
  struct gpio_led_s leds[2];
  unsigned int led_count;
#ifdef CONFIG_RASPI4B_LED_CONTROL
  bool leds_claimed;
#endif
  struct regulator_gpio_s regulators[REGULATOR_SLOT_COUNT];
  unsigned int regulator_mask;
  int ready;
};

static struct raspi4b_firmware_state_s g_firmware;

static uint32_t firmware_be32(const unsigned char *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

static int firmware_node_has_compatible(const void *fdt, int node,
                                        const char *compatible)
{
  int match = -1;

  while ((match = dtb_next_compatible(fdt, match, compatible)) >= 0)
    {
      if (match == node)
        {
          return 1;
        }
    }

  return match == DTB_ERR_NOTFOUND ? 0 : match;
}

static int firmware_property_u32(const void *fdt, int node,
                                 const char *name, uint32_t *value)
{
  const unsigned char *property;
  int length;

  property = dtb_property(fdt, node, name, &length);
  if (property == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : length;
    }

  if (length != 4)
    {
      return -EINVAL;
    }

  *value = firmware_be32(property);
  return 0;
}

static int firmware_property_bool(const void *fdt, int node,
                                  const char *name, bool *present)
{
  const void *property;
  int length;

  property = dtb_property(fdt, node, name, &length);
  if (property == NULL)
    {
      if (length == DTB_ERR_NOTFOUND)
        {
          *present = false;
          return 0;
        }

      return length;
    }

  if (length != 0)
    {
      return -EINVAL;
    }

  *present = true;
  return 0;
}

static int firmware_child_compatible(const void *fdt, int parent,
                                     const char *compatible, int *result)
{
  int child;
  int found = -1;

  for (child = dtb_first_child(fdt, parent); child >= 0;
       child = dtb_next_child(fdt, child))
    {
      int match = firmware_node_has_compatible(fdt, child, compatible);

      if (match < 0)
        {
          return match;
        }

      if (match == 0)
        {
          continue;
        }

      if (dtb_node_available_recursive(fdt, child) != 1)
        {
          continue;
        }

      if (found >= 0)
        {
          return -EINVAL;
        }

      found = child;
    }

  *result = found;
  return found >= 0 ? 0 : -ENODEV;
}

static int firmware_parse_gpio_spec(const void *fdt, int node,
                                    const char *property,
                                    int firmware_gpio_node, int bcm_gpio_node,
                                    unsigned int *line, bool *active_high,
                                    bool *is_firmware)
{
  const unsigned char *data;
  uint32_t flags;
  int controller;
  int length;

  data = dtb_property(fdt, node, property, &length);
  if (data == NULL)
    {
      return length == DTB_ERR_NOTFOUND ? -ENOENT : length;
    }

  if (length != 12)
    {
      return -EINVAL;
    }

  controller = dtb_phandle_node(fdt, firmware_be32(data));
  if (controller < 0)
    {
      return controller;
    }

  *line = firmware_be32(data + 4);
  flags = firmware_be32(data + 8);
  if (flags > 1u)
    {
      return -ENOTSUP;
    }

  if (*line > 255u)
    {
      return -EINVAL;
    }

  *active_high = gpio_led_active_high(flags);

  if (controller == firmware_gpio_node)
    {
      if (*line >= BCM2835_FIRMWARE_GPIO_COUNT)
        {
          return -EINVAL;
        }

      *is_firmware = true;
      return 0;
    }

  if (controller == bcm_gpio_node)
    {
      if (*line >= 58u)
        {
          return -EINVAL;
        }

      *is_firmware = false;
      return 0;
    }

  return -ENODEV;
}

static int firmware_gpio_get_level(void *context, unsigned int gpio,
                                   bool *level)
{
  return bcm2835_firmware_gpio_get_state(context, gpio, level);
}

#ifdef CONFIG_RASPI4B_LED_CONTROL
static int firmware_gpio_set_level(void *context, unsigned int gpio,
                                   bool level)
{
  return bcm2835_firmware_gpio_set_state(context, gpio, level);
}
#endif

static int firmware_bcm_gpio_get_level(void *context, unsigned int gpio,
                                       bool *level)
{
  (void)context;
  return raspi4b_gpio_read_line(gpio, level);
}

#ifdef CONFIG_RASPI4B_LED_CONTROL
static int firmware_bcm_gpio_set_level(void *context, unsigned int gpio,
                                       bool level)
{
  (void)context;
  return raspi4b_gpio_write_line(gpio, level);
}
#endif

static int firmware_parse_leds(const void *fdt, int firmware_gpio_node,
                               int bcm_gpio_node)
{
  static const struct
  {
    const char *label;
    bool firmware;
  } expected[] =
    {
      { "ACT", false },
      { "PWR", true }
    };
  static const struct gpio_led_ops_s firmware_ops =
    {
      firmware_gpio_get_level,
#ifdef CONFIG_RASPI4B_LED_CONTROL
      firmware_gpio_set_level
#else
      NULL
#endif
    };
  static const struct gpio_led_ops_s bcm_ops =
    {
      firmware_bcm_gpio_get_level,
#ifdef CONFIG_RASPI4B_LED_CONTROL
      firmware_bcm_gpio_set_level
#else
      NULL
#endif
    };
  const char *label;
  int leds;
  int child;
  int length;
  unsigned int i;

  leds = dtb_path_offset(fdt, "/leds");
  if (leds < 0)
    {
      return leds;
    }

  if (firmware_node_has_compatible(fdt, leds, "gpio-leds") != 1 ||
      dtb_node_available_recursive(fdt, leds) != 1)
    {
      return -ENODEV;
    }

  g_firmware.led_count = 0;
  for (child = dtb_first_child(fdt, leds); child >= 0;
       child = dtb_next_child(fdt, child))
    {
      bool active_high;
      bool is_firmware;
      unsigned int line;
      int match = -1;
      int ret;

      label = dtb_property(fdt, child, "label", &length);
      if (label == NULL)
        {
          if (length == DTB_ERR_NOTFOUND)
            {
              continue;
            }

          return length;
        }

      if (length <= 1 || label[length - 1] != '\0' ||
          memchr(label, '\0', (size_t)length) != label + length - 1 ||
          dtb_node_available_recursive(fdt, child) != 1)
        {
          return -EINVAL;
        }

      for (i = 0; i < sizeof(expected) / sizeof(expected[0]); i++)
        {
          if (strcmp(label, expected[i].label) == 0)
            {
              match = (int)i;
              break;
            }
        }

      if (match < 0)
        {
          continue;
        }

      for (i = 0; i < g_firmware.led_count; i++)
        {
          if (strcmp(g_firmware.leds[i].name, label) == 0)
            {
              return -EINVAL;
            }
        }

      if (g_firmware.led_count >= 2)
        {
          return -EINVAL;
        }

      ret = firmware_parse_gpio_spec(fdt, child, "gpios",
                                     firmware_gpio_node, bcm_gpio_node,
                                     &line, &active_high, &is_firmware);
      if (ret < 0 || is_firmware != expected[match].firmware)
        {
          return ret < 0 ? ret : -EINVAL;
        }

      g_firmware.leds[g_firmware.led_count].name = label;
      g_firmware.leds[g_firmware.led_count].gpio = line;
      g_firmware.leds[g_firmware.led_count].active_high = active_high;
      g_firmware.leds[g_firmware.led_count].ops =
        is_firmware ? &firmware_ops : &bcm_ops;
      g_firmware.leds[g_firmware.led_count].context =
        is_firmware ? &g_firmware.gpio : NULL;
      g_firmware.led_count++;
    }

  return g_firmware.led_count == 2 ? 0 : -ENODEV;
}

static int firmware_parse_regulator(const void *fdt, const char *path,
                                    int firmware_gpio_node, int bcm_gpio_node,
                                    bool required,
                                    struct regulator_gpio_s *regulator)
{
  const char *name;
  const unsigned char *states;
  uint32_t max_uv;
  uint32_t min_uv;
  uint32_t value;
  bool always_on;
  bool boot_on;
  bool enable_high;
  bool gpio_regulator;
  bool has_gpio;
  bool active_high;
  bool spec_active_high;
  bool spec_firmware;
  bool is_firmware;
  unsigned int count;
  unsigned int i;
  unsigned int line;
  int node;
  int length;
  int ret;

  node = dtb_path_offset(fdt, path);
  if (node < 0)
    {
      return required ? node : -ENOENT;
    }

  if (dtb_node_available_recursive(fdt, node) != 1)
    {
      return required ? -ENODEV : -ENOENT;
    }

  ret = firmware_node_has_compatible(fdt, node, "regulator-fixed");
  if (ret < 0)
    {
      return ret;
    }

  gpio_regulator = ret == 0;
  if (gpio_regulator)
    {
      ret = firmware_node_has_compatible(fdt, node, "regulator-gpio");
      if (ret != 1)
        {
          return ret < 0 ? ret : -ENOTSUP;
        }
    }

  memset(regulator, 0, sizeof(*regulator));
  regulator->fixed_microvolts = 0;

  name = dtb_property(fdt, node, "regulator-name", &length);
  if (name == NULL || length <= 1 || name[length - 1] != '\0' ||
      memchr(name, '\0', (size_t)length) != name + length - 1)
    {
      return name == NULL && length == DTB_ERR_NOTFOUND ? -EINVAL : -EINVAL;
    }

  ret = firmware_property_bool(fdt, node, "regulator-always-on", &always_on);
  if (ret < 0)
    {
      return ret;
    }

  ret = firmware_property_bool(fdt, node, "regulator-boot-on", &boot_on);
  if (ret < 0)
    {
      return ret;
    }

  regulator->always_on = always_on;
  regulator->boot_on = boot_on;

  if (!gpio_regulator)
    {
      ret = firmware_property_u32(fdt, node, "regulator-min-microvolt",
                                  &min_uv);
      if (ret == -ENOENT)
        {
          min_uv = 0;
          ret = firmware_property_u32(fdt, node, "regulator-max-microvolt",
                                      &max_uv);
          if (ret != -ENOENT)
            {
              return ret < 0 ? ret : -EINVAL;
            }

          max_uv = 0;
        }
      else
        {
          if (ret < 0)
            {
              return ret;
            }

          ret = firmware_property_u32(fdt, node, "regulator-max-microvolt",
                                      &max_uv);
          if (ret < 0 || min_uv == 0 || max_uv < min_uv)
            {
              return ret < 0 ? ret : -EINVAL;
            }
        }

      regulator->fixed_microvolts = min_uv;

      ret = firmware_property_bool(fdt, node, "enable-active-high",
                                   &enable_high);
      if (ret < 0)
        {
          return ret;
        }

      active_high = enable_high;
    }
  else
    {
      active_high = true;
    }

  ret = firmware_parse_gpio_spec(fdt, node, "gpios",
                                 firmware_gpio_node, bcm_gpio_node,
                                 &line, &spec_active_high, &spec_firmware);
  if (ret == -ENOENT)
    {
      ret = firmware_parse_gpio_spec(fdt, node, "gpio",
                                     firmware_gpio_node, bcm_gpio_node,
                                     &line, &spec_active_high,
                                     &spec_firmware);
      if (ret == -ENOENT)
        {
          if (gpio_regulator)
            {
              return -EINVAL;
            }

          has_gpio = false;
          is_firmware = false;
        }
      else if (ret < 0)
        {
          return ret;
        }
      else
        {
          has_gpio = true;
          is_firmware = spec_firmware;
        }
    }
  else if (ret < 0)
    {
      return ret;
    }
  else
    {
      has_gpio = true;
      is_firmware = spec_firmware;
    }

  if (gpio_regulator && has_gpio)
    {
      active_high = spec_active_high;
    }

  if (has_gpio)
    {
      if (!is_firmware)
        {
          return -ENOTSUP;
        }

      regulator->has_gpio = true;
      regulator->gpio = line;
      regulator->active_high = active_high;
      regulator->get_level = firmware_gpio_get_level;
      regulator->context = &g_firmware.gpio;
    }

  if (gpio_regulator)
    {
      states = dtb_property(fdt, node, "states", &length);
      if (states == NULL || length <= 0 || (length % 8) != 0)
        {
          return states == NULL && length == DTB_ERR_NOTFOUND ?
                 -EINVAL : -EINVAL;
        }

      count = (unsigned int)length / 8u;
      if (count == 0 || count > REGULATOR_GPIO_MAX_STATES)
        {
          return -ENOTSUP;
        }

      regulator->state_count = count;
      for (i = 0; i < count; i++)
        {
          regulator->state_voltage[i] =
            firmware_be32(states + i * 8u);
          value = firmware_be32(states + i * 8u + 4u);
          if (regulator->state_voltage[i] == 0 || value > 1u)
            {
              return -EINVAL;
            }

          regulator->state_value[i] = value;
        }
    }

  return 0;
}

int raspi4b_firmware_discover(const void *fdt, unsigned int fdt_size,
                              uintptr_t mailbox_base,
                              uint32_t mailbox_bus_address)
{
  static const char *const regulator_paths[REGULATOR_SLOT_COUNT] =
    {
      "/regulator-sd-io-1v8",
      "/regulator-sd-vcc",
      "/cam1_regulator",
      "/fixedregulator_3v3",
      "/fixedregulator_5v0"
    };
  static const bool regulator_required[REGULATOR_SLOT_COUNT] =
    {
      true, true, false, false, false
    };
  const unsigned char *property;
  uint32_t cells;
  int firmware;
  int mailbox;
  int clocks;
  int gpio;
  int reset;
  int bcm_gpio_node;
  int bcm_gpio_match = -1;
  int length;
  unsigned int i;
  int ret;

#ifdef CONFIG_RASPI4B_LED_CONTROL
  if (g_firmware.leds_claimed)
    {
      return -EBUSY;
    }
#endif
  memset(&g_firmware, 0, sizeof(g_firmware));

  if (fdt == NULL || mailbox_base == 0 || (mailbox_base & 3u) != 0 ||
      mailbox_bus_address == 0 || (mailbox_bus_address & 15u) != 0 ||
      dtb_check(fdt, fdt_size) < 0)
    {
      return -EINVAL;
    }

  mailbox = dtb_next_compatible(fdt, -1, "brcm,bcm2835-mbox");
  firmware = dtb_next_compatible(fdt, -1,
                                 "raspberrypi,bcm2835-firmware");
  if (mailbox < 0 || firmware < 0 ||
      dtb_next_compatible(fdt, mailbox, "brcm,bcm2835-mbox") !=
        DTB_ERR_NOTFOUND ||
      dtb_next_compatible(fdt, firmware,
                          "raspberrypi,bcm2835-firmware") !=
        DTB_ERR_NOTFOUND ||
      dtb_node_available_recursive(fdt, mailbox) != 1 ||
      dtb_node_available_recursive(fdt, firmware) != 1)
    {
      return -ENODEV;
    }

  property = dtb_property(fdt, firmware, "mboxes", &length);
  if (property == NULL || length != 4 ||
      dtb_phandle_node(fdt, firmware_be32(property)) != mailbox)
    {
      return -EINVAL;
    }

  property = dtb_property(fdt, firmware, "dma-ranges", &length);
  if (property == NULL || length != 0)
    {
      return -ENOTSUP;
    }

  ret = firmware_child_compatible(fdt, firmware,
                                  "raspberrypi,firmware-clocks", &clocks);
  if (ret < 0)
    {
      return ret;
    }

  ret = firmware_child_compatible(fdt, firmware,
                                  "raspberrypi,firmware-gpio", &gpio);
  if (ret < 0)
    {
      return ret;
    }

  ret = firmware_child_compatible(fdt, firmware,
                                  "raspberrypi,firmware-reset", &reset);
  if (ret < 0)
    {
      return ret;
    }

  ret = firmware_property_u32(fdt, clocks, "#clock-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = firmware_property_u32(fdt, gpio, "#gpio-cells", &cells);
  if (ret < 0 || cells != 2u ||
      dtb_property(fdt, gpio, "gpio-controller", &length) == NULL ||
      length != 0)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  ret = firmware_property_u32(fdt, reset, "#reset-cells", &cells);
  if (ret < 0 || cells != 1u)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  if (dtb_node_name(fdt, gpio) == NULL ||
      dtb_node_name(fdt, clocks) == NULL ||
      dtb_node_name(fdt, reset) == NULL ||
      strcmp(dtb_node_name(fdt, gpio), "gpio") != 0 ||
      strcmp(dtb_node_name(fdt, clocks), "clocks") != 0 ||
      strcmp(dtb_node_name(fdt, reset), "reset") != 0)
    {
      return -EINVAL;
    }

  while ((bcm_gpio_match = dtb_next_compatible(fdt, bcm_gpio_match,
                                               "brcm,bcm2711-gpio")) >= 0)
    {
      if (dtb_node_available_recursive(fdt, bcm_gpio_match) == 1)
        {
          bcm_gpio_node = bcm_gpio_match;
          break;
        }
    }

  if (bcm_gpio_match < 0)
    {
      return -ENODEV;
    }

  ret = bcm2835_firmware_gpio_initialize(&g_firmware.gpio, mailbox_base,
                                        mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  ret = firmware_clock_initialize(&g_firmware.clock, mailbox_base,
                                  mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  ret = firmware_reset_initialize(&g_firmware.reset, mailbox_base,
                                  mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  ret = firmware_parse_leds(fdt, gpio, bcm_gpio_node);
  if (ret < 0)
    {
      return ret;
    }

  for (i = 0; i < REGULATOR_SLOT_COUNT; i++)
    {
      ret = firmware_parse_regulator(fdt, regulator_paths[i],
                                     gpio, bcm_gpio_node,
                                     regulator_required[i],
                                     &g_firmware.regulators[i]);
      if (ret == -ENOENT)
        {
          continue;
        }

      if (ret < 0)
        {
          return ret;
        }

      g_firmware.regulator_mask |= 1u << i;
    }

  if ((g_firmware.regulator_mask & 0x3u) != 0x3u)
    {
    return -ENODEV;
    }

  g_firmware.ready = 1;
  return 0;
}

int raspi4b_firmware_initialize(void)
{
  uintptr_t mailbox_base;
  uint32_t mailbox_bus_address;
  int ret;

  ret = raspi4b_gpio_initialize();
  if (ret < 0)
    {
      return ret;
    }

  ret = raspi4b_mailbox_initialize(&mailbox_base, &mailbox_bus_address);
  if (ret < 0)
    {
      return ret;
    }

  return raspi4b_firmware_discover(fdt_get(), fdt_get_size(),
                                   mailbox_base, mailbox_bus_address);
}

int raspi4b_firmware_selftest(
  struct raspi4b_firmware_test_result_s *result)
{
  struct bcm2835_firmware_gpio_config_s config;
  struct raspi4b_firmware_test_result_s local;
  bool enabled;
  bool state;
  uint32_t microvolts;
  unsigned int i;
  int ret;

  if (result == NULL || !g_firmware.ready)
    {
      return result == NULL ? -EINVAL : -ENODEV;
    }

  memset(&local, 0, sizeof(local));
  for (i = 0; i < BCM2835_FIRMWARE_GPIO_COUNT; i++)
    {
      ret = bcm2835_firmware_gpio_get_state(&g_firmware.gpio, i, &state);
      if (ret < 0)
        {
          return ret;
        }

      if (state)
        {
          local.gpio_state_mask |= 1u << i;
        }

      ret = bcm2835_firmware_gpio_get_config(&g_firmware.gpio, i, &config);
      if (ret < 0)
        {
          return ret;
        }

      if (config.direction != 0)
        {
          local.gpio_config_mask |= 1u << i;
        }
    }

  ret = gpio_led_get(&g_firmware.leds[0], &local.act_led_on);
  if (ret < 0)
    {
      return ret;
    }

  ret = gpio_led_get(&g_firmware.leds[1], &local.pwr_led_on);
  if (ret < 0)
    {
      return ret;
    }

  ret = regulator_gpio_get(&g_firmware.regulators[REGULATOR_SD_IO],
                           &local.sd_io_enabled, &local.sd_io_uv);
  if (ret < 0)
    {
      return ret;
    }

  ret = regulator_gpio_get(&g_firmware.regulators[REGULATOR_SD_VCC],
                           &local.sd_vcc_enabled, &local.sd_vcc_uv);
  if (ret < 0)
    {
      return ret;
    }

  if ((local.sd_io_uv != 1800000u && local.sd_io_uv != 3300000u) ||
      !local.sd_vcc_enabled || local.sd_vcc_uv != 3300000u)
    {
      return -EIO;
    }

  for (i = 0; i < REGULATOR_SLOT_COUNT; i++)
    {
      if ((g_firmware.regulator_mask & (1u << i)) == 0)
        {
          continue;
        }

      ret = regulator_gpio_get(&g_firmware.regulators[i],
                               &enabled, &microvolts);
      if (ret < 0)
        {
          return ret;
        }

      local.regulators_checked++;
    }

  *result = local;
  return 0;
}

#ifdef CONFIG_RASPI4B_LED_CONTROL
static struct gpio_led_s *led_find(unsigned int led)
{
  const char *name;
  if (led == RASPI4B_LED_ACT)
    {
      name = "ACT";
    }
  else if (led == RASPI4B_LED_PWR)
    {
      name = "PWR";
    }
  else
    {
      return NULL;
    }
  for (unsigned int i = 0; i < g_firmware.led_count; i++)
    {
      if (strcmp(g_firmware.leds[i].name, name) == 0)
        {
          return &g_firmware.leds[i];
        }
    }
  return NULL;
}

static int led_check_writable(const struct gpio_led_s *led)
{
  if (strcmp(led->name, "ACT") == 0)
    {
      unsigned int function;
      int ret = raspi4b_gpio_line_function(led->gpio, &function);
      if (ret < 0)
        {
          return ret;
        }
      return function == 1u ? 0 : -EPERM;
    }
  struct bcm2835_firmware_gpio_config_s config;
  int ret = bcm2835_firmware_gpio_get_config(&g_firmware.gpio, led->gpio,
                                             &config);
  if (ret < 0)
    {
      return ret;
    }
  return config.direction == 1u ? 0 : -EPERM;
}

int raspi4b_firmware_led_entry(unsigned int led,
                               struct gpio_led_s *entry)
{
  if (entry == NULL)
    {
      return -EINVAL;
    }
  if (!g_firmware.ready)
    {
      return -ENODEV;
    }
  struct gpio_led_s *found = led_find(led);
  if (found == NULL)
    {
      return -EINVAL;
    }
  *entry = *found;
  return 0;
}

int raspi4b_firmware_led_check_writable(const struct gpio_led_s *entry)
{
  if (entry == NULL || entry->name == NULL)
    {
      return -EINVAL;
    }
  if (!g_firmware.ready)
    {
      return -ENODEV;
    }
  if (strcmp(entry->name, "ACT") != 0 && strcmp(entry->name, "PWR") != 0)
    {
      return -EINVAL;
    }
  return led_check_writable(entry);
}

int raspi4b_firmware_leds_claim(void)
{
  if (!g_firmware.ready)
    {
      return -ENODEV;
    }
  if (g_firmware.leds_claimed)
    {
      return -EBUSY;
    }
  g_firmware.leds_claimed = true;
  return 0;
}

void raspi4b_firmware_leds_release(void)
{
  if (g_firmware.ready)
    {
      g_firmware.leds_claimed = false;
    }
}
#endif
