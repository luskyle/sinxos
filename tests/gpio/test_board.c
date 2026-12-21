/****************************************************************************
 * tests/gpio/test_board.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <libfdt.h>

#include "drivers/gpio/bcm2711_gpio.h"
#include "bsp/arm64/raspi4b/src/raspi4b_gpio.h"

static void *blob;
static unsigned int calls;
static unsigned int last_pin;
static bool last_value;

const char *fdt_get(void)
{
  return blob;
}

uint32_t fdt_get_size(void)
{
  return fdt_totalsize(blob);
}

static void check_gpio(struct bcm2711_gpio_s *gpio, unsigned int pin)
{
  assert((uintptr_t)gpio->base == 0xfe200000u);
  assert(gpio->size == 0x100u);
  calls++;
  last_pin = pin;
}

int bcm2711_gpio_function(struct bcm2711_gpio_s *gpio, unsigned int pin,
                          unsigned int *function)
{
  check_gpio(gpio, pin);
  *function = 3;
  return 0;
}

int bcm2711_gpio_read(struct bcm2711_gpio_s *gpio, unsigned int pin, bool *value)
{
  check_gpio(gpio, pin);
  *value = true;
  return 0;
}

int bcm2711_gpio_input(struct bcm2711_gpio_s *gpio, unsigned int pin)
{
  check_gpio(gpio, pin);
  return 0;
}

int bcm2711_gpio_output(struct bcm2711_gpio_s *gpio, unsigned int pin,
                        bool value)
{
  check_gpio(gpio, pin);
  last_value = value;
  return 0;
}

int bcm2711_gpio_write(struct bcm2711_gpio_s *gpio, unsigned int pin, bool value)
{
  check_gpio(gpio, pin);
  last_value = value;
  return 0;
}

static int node(const char *path)
{
  int offset = fdt_path_offset(blob, path);
  assert(offset >= 0);
  return offset;
}

static void set_reg(uint32_t address, uint32_t size)
{
  fdt32_t reg[] = { cpu_to_fdt32(address), cpu_to_fdt32(size) };
  assert(fdt_setprop(blob, node("/soc/gpio@7e200000"), "reg",
                     reg, sizeof(reg)) == 0);
}

int main(int argc, char **argv)
{
  fdt32_t ranges[] = { cpu_to_fdt32(0x7e200000), cpu_to_fdt32(0),
                       cpu_to_fdt32(0xfe200000), cpu_to_fdt32(0x1000) };
  FILE *input;
  void *original;
  long size;
  unsigned int function = 0;
  bool value = false;
  int gpio;

  assert(raspi4b_gpio_initialize() == -ENODEV);
  assert(argc == 2);
  input = fopen(argv[1], "rb");
  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  size = ftell(input);
  assert(size > 0);
  rewind(input);
  original = malloc((size_t)size);
  blob = malloc((size_t)size + 4096);
  assert(original != NULL && blob != NULL);
  assert(fread(original, 1, (size_t)size, input) == (size_t)size);
  assert(fclose(input) == 0);
  assert(fdt_open_into(original, blob, (int)size + 4096) == 0);
  free(original);

  assert(raspi4b_gpio_initialize() == -ENODEV);
  assert(raspi4b_gpio_read(2, &value) == -ENODEV);
  assert(raspi4b_gpio_line_function(42, &function) == -ENODEV);
  assert(raspi4b_gpio_write_line(42, true) == -ENODEV);
  assert(fdt_setprop(blob, node("/soc"), "ranges", ranges, sizeof(ranges)) == 0);
  assert(fdt_add_subnode(blob, node("/soc"), "gpio@7e200000") >= 0);
  gpio = node("/soc/gpio@7e200000");
  assert(fdt_setprop_string(blob, gpio, "compatible", "brcm,bcm2711-gpio") == 0);
  assert(fdt_setprop(blob, node("/soc/gpio@7e200000"),
                     "gpio-controller", NULL, 0) == 0);
  assert(fdt_setprop_u32(blob, node("/soc/gpio@7e200000"), "#gpio-cells", 2) == 0);
  set_reg(0x7e200000, 0x100);
  assert(raspi4b_gpio_initialize() == 0);
  assert(raspi4b_gpio_function(2, &function) == 0 && function == 3 && last_pin == 2);
  assert(raspi4b_gpio_read(27, &value) == 0 && value && last_pin == 27);
  assert(raspi4b_gpio_input(2) == 0 && last_pin == 2);
  assert(raspi4b_gpio_output(27, true) == 0 && last_pin == 27 && last_value);
  assert(raspi4b_gpio_write(27, false) == 0 && last_pin == 27 && !last_value);
  assert(raspi4b_gpio_line_function(42, &function) == 0 &&
         function == 3 && last_pin == 42);
  assert(raspi4b_gpio_write_line(42, true) == 0 &&
         last_pin == 42 && last_value);
  assert(raspi4b_gpio_line_function(42, NULL) == -EINVAL);
  assert(calls == 7);
  assert(raspi4b_gpio_read(1, &value) == -EINVAL);
  assert(raspi4b_gpio_write(28, true) == -EINVAL);
  assert(raspi4b_gpio_function(2, NULL) == -EINVAL);
  assert(raspi4b_gpio_read(2, NULL) == -EINVAL);
  assert(calls == 7);

  {
    struct bcm2711_gpio_s *controller = raspi4b_gpio_controller();
    assert(controller != NULL);
    controller->claimed = UINT64_C(1) << 27;
    set_reg(0x7e200004, 0x37);
    assert(raspi4b_gpio_initialize() == -EBUSY);
    assert((uintptr_t)controller->base == 0xfe200000u &&
           controller->size == 0x100u);
    controller->claimed = 0;
    controller->reserved = UINT64_C(1) << 57;
    assert(raspi4b_gpio_initialize() == -EBUSY);
    controller->reserved = 0;
    /* No dereference is required to reject a registered pin controller. */
    controller->pinctrl = (struct bcm2711_pinctrl_s *)controller;
    assert(raspi4b_gpio_initialize() == -EBUSY);
    assert(raspi4b_gpio_controller() == controller &&
           (uintptr_t)controller->base == 0xfe200000u);
    controller->pinctrl = NULL;
  }

  set_reg(0x7e200000, 0x37);
  assert(raspi4b_gpio_initialize() == -EINVAL);
  assert(raspi4b_gpio_controller() == NULL);
  assert(raspi4b_gpio_read(2, &value) == -ENODEV && calls == 7);
  set_reg(0x7e200004, 0x100);
  assert(raspi4b_gpio_initialize() == -EINVAL);
  set_reg(0x7e200000, 0x100);
  assert(fdt_setprop_u32(blob, node("/soc/gpio@7e200000"), "#gpio-cells", 1) == 0);
  assert(raspi4b_gpio_initialize() == -EINVAL);
  assert(fdt_setprop_u32(blob, node("/soc/gpio@7e200000"), "#gpio-cells", 2) == 0);
  assert(fdt_delprop(blob, node("/soc/gpio@7e200000"), "gpio-controller") == 0);
  assert(raspi4b_gpio_initialize() == -EINVAL);
  assert(fdt_setprop(blob, node("/soc/gpio@7e200000"),
                     "gpio-controller", NULL, 0) == 0);
  assert(fdt_setprop_string(blob, node("/soc/gpio@7e200000"),
                            "compatible", "example,other-gpio") == 0);
  assert(raspi4b_gpio_initialize() == -ENODEV);
  assert(fdt_setprop_string(blob, node("/soc/gpio@7e200000"),
                            "compatible", "brcm,bcm2711-gpio") == 0);
  assert(fdt_setprop_string(blob, node("/soc"), "status", "disabled") == 0);
  assert(raspi4b_gpio_initialize() == -ENODEV);
  assert(fdt_delprop(blob, node("/soc"), "status") == 0);
  assert(raspi4b_gpio_initialize() == 0);
  assert(raspi4b_gpio_read(2, &value) == 0 && calls == 8);

  free(blob);
  puts("BCM2711 GPIO board validation tests passed.");
  return 0;
}
