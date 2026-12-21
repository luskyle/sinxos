/****************************************************************************
 * tests/i2c/test_board.c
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

#include "bsp/arm64/raspi4b/src/raspi4b_i2c_resources.h"

#define BUS1 "/soc/i2c@7e804000"
#define GPIO "/soc/gpio@7e200000"
#define CPRMAN "/soc/cprman@7e101000"
#define I2C0 "/soc/i2c@7e205000"
#define MUX "/soc/i2c0mux"

static unsigned char buffer[262144] __attribute__((aligned(8)));
static unsigned char before[sizeof(buffer)];
static void *fixture;
static unsigned int cases;

static int node(const char *path)
{
  int result = fdt_path_offset(buffer, path);
  assert(result >= 0);
  return result;
}

static void reset(void)
{
  memset(buffer, 0, sizeof(buffer));
  assert(fdt_open_into(fixture, buffer, sizeof(buffer)) == 0);
}

static void cells(const char *path, const char *name,
                    const uint32_t *values, unsigned int count)
{
  fdt32_t encoded[16];
  unsigned int i;
  assert(count <= 16);
  for (i = 0; i < count; i++)
    {
      encoded[i] = cpu_to_fdt32(values[i]);
    }
  assert(fdt_setprop(buffer, node(path), name, encoded, count * 4) == 0);
}

static void one(const char *path, const char *name, uint32_t value)
{
  cells(path, name, &value, 1);
}

static void string(const char *path, const char *name, const char *value)
{
  assert(fdt_setprop_string(buffer, node(path), name, value) == 0);
}

static void reference(const char *path, const char *name, const char *target)
{
  uint32_t phandle = fdt_get_phandle(buffer, node(target));
  assert(phandle != 0);
  one(path, name, phandle);
}

static struct raspi4b_i2c_resources_s discover(unsigned int bus, int expected)
{
  struct raspi4b_i2c_resources_s result;
  struct raspi4b_i2c_resources_s original;
  int ret;
  memset(&result, 0xaa, sizeof(result));
  original = result;
  memcpy(before, buffer, sizeof(buffer));
  ret = raspi4b_i2c_resources(buffer, sizeof(buffer), bus, &result);
  if (ret != expected)
    {
      fprintf(stderr, "case=%u bus=%u expected=%d got=%d\n",
               cases, bus, expected, ret);
    }
  assert(ret == expected);
  assert(memcmp(before, buffer, sizeof(buffer)) == 0);
  if (ret < 0)
    {
      assert(memcmp(&result, &original, sizeof(result)) == 0);
    }
  cases++;
  return result;
}

static struct raspi4b_i2c_resources_s discover_mux(
  unsigned int channel, int expected)
{
  struct raspi4b_i2c_resources_s result;
  struct raspi4b_i2c_resources_s original;
  memset(&result, 0xaa, sizeof(result));
  original = result;
  memcpy(before, buffer, sizeof(buffer));
  int ret = raspi4b_i2c0mux_resources(buffer, sizeof(buffer), channel,
                                      &result);
  if (ret != expected)
    {
      fprintf(stderr, "case=%u mux-channel=%u expected=%d got=%d\n",
              cases, channel, expected, ret);
    }
  assert(ret == expected);
  assert(memcmp(before, buffer, sizeof(buffer)) == 0);
  if (ret < 0)
    {
      assert(memcmp(&result, &original, sizeof(result)) == 0);
    }
  cases++;
  return result;
}

static void normal(void)
{
  static const unsigned int buses[] = { 0, 1, 3, 4, 5, 6 };
  static const char *paths[] =
  {
    "/soc/i2c@7e205000", BUS1, "/soc/i2c@7e205600",
    "/soc/i2c@7e205800", "/soc/i2c@7e205a00", "/soc/i2c@7e205c00"
  };
  static const uintptr_t bases[] =
  {
    0xfe205000, 0xfe804000, 0xfe205600, 0xfe205800, 0xfe205a00, 0xfe205c00
  };
  static const uint8_t sda[] = { 0, 2, 4, 8, 12, 22 };
  unsigned int i;
  for (i = 0; i < 6; i++)
    {
      struct raspi4b_i2c_resources_s r;
      reset();
      string(paths[i], "status", "okay");
      r = discover(buses[i], 0);
      assert(r.base == bases[i] && r.irq == 149 && r.clock_id == 20 &&
             r.bus == buses[i] && r.node == node(paths[i]) &&
             r.clock_node == node(CPRMAN) && r.gpio_node == node(GPIO) &&
             r.gpio_base == 0xfe200000 && r.gpio_size == 0xb4);
      assert(r.pins[0].pin == sda[i] && r.pins[1].pin == sda[i] + 1 &&
             r.pins[0].function == (i < 2 ? 4 : 2) &&
             r.pins[1].function == r.pins[0].function &&
             r.frequency == (buses[i] == 1 ? 400000u : 100000u));
      if (buses[i] == 1)
        {
          assert(r.pins[0].pull_present && r.pins[1].pull_present &&
                 r.pins[0].pull == 1 && r.pins[1].pull == 1);
        }
      if (buses[i] == 3)
        {
          assert(r.pins[0].pull == 2 && r.pins[1].pull == 0 &&
                 r.pins[0].pull_present && r.pins[1].pull_present);
        }
      if (buses[i] == 4)
        {
          assert(r.pins[0].pull == 1 && r.pins[1].pull == 0 &&
                 r.pins[0].pull_present && r.pins[1].pull_present);
        }
      if (buses[i] == 5)
        {
          assert(r.pins[0].pull == 2 && r.pins[1].pull == 2 &&
                 r.pins[0].pull_present && r.pins[1].pull_present);
        }
      if (buses[i] == 0 || buses[i] == 6)
        {
          assert(!r.pins[0].pull_present && !r.pins[1].pull_present);
        }
    }
  reset();
  discover(2, -ENOTSUP);
  discover(100, -ENOTSUP);
  one(BUS1, "clock-frequency", 100000);
  assert(discover(1, 0).frequency == 100000);
}

static void invalid_resources(void)
{
  struct raspi4b_i2c_resources_s r;
  unsigned int i;
  assert(raspi4b_i2c_resources(NULL, sizeof(buffer), 1, &r) == -EINVAL);
  assert(raspi4b_i2c_resources(buffer, sizeof(buffer), 1, NULL) == -EINVAL);
  assert(raspi4b_i2c_resources(buffer, 8, 1, &r) == -EINVAL);
  assert(raspi4b_i2c0mux_resources(NULL, sizeof(buffer), 0, &r) == -EINVAL);
  assert(raspi4b_i2c0mux_resources(buffer, sizeof(buffer), 0, NULL) ==
         -EINVAL);
  assert(raspi4b_i2c0mux_resources(buffer, 8, 0, &r) == -EINVAL);
  for (i = 0; i < 18; i++)
    {
      reset();
      if (i == 0)
        {
          string(BUS1, "status", "disabled");
        }
      else if (i == 1)
        {
          string("/soc", "status", "disabled");
        }
      else if (i == 2)
        {
          string("/", "compatible", "raspberrypi,4-compute-module");
        }
      else if (i == 3)
        {
          cells(BUS1, "reg", (uint32_t[]){0x7e804004, 0x1000}, 2);
        }
      else if (i == 4)
        {
          cells(BUS1, "reg", (uint32_t[]){0x7e804000, 0x1c}, 2);
        }
      else if (i == 5)
        {
          cells(BUS1, "reg", (uint32_t[]){0x7e804000, 0x1004}, 2);
        }
      else if (i == 6)
        {
          cells(BUS1, "reg", (uint32_t[]){0x7e804000, 0x20, 0x7e804020, 4}, 4);
        }
      else if (i == 7)
        {
          cells(BUS1, "interrupts", (uint32_t[]){0, 116, 4}, 3);
        }
      else if (i == 8)
        {
          cells(BUS1, "interrupts", (uint32_t[]){0, 117, 1}, 3);
        }
      else if (i == 9)
        {
          cells(BUS1, "interrupts", (uint32_t[]){0, 117, 4, 0, 118, 4}, 6);
        }
      else if (i == 10)
        {
          cells(BUS1, "clocks",
                 (uint32_t[]){fdt_get_phandle(buffer, node(CPRMAN)), 19}, 2);
        }
      else if (i == 11)
        {
          one(CPRMAN, "#clock-cells", 0);
        }
      else if (i == 12)
        {
          one(BUS1, "clock-frequency", 400001);
        }
      else if (i == 13)
        {
          one(BUS1, "clock-frequency", 0);
        }
      else if (i == 14)
        {
          one(BUS1, "#address-cells", 2);
        }
      else if (i == 15)
        {
          cells(GPIO, "reg", (uint32_t[]){0x7e200000, 0xb0}, 2);
        }
      else if (i == 16)
        {
          reference(BUS1, "clocks", GPIO);
        }
      else
        {
          one(GPIO, "#gpio-cells", 3);
        }
      discover(1, i < 3 ? -ENODEV : -EINVAL);
    }
}

static void muxed_i2c0(void)
{
  reset();
  discover_mux(0, -ENODEV);
  discover_mux(1, -ENODEV);

  reset();
  string(I2C0, "status", "okay");
  discover_mux(0, -ENODEV);
  discover_mux(1, -ENODEV);

  string(I2C0, "status", "okay");
  string(MUX, "status", "okay");
  struct raspi4b_i2c_resources_s r = discover_mux(0, 0);
  assert(r.node == node(I2C0) && r.mux_node == node(MUX) &&
         r.mux_channel == 0 && r.bus == 0 && r.base == 0xfe205000 &&
         r.pins[0].pin == 0 && r.pins[1].pin == 1 &&
         r.pins[0].function == 4 && r.pins[1].function == 4);
  r = discover_mux(1, 0);
  assert(r.node == node(I2C0) && r.mux_node == node(MUX) &&
         r.mux_channel == 1 && r.bus == 0 && r.base == 0xfe205000 &&
         r.pins[0].pin == 44 && r.pins[1].pin == 45 &&
         r.pins[0].function == 5 && r.pins[1].function == 5);
  discover(0, -EBUSY);
  discover_mux(2, -EINVAL);

  reset();
  string(I2C0, "status", "okay");
  string(MUX, "status", "okay");
  string(MUX "/i2c@1", "status", "disabled");
  discover_mux(0, 0);
  discover_mux(1, -ENODEV);

  reset();
  string(MUX, "status", "okay");
  discover_mux(0, -ENODEV);
  discover_mux(1, -ENODEV);

  reset();
  string(I2C0, "status", "okay");
  string(MUX, "status", "okay");
  one(MUX, "i2c-parent", fdt_get_phandle(buffer, node(GPIO)));
  discover_mux(0, -EINVAL);

  reset();
  string(I2C0, "status", "okay");
  string(MUX, "status", "okay");
  string(MUX, "pinctrl-names", "i2c0");
  discover_mux(0, -EINVAL);

  reset();
  string(I2C0, "status", "okay");
  string(MUX, "status", "okay");
  one(MUX, "pinctrl-2", 0);
  discover_mux(0, -ENOTSUP);

  reset();
  string(I2C0, "status", "okay");
  string(MUX, "status", "okay");
  one(MUX, "pinctrl-1", 0xdeadbeefu);
  discover_mux(0, -EINVAL);

  reset();
  string(I2C0, "status", "okay");
  string(MUX, "status", "okay");
  one(MUX, "#address-cells", 2);
  discover_mux(0, -EINVAL);

  reset();
  string(I2C0, "status", "okay");
  string(MUX, "status", "okay");
  one(MUX "/i2c@1", "reg", 0);
  discover_mux(0, -EINVAL);
  discover_mux(1, -EINVAL);

  reset();
  string(I2C0, "status", "okay");
  string(MUX, "status", "okay");
  assert(fdt_del_node(buffer, node(MUX "/i2c@1")) == 0);
  discover_mux(0, -EINVAL);
  discover_mux(1, -EINVAL);

  reset();
  string(I2C0, "status", "okay");
  string(MUX, "status", "okay");
  cells(GPIO "/i2c-csi-dsi", "brcm,function", (uint32_t[]){4}, 1);
  discover_mux(1, -ENOTSUP);

  reset();
  string(I2C0, "status", "okay");
  string(MUX, "status", "okay");
  reference(BUS1, "pinctrl-0", GPIO "/i2c-csi-dsi");
  discover_mux(0, 0);
  discover_mux(1, -EBUSY);
}

static void invalid_pins(void)
{
  unsigned int i;
  for (i = 0; i < 13; i++)
    {
      int expected = -EINVAL;
      reset();
      if (i == 0)
        {
          cells(GPIO "/i2c1", "brcm,pins", (uint32_t[]){2, 2}, 2);
        }
      else if (i == 1)
        {
          cells(GPIO "/i2c1", "brcm,pins", (uint32_t[]){2, 58}, 2);
        }
      else if (i == 2)
        {
          one(GPIO "/i2c1", "brcm,function", 8);
        }
      else if (i == 3)
        {
          one(GPIO "/i2c1", "brcm,pull", 3);
        }
      else if (i == 4)
        {
          one(BUS1, "pinctrl-0", 0xdeadbeef);
        }
      else if (i == 5)
        {
          one(GPIO "/i2c1", "brcm,function", 2);
          expected = -ENOTSUP;
        }
      else if (i == 6)
        {
          one(GPIO "/i2c1", "drive-strength", 8);
          expected = -ENOTSUP;
        }
      else if (i == 7)
        {
          string(BUS1, "pinctrl-names", "sleep");
          expected = -ENOTSUP;
        }
      else if (i == 8)
        {
          assert(fdt_delprop(buffer, node(GPIO "/i2c1"), "brcm,pins") == 0);
          expected = -ENOTSUP;
        }
      else if (i == 9)
        {
          string(GPIO "/i2c1", "pins", "gpio2");
        }
      else if (i == 10)
        {
          reference(BUS1, "pinctrl-1", GPIO "/i2c3");
          expected = -ENOTSUP;
        }
      else if (i == 11)
        {
          string(GPIO "/i2c1", "status", "disabled");
          expected = -ENOTSUP;
        }
      else
        {
          cells(BUS1, "pinctrl-0",
                 (uint32_t[]){fdt_get_phandle(buffer, node(GPIO "/i2c1")),
                              fdt_get_phandle(buffer, node(GPIO "/i2c1"))}, 2);
        }
      discover(1, expected);
    }

  reset();
  string("/soc/i2c@7e205800", "status", "okay");
  assert(fdt_setprop(buffer, node(GPIO "/i2c4/pin-sda"),
                      "bias-disable", NULL, 0) == 0);
  discover(4, -EINVAL);
  reset();
  string("/soc/i2c@7e205800", "status", "okay");
  string(GPIO "/i2c4/pin-sda", "pins", "gpio999999999999");
  discover(4, -EINVAL);
  reset();
  string("/soc/i2c@7e205800", "status", "okay");
  assert(fdt_setprop(buffer, node(GPIO "/i2c4/pin-sda"),
                      "pins", "gpio8", 5) == 0); /* Missing final NUL. */
  discover(4, -EINVAL);
}

