/****************************************************************************
 * tests/gpio/test_gpio_window.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_gpio.h"
#include "bsp/arm64/raspi4b/src/raspi4b_pinctrl.h"
#include "drivers/gpio/bcm2711_gpio_internal.h"

#define GPIO "/soc/gpio@7e200000"
#define ALIAS "/soc/gpiomem"

static unsigned char buffer[262144] __attribute__((aligned(8)));
static unsigned char before[sizeof(buffer)];
static void *fixture;
static unsigned int cases;
static bool locked;

const char *fdt_get(void)
{
  return (const char *)buffer;
}

uint32_t fdt_get_size(void)
{
  return sizeof(buffer);
}

irqstate_t spin_lock_irqsave(spinlock_t *lock)
{
  assert(lock == &g_bcm2711_gpio_lock && !locked);
  locked = true;
  return 42;
}

void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags)
{
  assert(lock == &g_bcm2711_gpio_lock && locked && flags == 42);
  locked = false;
}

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

static void string(const char *path, const char *name, const char *value)
{
  assert(fdt_setprop_string(buffer, node(path), name, value) == 0);
}

static void reg(const char *path, uint32_t base, uint32_t size)
{
  cells(path, "reg", (uint32_t[]){base, size}, 2);
}

static struct raspi4b_gpio_window_s discover(int expected)
{
  struct raspi4b_gpio_window_s result;
  struct raspi4b_gpio_window_s original;
  int ret;
  memset(&result, 0xaa, sizeof(result));
  original = result;
  memcpy(before, buffer, sizeof(buffer));
  ret = raspi4b_gpio_window(buffer, sizeof(buffer), &result);
  if (ret != expected)
    {
      fprintf(stderr, "case=%u expected=%d got=%d\n", cases, expected, ret);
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
  static const uint32_t sizes[] = {0xb4, 0xf4, 0x100, 0x1000};
  struct raspi4b_gpio_window_s r;
  unsigned int i;
  for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
    {
      reset();
      reg(GPIO, 0x7e200000, sizes[i]);
      r = discover(0);
      assert(r.base == 0xfe200000 && r.declared_size == sizes[i] &&
             r.access_size == (i == 0 ? 0xf4 : sizes[i]) &&
             r.bcm2711_pull_tail == (i == 0) && r.gpiomem_alias);
    }
  reset();
  string(ALIAS, "status", "disabled");
  r = discover(0);
  assert(r.bcm2711_pull_tail && !r.gpiomem_alias);
  cells("/soc", "ranges", (uint32_t[]){0x7e200000, 0, 0xfe200000, 0xf4}, 4);
  discover(0); /* Exact end boundary, including the tail. */
  cells("/", "#address-cells", (uint32_t[]){1}, 1);
  cells("/soc", "ranges", (uint32_t[]){0x7e200000, 0xfe200000, 0xf4}, 3);
  discover(0); /* Numeric one-cell root address is also supported. */
}

static void invalid(void)
{
  static const uint32_t sizes[] = {0, 0x38, 0xb0, 0xb8, 0xf0, 0x1004};
  unsigned int i;
  struct raspi4b_gpio_window_s r;
  assert(raspi4b_gpio_window(NULL, sizeof(buffer), &r) == -EINVAL);
  assert(raspi4b_gpio_window(buffer, 8, &r) == -EINVAL);
  assert(raspi4b_gpio_window(buffer, sizeof(buffer), NULL) == -EINVAL);
  for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
    {
      reset();
      reg(GPIO, 0x7e200000, sizes[i]);
      discover(-EINVAL);
    }
  reset();
  string(GPIO, "status", "disabled");
  discover(-ENODEV);
  reset();
  string("/soc", "status", "disabled");
  discover(-ENODEV);
  reset();
  string("/", "compatible", "brcm,bcm2711");
  discover(-ENODEV);
  reset();
  string(GPIO, "compatible", "brcm,bcm2835-gpio");
  discover(-ENODEV);
  reset();
  cells(GPIO, "#gpio-cells", (uint32_t[]){1}, 1);
  discover(-EINVAL);
  reset();
  reg(GPIO, 0x7e200004, 0xb4);
  discover(-EINVAL);
  reset();
  cells(GPIO, "reg", (uint32_t[]){0x7e200000, 0xb4, 0x7e2000e4, 16}, 4);
  discover(-EINVAL);
  reset();
  assert(fdt_add_subnode(buffer, node("/soc"), "second-gpio@7e200400") >= 0);
  string("/soc/second-gpio@7e200400", "compatible", "brcm,bcm2711-gpio");
  discover(-ENODEV);
}

