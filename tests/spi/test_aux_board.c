/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libfdt.h>
#include "bsp/arm64/raspi4b/src/raspi4b_aux_spi_resources.h"

#define SPI1 "/soc/spi@7e215080"
#define SPI2 "/soc/spi@7e2150c0"
#define GPIO "/soc/gpio@7e200000"
#define AUX "/soc/aux@7e215000"
#define CLOCK "/soc/cprman@7e101000"
#define PINS GPIO "/aux1-pins"
#define GROUP PINS "/pins-spi"
#define D0 SPI1 "/device@0"
#define D1 SPI1 "/device@1"

static unsigned char blob[262144] __attribute__((aligned(8))), before[sizeof(blob)];
static void *fixture;
static unsigned int cases;

static int node(const char *path)
{
  int n = fdt_path_offset(blob, path);
  assert(n >= 0);
  return n;
}

static void reset(void)
{
  memset(blob, 0, sizeof(blob));
  assert(!fdt_open_into(fixture, blob, sizeof(blob)));
}

static void cells(const char *path, const char *name,
                  const uint32_t *v, unsigned int n)
{
  fdt32_t b[16];
  assert(n <= 16);
  for (unsigned int i = 0; i < n; i++)
    {
      b[i] = cpu_to_fdt32(v[i]);
    }
  assert(!fdt_setprop(blob, node(path), name, b, n * 4));
}

static void one(const char *p, const char *n, uint32_t v)
{
  cells(p, n, &v, 1);
}

static void string(const char *p, const char *n, const char *v)
{
  assert(!fdt_setprop_string(blob, node(p), n, v));
}

static void raw(const char *p, const char *n, const void *v, int length)
{
  assert(!fdt_setprop(blob, node(p), n, v, length));
}

static void flag(const char *p, const char *n)
{
  assert(!fdt_setprop(blob, node(p), n, NULL, 0));
}

static void del(const char *p, const char *n)
{
  assert(!fdt_delprop(blob, node(p), n));
}

static void reference(const char *p, const char *n, const char *target)
{
  uint32_t h = fdt_get_phandle(blob, node(target));
  assert(h);
  one(p, n, h);
}

static struct raspi4b_aux_spi_resources_s discover(unsigned int bus, int expected)
{
  struct raspi4b_aux_spi_resources_s r, original;
  memset(&r, 0xaa, sizeof(r));
  original = r;
  memcpy(before, blob, sizeof(blob));
  int ret = raspi4b_aux_spi_resources(blob, sizeof(blob), bus, &r);
  if (ret != expected)
    {
      fprintf(stderr, "case=%u bus=%u expected=%d got=%d\n", cases, bus, expected, ret);
    }
  assert(ret == expected && !memcmp(before, blob, sizeof(blob)));
  if (ret < 0)
    {
      assert(!memcmp(&r, &original, sizeof(r)));
    }
  cases++;
  return r;
}

