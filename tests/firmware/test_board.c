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
#include "bsp/arm64/raspi4b/src/raspi4b_gpio.h"
#include "bsp/arm64/raspi4b/src/raspi4b_led.h"
#include "drivers/clock/firmware_clock.h"
#include "drivers/gpio/bcm2835_firmware_gpio.h"
#include "drivers/reset/firmware_reset.h"

static unsigned char *fixture;
static int fixture_size;
static unsigned char buffer[16384] __attribute__((aligned(8)));
static uint32_t fw_state_mask;
static uint32_t fw_direction_mask;
static bool act_level;
static unsigned int act_function;
static int fw_set_error_line;
static bool fw_drop_writes;
static unsigned int act_writes;
static unsigned int pwr_writes;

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
  config->direction = (fw_direction_mask >> line) & 1u;
  config->polarity = 0;
  config->termination_enabled = false;
  config->termination_pull_up = false;
  return 0;
}

int bcm2835_firmware_gpio_set_state(struct bcm2835_firmware_gpio_s *gpio,
                                    unsigned int line, bool state)
{
  assert(gpio != NULL && line < 8);
  pwr_writes++;
  if (fw_set_error_line == (int)line)
    {
      return -EIO;
    }
  if (!fw_drop_writes)
    {
      if (state)
        {
          fw_state_mask |= 1u << line;
        }
      else
        {
          fw_state_mask &= ~(1u << line);
        }
    }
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
  *value = act_level;
  return 0;
}

int raspi4b_gpio_line_function(unsigned int pin, unsigned int *function)
{
  assert(pin == 42 && function != NULL);
  *function = act_function;
  return 0;
}

int raspi4b_gpio_write_line(unsigned int pin, bool value)
{
  assert(pin == 42);
  act_writes++;
  if (act_function != 1u)
    {
      return -EPERM;
    }
  if (fw_set_error_line == 42)
    {
      return -EIO;
    }
  if (!fw_drop_writes)
    {
      act_level = value;
    }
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

#ifdef CONFIG_RASPI4B_LED_CONTROL
static void test_led_control(void)
{
  struct raspi4b_leds_s session;
  struct raspi4b_leds_s copy;
  bool on;

  reset_blob();
  fw_state_mask = (1u << 2) | (1u << 6);
  fw_direction_mask = 1u << 2;
  act_level = false;
  act_function = 1u;
  fw_set_error_line = -1;
  fw_drop_writes = false;
  act_writes = 0;
  pwr_writes = 0;
  assert(raspi4b_led_get(RASPI4B_LED_ACT, &on) == -ENODEV);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == 0);
  assert(raspi4b_led_get(RASPI4B_LED_ACT, NULL) == -EINVAL);
  assert(raspi4b_led_get(RASPI4B_LED_COUNT, &on) == -EINVAL);
  assert(raspi4b_led_get(RASPI4B_LED_ACT, &on) == 0 && !on);
  assert(raspi4b_led_get(RASPI4B_LED_PWR, &on) == 0 && !on);

  memset(&session, 0, sizeof(session));
  act_function = 0;
  assert(raspi4b_leds_open(&session) == -EPERM);
  act_function = 1u;
  fw_direction_mask = 0;
  assert(raspi4b_leds_open(&session) == -EPERM);
  fw_direction_mask = 1u << 2;
  assert(raspi4b_leds_open(&session) == 0 && session.active);
  memset(&copy, 0, sizeof(copy));
  assert(raspi4b_leds_open(&copy) == -EBUSY);
  assert(raspi4b_leds_open(NULL) == -EINVAL);
  assert(raspi4b_firmware_discover(buffer, sizeof(buffer),
                                   0xfe00b880u, 0xc0100000u) == -EBUSY);

  assert(raspi4b_leds_set(&session, RASPI4B_LED_ACT, true) == 0 &&
         act_level && act_writes == 1);
  assert(raspi4b_led_get(RASPI4B_LED_ACT, &on) == 0 && on);
  assert(raspi4b_leds_set(&session, RASPI4B_LED_PWR, true) == 0 &&
         (fw_state_mask & (1u << 2)) == 0 && pwr_writes == 1);
  assert(raspi4b_led_get(RASPI4B_LED_PWR, &on) == 0 && on);
  assert(raspi4b_leds_set(&session, RASPI4B_LED_COUNT, true) == -EINVAL);
  assert(raspi4b_leds_set(&copy, RASPI4B_LED_ACT, false) == -ENODEV);

  act_function = 0;
  assert(raspi4b_leds_set(&session, RASPI4B_LED_ACT, false) == -EPERM);
  act_function = 1u;
  fw_direction_mask = 0;
  assert(raspi4b_leds_set(&session, RASPI4B_LED_PWR, false) == -EPERM);
  fw_direction_mask = 1u << 2;

  fw_drop_writes = true;
  assert(raspi4b_leds_set(&session, RASPI4B_LED_ACT, false) == -EIO);
  assert(act_level);
  fw_drop_writes = false;

  fw_set_error_line = 42;
  unsigned int pwr_before = pwr_writes;
  assert(raspi4b_leds_close(&session) == -EIO && session.active);
  assert(pwr_writes == pwr_before + 1);
  fw_set_error_line = -1;
  assert(raspi4b_leds_close(&session) == 0 && !session.active);
  assert(!act_level && (fw_state_mask & (1u << 2)) != 0);
  assert(raspi4b_led_get(RASPI4B_LED_ACT, &on) == 0 && !on);
  assert(raspi4b_led_get(RASPI4B_LED_PWR, &on) == 0 && !on);
  assert(raspi4b_leds_close(&session) == -ENODEV);

  assert(raspi4b_leds_open(&session) == 0);
  assert(raspi4b_leds_close(&session) == 0);
}
#endif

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
#ifdef CONFIG_RASPI4B_LED_CONTROL
  test_led_control();
#endif
  free(fixture);
  puts("Firmware board discovery tests passed.");
  return 0;
}