static void conflicts(void)
{
  int duplicate;
  reset();
  reference("/test-owner", "pinctrl-0", GPIO "/i2c1");
  discover(1, -EBUSY);
  string("/test-owner", "status", "disabled");
  discover(1, 0);
  reset();
  reference("/test-owner", "pinctrl-7", GPIO "/i2c1");
  discover(1, -EBUSY); /* A non-default state still reserves declared pins. */
  reset();
  reference("/test-owner", "pinctrl-0", GPIO "/i2c3");
  discover(1, 0);
  assert(fdt_setprop(buffer, node(GPIO "/i2c3"), "brcm,pins", NULL, 0) == 0);
  discover(1, 0); /* Explicitly empty state on another owner. */
  reset();
  string("/soc/i2c@7e205600", "status", "okay");
  cells(GPIO "/i2c3", "brcm,pins", (uint32_t[]){2, 3}, 2);
  discover(1, -EBUSY);

  reset();
  duplicate = fdt_add_subnode(buffer, node("/soc"), "alias@7e804010");
  assert(duplicate >= 0);
  cells("/soc/alias@7e804010", "reg", (uint32_t[]){0x7e804010, 0x20}, 2);
  discover(1, -EBUSY);
  string("/soc/alias@7e804010", "status", "disabled");
  discover(1, 0);

  reset();
  duplicate = fdt_add_subnode(buffer, node("/soc"), "other-clock@7e102000");
  assert(duplicate >= 0);
  string("/soc/other-clock@7e102000", "compatible", "brcm,bcm2711-cprman");
  discover(1, -ENODEV);

  reset();
  cells("/test-owner", "reset-gpios",
         (uint32_t[]){fdt_get_phandle(buffer, node(GPIO)), 3, 0}, 3);
  discover(1, -EBUSY);
  string("/test-owner", "status", "disabled");
  discover(1, 0);
  reset();
  cells("/test-owner", "gpio",
         (uint32_t[]){fdt_get_phandle(buffer, node(GPIO)), 27, 0}, 3);
  discover(1, 0);
  reset();
  assert(fdt_add_subnode(buffer, node(GPIO), "test-hog") >= 0);
  assert(fdt_setprop(buffer, node(GPIO "/test-hog"), "gpio-hog", NULL, 0) == 0);
  cells(GPIO "/test-hog", "gpios", (uint32_t[]){2, 0}, 2);
  discover(1, -EBUSY);
  string(GPIO "/test-hog", "status", "disabled");
  discover(1, 0);
}