static void ranges(void)
{
  static const uint32_t cases[][8] =
  {
    {0x7e200000, 0, 0xfe200000, 0xb4, 0, 0, 0, 0},
    {0x7e200000, 0, 0xfe200000, 0xf0, 0, 0, 0, 0},
    /* A second range starts in the tail only; reg itself is unambiguous. */
    {0x7e200000, 0, 0xfe200000, 0xf4, 0x7e2000b4, 0, 0xfe2000b4, 0x40},
    /* Contiguous translated ranges still do not prove one complete window. */
    {0x7e200000, 0, 0xfe200000, 0xb4, 0x7e2000b4, 0, 0xfe2000b4, 0x40},
    {0x7e200000, 0, 0xfe200000, 0xf4, 0x7e2000e4, 0, 0xff2000e4, 16}
  };
  unsigned int i;
  for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
      reset();
      string(ALIAS, "status", "disabled");
      cells("/soc", "ranges", cases[i], i < 2 ? 4 : 8);
      discover(-EINVAL);
    }
  reset();
  assert(fdt_delprop(buffer, node("/soc"), "ranges") == 0);
  discover(-EINVAL);
}

static void conflicts(void)
{
  reset();
  assert(fdt_add_subnode(buffer, node("/soc"), "other@7e2000e4") >= 0);
  reg("/soc/other@7e2000e4", 0x7e2000e4, 16);
  discover(-EBUSY); /* Outside original reg, inside the requested pull tail. */
  string("/soc/other@7e2000e4", "status", "disabled");
  discover(0);
  reset();
  string(ALIAS, "compatible", "example,unknown-owner");
  discover(-EBUSY);
  reset();
  reg(ALIAS, 0x7e200080, 0x1000);
  discover(-EBUSY);
  reset();
  cells(ALIAS, "reg", (uint32_t[]){0x7e200000, 0x1000, 0x7e300000, 4}, 4);
  discover(-EBUSY);
  reset();
  assert(fdt_add_subnode(buffer, node("/soc"), "second-alias@7e200000") >= 0);
  string("/soc/second-alias@7e200000", "compatible", "brcm,bcm2835-gpiomem");
  reg("/soc/second-alias@7e200000", 0x7e200000, 0x1000);
  discover(-EBUSY);
}

static int prepare(int expected, struct raspi4b_gpio_window_s *result)
{
  struct raspi4b_gpio_window_s original;
  int ret;
  memset(result, 0xaa, sizeof(*result));
  original = *result;
  ret = raspi4b_gpio_pinctrl_prepare(result);
  assert(ret == expected);
  if (ret < 0)
    {
      assert(memcmp(result, &original, sizeof(*result)) == 0);
    }
  cases++;
  return ret;
}

static void registration(void)
{
  struct bcm2711_gpio_s *gpio;
  struct raspi4b_gpio_window_s window;
  reset();
  assert(raspi4b_gpio_initialize() == 0);
  gpio = raspi4b_gpio_controller();
  assert(gpio != NULL && (uintptr_t)gpio->base == 0xfe200000 &&
         gpio->size == 0xb4 && gpio->pinctrl == NULL);
  assert(raspi4b_gpio_pinctrl_prepare(NULL) == -EINVAL);
  prepare(0, &window);
  assert(gpio->size == 0xf4 && window.declared_size == 0xb4 &&
         window.bcm2711_pull_tail && window.gpiomem_alias);
  prepare(0, &window);

  reg(GPIO, 0x7e200000, 0xf4); /* Provenance cannot change under preparation. */
  prepare(-EUCLEAN, &window);
  assert(gpio->size == 0xf4);
  reset();
  gpio->size = 0xf0;
  prepare(-EUCLEAN, &window);
  assert(gpio->size == 0xf0);
  gpio->size = 0xf4;
  gpio->claimed = UINT64_C(1) << 2;
  prepare(-EBUSY, &window);
  gpio->claimed = 0;
  gpio->reserved = UINT64_C(1) << 57;
  prepare(-EBUSY, &window);
  gpio->reserved = 0;

  /* Binding does not read the physical registers. Real MMIO reads are
   * separately tested with backing memory in test_pinctrl_board.c.
   */
  assert(raspi4b_pinctrl_initialize() == 0);
  assert(gpio->pinctrl != NULL && gpio->pinctrl->gpio == gpio);
  assert(raspi4b_gpio_initialize() == -EBUSY);
  prepare(-EBUSY, &window);
  assert(bcm2711_pinctrl_uninitialize(gpio->pinctrl) == 0);
  assert(!locked);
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

int main(int argc, char **argv)
{
  assert(argc == 2 || argc == 3);
  fixture = read_blob(argv[1]);
  normal();
  invalid();
  ranges();
  conflicts();
  registration();
  free(fixture);
  if (argc == 3)
    {
      struct raspi4b_gpio_window_s window;
      fixture = read_blob(argv[2]);
      reset();
      window = discover(0);
      assert(window.bcm2711_pull_tail && window.gpiomem_alias &&
             window.declared_size == 0xb4 && window.access_size == 0xf4);
      /* No source-file edits or MMIO. registration also checks rejected
       * provenance changes using temporary in-memory DTB variants.
       */
      registration();
      free(fixture);
    }
  printf("GPIO pinctrl window: %u DTB/preparation cases, declared/BCM2711 "
         "spans, tail ranges, aliases, conflicts and shared binding passed.\n",
          cases);
  return 0;
}