static void normal(void)
{
  reset();
  struct raspi4b_aux_spi_resources_s r = discover(1, 0);
  assert(r.node == node(SPI1) && r.aux_node == node(AUX) &&
         r.gpio_node == node(GPIO) && r.clock_node == node(CLOCK));
  assert(r.base == 0xfe215080 && r.size == 0x40 &&
         r.aux_base == 0xfe215000 && r.aux_size == 8 &&
         r.gpio_base == 0xfe200000 && r.gpio_size == 0xb4);
  assert(r.bus == 1 && r.irq == 125 && r.clock_id == 1 &&
         r.aux_enable_mask == 2 && r.num_cs == 2 &&
         r.chip_select_mask == 3 && r.device_mask == 3 &&
         r.cs_pin_mask == (UINT64_C(1) << 22) + (UINT64_C(1) << 23));
  assert(r.cs_gpios[0] == 22 && r.cs_gpios[1] == 23);
  assert(r.signal_mask == 7 &&
         r.signals[RASPI4B_AUX_SPI_MISO].pin == 19 &&
         r.signals[RASPI4B_AUX_SPI_MOSI].pin == 20 &&
         r.signals[RASPI4B_AUX_SPI_SCLK].pin == 21 &&
         r.signals[0].function == 3 && r.signals[1].function == 3 &&
         r.signals[2].function == 3 && r.signals[0].pull_present &&
         r.signals[0].pull == 0);
  assert(r.devices[0].node == node(D0) && r.devices[0].mode == 0 &&
         r.devices[0].gpio_pin == 22 &&
         r.devices[0].maximum_frequency == 1000000);
  assert(r.devices[1].node == node(D1) && r.devices[1].mode == 2 &&
         r.devices[1].gpio_pin == 23 &&
         r.devices[1].maximum_frequency == 5000000);

  /* Only one enabled child: all listed GPIOs remain available, but the
   * device mask is exactly the described subset.
   */
  reset();
  string(D1, "status", "disabled");
  r = discover(1, 0);
  assert(r.num_cs == 2 && r.chip_select_mask == 3 &&
         r.device_mask == 1 && r.devices[1].node == -1);

  reset();
  cells(SPI1, "cs-gpios", (uint32_t[])
        {fdt_get_phandle(blob, node(GPIO)), 22, 1}, 3);
  one(SPI1, "num-cs", 1);
  string(D1, "status", "disabled");
  r = discover(1, 0);
  assert(r.num_cs == 1 && r.chip_select_mask == 1 &&
         r.device_mask == 1 && r.cs_pin_mask == UINT64_C(1) << 22);

  reset();
  flag(SPI1, "spi-controller");
  one(D0, "spi-rx-bus-width", 1);
  one(D0, "spi-tx-bus-width", 1);
  r = discover(1, 0);
  assert(r.devices[0].mode == 0 && r.devices[1].mode == 2);
}