static void *read_blob(const char *path)
{
  FILE *input = fopen(path, "rb");
  long size;
  void *blob;
  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  size = ftell(input);
  assert(size > 0 && (unsigned long)size < sizeof(buffer));
  rewind(input);
  blob = malloc(size);
  assert(blob != NULL);
  assert(fread(blob, 1, size, input) == (size_t)size);
  assert(fclose(input) == 0 && fdt_check_full(blob, size) == 0);
  return blob;
}

static void board_blob(const char *path)
{
  static const struct
  {
    unsigned int bus;
    const char *path;
    const char *pins;
    uint8_t sda;
    uint8_t function;
  } pairs[] =
  {
    {0, "/soc/i2c@7e205000", "i2c0if-gpio0", 0, 4},
    {0, "/soc/i2c@7e205000", "i2c0if-gpio28", 28, 4},
    {0, "/soc/i2c@7e205000", "i2c0if-gpio44", 44, 5},
    {0, "/soc/i2c@7e205000", "i2c0if-gpio46", 46, 4},
    {1, BUS1, "i2c1-gpio2", 2, 4},
    {1, BUS1, "i2c1-gpio44", 44, 6},
    {1, BUS1, "i2c1-gpio46", 46, 5},
    {3, "/soc/i2c@7e205600", "i2c3-gpio2", 2, 2},
    {3, "/soc/i2c@7e205600", "i2c3-gpio4", 4, 2},
    {4, "/soc/i2c@7e205800", "i2c4-gpio6", 6, 2},
    {4, "/soc/i2c@7e205800", "i2c4-gpio8", 8, 2},
    {5, "/soc/i2c@7e205a00", "i2c5-gpio10", 10, 2},
    {5, "/soc/i2c@7e205a00", "i2c5-gpio12", 12, 2},
    {6, "/soc/i2c@7e205c00", "i2c6-gpio0", 0, 2},
    {6, "/soc/i2c@7e205c00", "i2c6-gpio22", 22, 2}
  };
  void *saved = fixture;
  struct raspi4b_i2c_resources_s r;
  unsigned int i;
  fixture = read_blob(path);
  reset();
  discover(1, -ENODEV); /* Actual base DTB disables the bus. */
  discover_mux(0, -ENODEV);
  discover_mux(1, -ENODEV);
  string(BUS1, "status", "okay"); /* Memory-only test, never saved/applied. */
  discover(1, -EINVAL); /* Base PL011 references unresolved bt_pins = "-". */
  /* Exclude that unresolved owner in this synthetic test. Real admission
   * must inspect the firmware's final runtime DTB, with console still live.
   */
  string("/soc/serial@7e201000", "status", "disabled");
  r = discover(1, 0);
  assert(r.base == 0xfe804000 && r.size == 0x1000 && r.gpio_size == 0xb4 &&
         r.pins[0].pin == 2 && r.pins[0].pull == 1 && r.pins[1].pin == 3);
  for (i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++)
    {
      char group[128];
      reset();
      /* Synthetic host-only variants of the base DTB; never deployment
       * images or a substitute for the firmware's final runtime blob.
       */
      string("/soc/serial@7e201000", "status", "disabled");
      string(pairs[i].path, "status", "okay");
      string(pairs[i].path, "pinctrl-names", "default");
      assert(snprintf(group, sizeof(group), GPIO "/%s", pairs[i].pins) > 0);
      reference(pairs[i].path, "pinctrl-0", group);
      r = discover(pairs[i].bus, 0);
      assert(r.pins[0].pin == pairs[i].sda &&
             r.pins[1].pin == pairs[i].sda + 1 &&
             r.pins[0].function == pairs[i].function &&
             r.pins[1].function == pairs[i].function);
    }
  free(fixture);
  fixture = saved;
}

int main(int argc, char **argv)
{
  assert(argc == 2 || argc == 3);
  fixture = read_blob(argv[1]);
  normal();
  muxed_i2c0();
  invalid_resources();
  invalid_pins();
  conflicts();
  if (argc == 3)
    {
      board_blob(argv[2]);
    }
  free(fixture);
  printf("I2C board resources: %u read-only DTB cases, direct BSC controllers, "
         "clock/IRQ/MMIO, pin encodings, conflicts and unchanged outputs passed.\n",
          cases);
  return 0;
}
