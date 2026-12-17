/****************************************************************************
 * tests/firmware/test_board.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_firmware.h"
#include "drivers/clock/firmware_clock.h"
#include "drivers/gpio/bcm2835_firmware_gpio.h"
#include "drivers/reset/firmware_reset.h"

static unsigned char *fixture;
static int fixture_size;
static unsigned char buffer[16384] __attribute__((aligned(8)));
static uint32_t fw_state_mask;

int bcm2835_firmware_gpio_initialize(struct bcm2835_firmware_gpio_s *gpio,
                                     uintptr_t mailbox_base,
                                     uint32_t mailbox_bus_address)
{
  assert(gpio != NULL && mailbox_base == 0xfe00b880u);
  assert(mailbox_bus_address == 0xc0100000u);
  return 0;
}

int bcm2835_firmware_gpio_get_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool *state)
{
  assert(gpio != NULL && line < 8 && state != NULL);
  *state = ((fw_state_mask >> line) & 1u) != 0;
  return 0;
}

int bcm2835_firmware_gpio_get_config(
  struct bcm2835_firmware_gpio_s *gpio, unsigned int line,
  struct bcm2835_firmware_gpio_config_s *config)
{
  assert(gpio != NULL && line < 8 && config != NULL);
  config->direction = 0;
  config->polarity = 0;
  config->termination_enabled = false;
  config->termination_pull_up = false;
  return 0;
}

int firmware_clock_initialize(struct firmware_clock_s *clock,
                              uintptr_t mailbox_base,
                              uint32_t mailbox_bus_address)
{
  assert(clock != NULL && mailbox_base == 0xfe00b880u);
  assert(mailbox_bus_address == 0xc0100000u);
  return 0;
}

int firmware_reset_initialize(struct firmware_reset_s *reset,
                              uintptr_t mailbox_base,
                              uint32_t mailbox_bus_address)
{
  assert(reset != NULL && mailbox_base == 0xfe00b880u);
  assert(mailbox_bus_address == 0xc0100000u);
  return 0;
}

int raspi4b_gpio_initialize(void)
{
  return -ENOSYS;
}

int raspi4b_gpio_read_line(unsigned int pin, bool *value)
{
  assert(pin == 42 && value != NULL);
  *value = false;
  return 0;
}

int raspi4b_mailbox_initialize(uintptr_t *base, uint32_t *bus_address)
{
  (void)base;
  (void)bus_address;
  return -ENOSYS;
}

const void *fdt_get(void)
{
  return NULL;
}

unsigned int fdt_get_size(void)
{
  return 0;
}

static int node(const char *path)
{
  int result = fdt_path_offset(buffer, path);
  assert(result >= 0);
  return result;
}

static void reset_blob(void)
{
  assert(fdt_open_into(fixture, buffer, sizeof(buffer)) == 0);
}

static void set_u32(const char *path, const char *name, uint32_t value)
{
  fdt32_t cell = cpu_to_fdt32(value);
  assert(fdt_setprop(buffer, node(path), name, &cell, sizeof(cell)) == 0);
}

static void test_success(void)
{
  struct raspi4b_firmware_test_result_s result;

  reset_blob();
  fw_state_mask = (1u << 2) | (1u << 6);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == 0);
  assert(raspi4b_firmware_selftest(&result) == 0);
  assert(result.gpio_state_mask == 0x44u);
  assert(result.gpio_config_mask == 0);
  assert(!result.act_led_on);
  assert(!result.pwr_led_on);
  assert(result.sd_io_enabled && result.sd_io_uv == 3300000u);
  assert(result.sd_vcc_enabled && result.sd_vcc_uv == 3300000u);
  assert(result.regulators_checked == 5u);

  reset_blob();
  fw_state_mask = (1u << 4) | (1u << 6);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == 0);
  assert(raspi4b_firmware_selftest(&result) == 0);
  assert(result.sd_io_enabled && result.sd_io_uv == 1800000u);

  assert(raspi4b_firmware_discover(NULL, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -EINVAL);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer), 0,
                                   0xc0100000u) == -EINVAL);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0) == -EINVAL);
  assert(raspi4b_firmware_selftest(NULL) == -EINVAL);
}

static void test_rejections(void)
{
  reset_blob();
  assert(fdt_setprop_string(buffer, node("/soc/firmware"), "status",
                            "disabled") == 0);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -ENODEV);

  reset_blob();
  set_u32("/soc/firmware", "mboxes", 0xdeadbeefu);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  assert(fdt_delprop(buffer, node("/soc/firmware"), "dma-ranges") == 0);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -ENOTSUP);

  reset_blob();
  set_u32("/soc/firmware/gpio", "#gpio-cells", 1);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  assert(fdt_setprop_string(buffer, node("/soc/firmware/reset"), "status",
                            "disabled") == 0);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -ENODEV);

  reset_blob();
  assert(fdt_setprop_string(buffer, node("/leds/led-pwr"), "label",
                            "ACT") == 0);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  {
    uint32_t phandle = (uint32_t)fdt_get_phandle(buffer,
                                                 node("/soc/gpio@7e200000"));
    uint32_t gpios[] = { cpu_to_fdt32(phandle), cpu_to_fdt32(60),
                         cpu_to_fdt32(0) };
    assert(fdt_setprop(buffer, node("/leds/led-act"), "gpios", gpios,
                       sizeof(gpios)) == 0);
  }
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  {
    uint32_t phandle = (uint32_t)fdt_get_phandle(buffer,
                                                 node("/soc/firmware/gpio"));
    uint32_t gpios[] = { cpu_to_fdt32(phandle), cpu_to_fdt32(2),
                         cpu_to_fdt32(2) };
    assert(fdt_setprop(buffer, node("/leds/led-pwr"), "gpios", gpios,
                       sizeof(gpios)) == 0);
  }
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -ENOTSUP);

  reset_blob();
  {
    uint32_t states[] = { cpu_to_fdt32(1800000), cpu_to_fdt32(2),
                          cpu_to_fdt32(3300000), cpu_to_fdt32(0) };
    assert(fdt_setprop(buffer, node("/regulator-sd-io-1v8"), "states",
                       states, sizeof(states)) == 0);
  }
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  {
    uint32_t gpio = cpu_to_fdt32(0);
    assert(fdt_setprop(buffer, node("/regulator-sd-vcc"), "gpios",
                       &gpio, sizeof(gpio)) == 0);
  }
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -EINVAL);

  reset_blob();
  assert(fdt_delprop(buffer, node("/regulator-sd-io-1v8"),
                     "states") == 0);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -EINVAL);
}

int main(int argc, char **argv)
{
  FILE *input;
  long size;

  assert(argc == 2);
  input = fopen(argv[1], "rb");
  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  size = ftell(input);
  assert(size > 0 && size <= 4096);
  rewind(input);
  fixture = malloc((size_t)size);
  assert(fixture != NULL);
  assert(fread(fixture, 1, (size_t)size, input) == (size_t)size);
  assert(fclose(input) == 0);
  fixture_size = (int)size;
  assert(fdt_check_header(fixture) == 0);

  test_success();
  test_rejections();
  free(fixture);
  puts("Firmware board discovery tests passed.");
  return 0;
}