static void invalid(void)
{
  struct raspi4b_aux_spi_resources_s r;
  reset();
  assert(raspi4b_aux_spi_resources(NULL, sizeof(blob), 1, &r) == -EINVAL);
  assert(raspi4b_aux_spi_resources(blob, 8, 1, &r) == -EINVAL);
  assert(raspi4b_aux_spi_resources(blob, sizeof(blob), 1, NULL) == -EINVAL);
  discover(0, -ENOTSUP);
  discover(2, -ENOTSUP);
  discover(3, -ENOTSUP);
  for (unsigned int i = 0; i < 69; i++)
    {
      reset();
      int error = -EINVAL;
      switch (i)
        {
          case 0: string("/", "compatible", "raspberrypi,400"); error = -ENODEV; break;
          case 1: string("/soc", "status", "disabled"); error = -ENODEV; break;
          case 2: string(SPI1, "status", "disabled"); error = -ENODEV; break;
          case 3: string(SPI1, "compatible", "brcm,bcm2835-spi"); error = -ENODEV; break;
          case 4: cells(SPI1, "reg", (uint32_t[]){0x7e215084, 0x40}, 2); break;
          case 5: cells(SPI1, "reg", (uint32_t[]){0x7e215080, 0x3f}, 2); break;
          case 6: cells(SPI1, "reg", (uint32_t[]){0x7e215080, 0x40, 0x7e216000, 4}, 4); break;
          case 7: one(SPI1, "#address-cells", 2); break;
          case 8: one(SPI1, "#size-cells", 1); break;
          case 9: cells(SPI1, "interrupts", (uint32_t[]){0, 92, 4}, 3); break;
          case 10: cells(SPI1, "interrupts", (uint32_t[]){0, 93, 1}, 3); break;
          case 11: cells(SPI1, "interrupts", (uint32_t[]){0, 93, 4, 0, 93, 4}, 6); break;
          case 12: cells(SPI1, "clocks",
                         (uint32_t[]){fdt_get_phandle(blob, node(AUX)), 2}, 2); break;
          case 13: cells(SPI1, "clocks",
                         (uint32_t[]){fdt_get_phandle(blob, node(CLOCK)), 1}, 2); break;
          case 14: cells(SPI1, "clocks",
                         (uint32_t[]){fdt_get_phandle(blob, node(AUX))}, 1); break;
          case 15: string(AUX, "compatible", "brcm,bad-aux"); error = -ENODEV; break;
          case 16: string(AUX, "status", "disabled"); error = -ENODEV; break;
          case 17: cells(AUX, "reg", (uint32_t[]){0x7e215004, 8}, 2); break;
          case 18: cells(AUX, "reg", (uint32_t[]){0x7e215000, 4}, 2); break;
          case 19: one(AUX, "#clock-cells", 0); break;
          case 20: cells(AUX, "clocks",
                         (uint32_t[]){fdt_get_phandle(blob, node(CLOCK)), 19}, 2); break;
          case 21: cells(AUX, "clocks",
                         (uint32_t[]){fdt_get_phandle(blob, node(AUX)), 20}, 2); break;
          case 22: string(CLOCK, "status", "disabled"); error = -ENODEV; break;
          case 23: one(CLOCK, "#clock-cells", 0); break;
          case 24: del(SPI1, "cs-gpios"); break;
          case 25: cells(SPI1, "cs-gpios", (uint32_t[]){0, 22, 1}, 3); break;
          case 26: cells(SPI1, "cs-gpios",
                         (uint32_t[]){fdt_get_phandle(blob, node(GPIO)), 22, 0,
                                      fdt_get_phandle(blob, node(GPIO)), 23, 1}, 6); break;
          case 27: cells(SPI1, "cs-gpios",
                         (uint32_t[]){fdt_get_phandle(blob, node(GPIO)), 22, 2}, 3); break;
          case 28: cells(SPI1, "cs-gpios",
                         (uint32_t[]){fdt_get_phandle(blob, node(CLOCK)), 22, 1,
                                      fdt_get_phandle(blob, node(GPIO)), 23, 1}, 6); break;
          case 29: cells(SPI1, "cs-gpios",
                         (uint32_t[]){fdt_get_phandle(blob, node(GPIO)), 22, 1,
                                      fdt_get_phandle(blob, node(GPIO)), 22, 1}, 6); break;
          case 30: cells(SPI1, "cs-gpios",
                         (uint32_t[]){fdt_get_phandle(blob, node(GPIO)), 58, 1}, 3); break;
          case 31: one(SPI1, "num-cs", 1); break;
          case 32: one(SPI1, "num-cs", 0); break;
          case 33: cells(SPI1, "cs-gpios",
                         (uint32_t[]){fdt_get_phandle(blob, node(GPIO)), 22, 1, 0}, 4); break;
          case 34: one(D0, "spi-max-frequency", 0); break;
          case 35: del(D0, "spi-max-frequency"); break;
          case 36: del(D0, "compatible"); break;
          case 37: flag(D0, "compatible"); error = -ENODEV; break;
          case 38: one(D0, "reg", 2); break;
          case 39: one(D1, "reg", 0); break;
          case 40: flag(D0, "spi-cpha"); error = -ENOTSUP; break;
          case 41: flag(D0, "spi-lsb-first"); error = -ENOTSUP; break;
          case 42: flag(D0, "spi-cs-high"); error = -ENOTSUP; break;
          case 43: flag(D0, "spi-3wire"); error = -ENOTSUP; break;
          case 44: one(D0, "spi-rx-bus-width", 2); error = -ENOTSUP; break;
          case 45: one(D0, "spi-tx-bus-width", 0); error = -ENOTSUP; break;
          case 46: flag(D0, "spi-unknown-feature"); error = -ENOTSUP; break;
          case 47: string(D0, "status", "disabled"); string(D1, "status", "disabled");
                   error = -ENODEV; break;
          case 48: flag(SPI1, "spi-slave"); error = -ENOTSUP; break;
          case 49: flag(SPI1, "spi-unknown-feature"); error = -ENOTSUP; break;
          case 50: del(SPI1, "pinctrl-0"); break;
          case 51: string(SPI1, "pinctrl-names", "sleep"); error = -ENOTSUP; break;
          case 52: reference(SPI1, "pinctrl-1", PINS); error = -ENOTSUP; break;
          case 53: one(GROUP, "drive-strength", 8); error = -ENOTSUP; break;
          case 54: raw(GROUP, "pins", "gpio19\0gpio19\0gpio21", 21); break;
          case 55: raw(GROUP, "pins", "gpio18\0gpio20\0gpio21", 21);
                   error = -ENOTSUP; break;
          case 56: string(GROUP, "function", "alt0"); error = -ENOTSUP; break;
          case 57: raw(GROUP, "pins", "gpio19\0gpio20", 14); error = -ENOTSUP; break;
          case 58: raw(GROUP, "pins", "gpio19\0gpio20\0gpio21\0gpio22", 28);
                   error = -ENOTSUP; break;
          case 59: raw(GROUP, "pins", "gpio16\0gpio20\0gpio21", 21);
                   error = -ENOTSUP; break;
          case 60: one(GPIO, "#gpio-cells", 3); break;
          case 61: del(GPIO, "gpio-controller"); break;
          case 62: string(GPIO, "status", "disabled"); error = -ENODEV; break;
          case 63: cells(GPIO, "reg", (uint32_t[]){0x7e200004, 0xb4}, 2); break;
          case 64: cells(SPI1, "cs-gpios",
                         (uint32_t[]){fdt_get_phandle(blob, node(GPIO)), 19, 1,
                                      fdt_get_phandle(blob, node(GPIO)), 23, 1}, 6); break;
          case 65: raw(GROUP, "pins", "gpio19\0gpiox\0gpio21", 20); break;
          case 66: del(GROUP, "function"); error = -ENOTSUP; break;
          case 67: raw(GROUP, "pins", "gpio19\0gpio20\0gpio21", 20); break;
          case 68: flag(D0, "spi-cpol"); flag(D0, "spi-cpha");
                   error = -ENOTSUP; break;
          default: assert(0);
        }
      discover(1, error);
    }
}

static void conflicts(void)
{
  reset();
  reference("/test-owner", "pinctrl-1", PINS);
  discover(1, -EBUSY);
  string("/test-owner", "status", "disabled");
  discover(1, 0);

  reset();
  cells("/test-owner", "reset-gpios",
        (uint32_t[]){fdt_get_phandle(blob, node(GPIO)), 22, 1}, 3);
  discover(1, -EBUSY);
  string("/test-owner", "status", "disabled");
  discover(1, 0);

  reset();
  assert(fdt_add_subnode(blob, node("/soc"), "alias@7e215088") >= 0);
  cells("/soc/alias@7e215088", "reg", (uint32_t[]){0x7e215088, 0x20}, 2);
  discover(1, -EBUSY);
  string("/soc/alias@7e215088", "status", "disabled");
  discover(1, 0);

  reset();
  assert(fdt_add_subnode(blob, node("/soc"), "duplicate-clock") >= 0);
  string("/soc/duplicate-clock", "compatible", "brcm,bcm2711-cprman");
  discover(1, -ENODEV);
}

static void *load(const char *path)
{
  FILE *f = fopen(path, "rb");
  assert(f && !fseek(f, 0, SEEK_END));
  long n = ftell(f);
  assert(n > 0 && (size_t)n < sizeof(blob));
  rewind(f);
  void *p = malloc(n);
  assert(p && fread(p, 1, n, f) == (size_t)n && !fclose(f) &&
         !fdt_check_full(p, n));
  return p;
}

static void baseline(const char *path)
{
  void *saved = fixture;
  fixture = load(path);
  reset();
  discover(1, -ENODEV);
  string(SPI1, "status", "okay");
  discover(1, -EINVAL); /* No explicit GPIO CS/pinctrl capability yet. */
  discover(2, -ENOTSUP);
  free(fixture);
  fixture = saved;
}

int main(int argc, char **argv)
{
  assert(argc >= 2);
  fixture = load(argv[1]);
  normal();
  invalid();
  conflicts();
  if (argc > 2)
    {
      baseline(argv[2]);
    }
  free(fixture);
  printf("AUX SPI board DTB resources passed: %u read-only cases, shared AUX gate/IRQ topology, explicit GPIO CS, ALT4 route and conflicts.\n", cases);
  return 0;
}
