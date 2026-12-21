/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libfdt.h>
#include "bsp/arm64/raspi4b/src/raspi4b_i2s_resources.h"

#define I2S "/soc/i2s@7e203000"
#define GPIO "/soc/gpio@7e200000"
#define CLOCK "/soc/cprman@7e101000"
#define DMA "/soc/dma-controller@7e007000"
#define P18 GPIO "/i2s-gpio18"
#define P28 GPIO "/i2s-gpio28"
#define P50 GPIO "/i2s-gpio50"
#define PTX GPIO "/i2s-tx-only"
#define PRX GPIO "/i2s-rx-only"
#define PCLK GPIO "/i2s-clock-only"
#define PMIX GPIO "/i2s-mixed"
#define PBAD GPIO "/i2s-bad-function"

static unsigned char blob[262144] __attribute__((aligned(8)));
static unsigned char before[sizeof(blob)];
static void *fixture;
static unsigned int cases;

static int node(const char *path)
{
  int result = fdt_path_offset(blob, path);
  assert(result >= 0);
  return result;
}

static void reset(void)
{
  memset(blob, 0, sizeof(blob));
  assert(!fdt_open_into(fixture, blob, sizeof(blob)));
}

static void cells(const char *path, const char *name, const uint32_t *value,
                  unsigned int count)
{
  fdt32_t data[8];
  assert(count <= 8);
  for (unsigned int i = 0; i < count; i++)
    {
      data[i] = cpu_to_fdt32(value[i]);
    }
  assert(!fdt_setprop(blob, node(path), name, data, count * 4));
}

static void one(const char *path, const char *name, uint32_t value)
{
  cells(path, name, &value, 1);
}

static void string(const char *path, const char *name, const char *value)
{
  assert(!fdt_setprop_string(blob, node(path), name, value));
}

static void raw(const char *path, const char *name, const void *value,
                int length)
{
  assert(!fdt_setprop(blob, node(path), name, value, length));
}

static void del(const char *path, const char *name)
{
  assert(!fdt_delprop(blob, node(path), name));
}

static uint32_t phandle_of(const char *path)
{
  uint32_t handle = fdt_get_phandle(blob, node(path));
  if (!handle)
    {
      handle = fdt_get_max_phandle(blob) + 1;
      one(path, "phandle", handle);
    }
  assert(handle);
  return handle;
}

static void ref(const char *path, const char *name, const char *target)
{
  one(path, name, phandle_of(target));
}

static struct raspi4b_i2s_resources_s discover(int expected)
{
  struct raspi4b_i2s_resources_s result;
  struct raspi4b_i2s_resources_s original;
  memset(&result, 0xaa, sizeof(result));
  original = result;
  memcpy(before, blob, sizeof(blob));
  int ret = raspi4b_i2s_resources(blob, sizeof(blob), &result);
  if (ret != expected)
    {
      fprintf(stderr, "case=%u expected=%d got=%d\n", cases, expected, ret);
    }
  assert(ret == expected && !memcmp(before, blob, sizeof(blob)));
  if (ret < 0)
    {
      assert(!memcmp(&result, &original, sizeof(result)));
    }
  cases++;
  return result;
}

static void normal(void)
{
  reset();
  struct raspi4b_i2s_resources_s r = discover(0);
  assert(r.node == node(I2S) && r.clock_node == node(CLOCK) &&
         r.gpio_node == node(GPIO) && r.dma_node == node(DMA) &&
         r.base == 0xfe203000 && r.size == 0x24 &&
         r.gpio_base == 0xfe200000 && r.gpio_size == 0xb4 &&
         r.clock_id == 31 && r.route == RASPI4B_I2S_ROUTE_GPIO18 &&
         r.signal_mask == RASPI4B_I2S_SIGNAL_ALL && r.tx_supported &&
         r.rx_supported && r.dma_present && r.dma_tx_channel == 2 &&
         r.dma_rx_channel == 3);
  assert(r.pins[0].pin == 18 && r.pins[1].pin == 19 &&
         r.pins[2].pin == 20 && r.pins[3].pin == 21 &&
         r.pins[0].function == 4 && r.pins[3].function == 4 &&
         !r.pins[0].pull_present);

  reset();
  ref(I2S, "pinctrl-0", P28);
  r = discover(0);
  assert(r.route == RASPI4B_I2S_ROUTE_GPIO28 &&
         r.signal_mask == RASPI4B_I2S_SIGNAL_ALL && r.tx_supported &&
         r.rx_supported && r.pins[0].pin == 28 && r.pins[3].pin == 31 &&
         r.pins[0].function == 6 && r.pins[0].pull_present &&
         r.pins[0].pull == 0);

  reset();
  ref(I2S, "pinctrl-0", PTX);
  r = discover(0);
  assert(r.signal_mask ==
         (RASPI4B_I2S_SIGNAL_CLK | RASPI4B_I2S_SIGNAL_FS |
          RASPI4B_I2S_SIGNAL_DOUT) &&
         r.tx_supported && !r.rx_supported && r.pins[3].pin == 21);

  reset();
  ref(I2S, "pinctrl-0", PRX);
  r = discover(0);
  assert(r.signal_mask ==
         (RASPI4B_I2S_SIGNAL_CLK | RASPI4B_I2S_SIGNAL_FS |
          RASPI4B_I2S_SIGNAL_DIN) &&
         !r.tx_supported && r.rx_supported && r.pins[2].pin == 20);

  reset();
  del(I2S, "dmas");
  del(I2S, "dma-names");
  r = discover(0);
  assert(!r.dma_present && r.dma_node == 0 && r.dma_tx_channel == 0 &&
         r.dma_rx_channel == 0);

  reset();
  del(I2S, "#sound-dai-cells");
  discover(0);
}

static void invalid(void)
{
  struct raspi4b_i2s_resources_s r;
  reset();
  assert(raspi4b_i2s_resources(NULL, sizeof(blob), &r) == -EINVAL);
  assert(raspi4b_i2s_resources(blob, 8, &r) == -EINVAL);
  assert(raspi4b_i2s_resources(blob, sizeof(blob), NULL) == -EINVAL);

  for (unsigned int i = 0; i < 50; i++)
    {
      reset();
      int error = -EINVAL;
      switch (i)
        {
          case 0:
            string("/", "compatible", "raspberrypi,400");
            error = -ENODEV;
            break;
          case 1:
            string("/soc", "status", "disabled");
            error = -ENODEV;
            break;
          case 2:
            string(I2S, "status", "disabled");
            error = -ENODEV;
            break;
          case 3:
            string(I2S, "compatible", "test,i2s");
            error = -ENODEV;
            break;
          case 4:
            assert(fdt_add_subnode(blob, node("/soc"), "i2s-dup") >= 0);
            string("/soc/i2s-dup", "compatible", "brcm,bcm2835-i2s");
            error = -ENODEV;
            break;
          case 5:
            cells(I2S, "reg", (uint32_t[]){0x7e203004, 0x24}, 2);
            break;
          case 6:
            cells(I2S, "reg", (uint32_t[]){0x7e203000, 0x20}, 2);
            break;
          case 7:
            cells(I2S, "reg",
                  (uint32_t[]){0x7e203000, 0x24, 0x7e204000, 4}, 4);
            break;
          case 8:
            one(I2S, "#sound-dai-cells", 1);
            break;
          case 9:
            cells(I2S, "#sound-dai-cells", (uint32_t[]){0, 0}, 2);
            break;
          case 10:
            del(I2S, "clocks");
            break;
          case 11:
            string(CLOCK, "status", "disabled");
            error = -ENODEV;
            break;
          case 12:
            one(CLOCK, "#clock-cells", 0);
            break;
          case 13:
            cells(I2S, "clocks",
                  (uint32_t[]){fdt_get_phandle(blob, node(CLOCK)), 30}, 2);
            break;
          case 14:
            cells(I2S, "clocks",
                  (uint32_t[]){fdt_get_phandle(blob, node(I2S)), 31}, 2);
            break;
          case 15:
            cells(I2S, "clocks",
                  (uint32_t[]){fdt_get_phandle(blob, node(CLOCK))}, 1);
            break;
          case 16:
            del(I2S, "dmas");
            break;
          case 17:
            del(I2S, "dma-names");
            break;
          case 18:
            cells(I2S, "dmas",
                  (uint32_t[]){fdt_get_phandle(blob, node(DMA)), 3,
                               fdt_get_phandle(blob, node(DMA)), 3}, 4);
            break;
          case 19:
            cells(I2S, "dmas",
                  (uint32_t[]){fdt_get_phandle(blob, node(DMA)), 2,
                               fdt_get_phandle(blob, node(DMA)), 2}, 4);
            break;
          case 20:
            raw(I2S, "dma-names", "rx\0tx", 6);
            break;
          case 21:
            cells(I2S, "dmas",
                  (uint32_t[]){fdt_get_phandle(blob, node(I2S)), 2,
                               fdt_get_phandle(blob, node(DMA)), 3}, 4);
            break;
          case 22:
            string(DMA, "status", "disabled");
            error = -ENODEV;
            break;
          case 23:
            one(DMA, "#dma-cells", 2);
            break;
          case 24:
            cells(I2S, "dmas",
                  (uint32_t[]){fdt_get_phandle(blob, node(DMA)), 2,
                               fdt_get_phandle(blob, node(DMA))}, 3);
            break;
          case 25:
            raw(I2S, "dma-names", "x\0foo", 6);
            break;
          case 26:
            del(GPIO, "gpio-controller");
            break;
          case 27:
            one(GPIO, "#gpio-cells", 3);
            break;
          case 28:
            cells(GPIO, "reg", (uint32_t[]){0x7e200004, 0xb4}, 2);
            break;
          case 29:
            string(GPIO, "status", "disabled");
            error = -ENODEV;
            break;
          case 30:
            assert(fdt_add_subnode(blob, node("/soc"), "clock-dup") >= 0);
            string("/soc/clock-dup", "compatible", "brcm,bcm2711-cprman");
            error = -ENODEV;
            break;
          case 31:
            assert(fdt_add_subnode(blob, node("/soc"), "dma-dup") >= 0);
            string("/soc/dma-dup", "compatible", "brcm,bcm2835-dma");
            error = -ENODEV;
            break;
          case 32:
            del(I2S, "pinctrl-0");
            break;
          case 33:
            string(I2S, "pinctrl-names", "sleep");
            error = -ENOTSUP;
            break;
          case 34:
            ref(I2S, "pinctrl-1", P18);
            error = -ENOTSUP;
            break;
          case 35:
            ref(I2S, "pinctrl-0", P50);
            error = -ENOTSUP;
            break;
          case 36:
            ref(I2S, "pinctrl-0", PMIX);
            error = -ENOTSUP;
            break;
          case 37:
            ref(I2S, "pinctrl-0", PBAD);
            error = -ENOTSUP;
            break;
          case 38:
            ref(I2S, "pinctrl-0", PCLK);
            break;
          case 39:
            cells(P18, "brcm,pins", (uint32_t[]){18, 18}, 2);
            cells(P18, "brcm,function", (uint32_t[]){4}, 1);
            break;
          case 40:
            cells(P18, "brcm,pull", (uint32_t[]){3}, 1);
            break;
          case 41:
            reset();
            ref(I2S, "pinctrl-0", P28);
            string(GPIO "/i2s-gpio28/pins-i2s28", "function", "alt7");
            error = -ENOTSUP;
            break;
          case 42:
            ref("/test-owner", "pinctrl-0", P18);
            error = -EBUSY;
            break;
          case 43:
            cells("/test-owner", "reset-gpios",
                  (uint32_t[]){phandle_of(GPIO), 18, 1}, 3);
            error = -EBUSY;
            break;
          case 44:
            assert(fdt_add_subnode(blob, node("/soc"),
                                   "alias@7e203004") >= 0);
            cells("/soc/alias@7e203004", "reg",
                  (uint32_t[]){0x7e203004, 0x20}, 2);
            error = -EBUSY;
            break;
          case 45:
            ref(I2S, "pinctrl-0", I2S);
            error = -ENOTSUP;
            break;
          case 46:
            cells(P18, "brcm,pins", (uint32_t[]){1}, 1);
            break;
          case 47:
            raw(P18, "brcm,pins", NULL, 0);
            error = -ENOTSUP;
            break;
          case 48:
            assert(fdt_add_subnode(blob, node("/soc"), "bad.i2s@") >= 0);
            cells("/soc/bad.i2s@", "reg",
                  (uint32_t[]){0x7e203000, 0x24}, 2);
            cells("/soc/bad.i2s@", "clocks",
                  (uint32_t[]){phandle_of(CLOCK), 31}, 2);
            string("/soc/bad.i2s@", "compatible", "brcm,bcm2835-i2s");
            error = -ENODEV;
            break;
          case 49:
            one(GPIO, "#gpio-cells", 0);
            break;
        }
      discover(error);
    }
}

static void *load(const char *path)
{
  FILE *file = fopen(path, "rb");
  assert(file && !fseek(file, 0, SEEK_END));
  long length = ftell(file);
  assert(length > 0 && (size_t)length < sizeof(blob));
  rewind(file);
  void *data = malloc(length);
  assert(data);
  assert(fread(data, 1, length, file) == (size_t)length && !fclose(file) &&
         !fdt_check_full(data, length));
  return data;
}

static void baseline(const char *path)
{
  void *saved = fixture;
  fixture = load(path);
  reset();
  discover(-ENODEV);
  string(I2S, "status", "okay");
  /* Actual base console has an unresolved pinctrl placeholder. */
  discover(-EINVAL);
  /* Host-memory-only variant; never saved, loaded or run as a board image. */
  string("/soc/serial@7e201000", "status", "disabled");
  struct raspi4b_i2s_resources_s r = discover(0);
  assert(r.base == 0xfe203000 && r.size == 0x24 && r.clock_id == 31 &&
         r.route == RASPI4B_I2S_ROUTE_GPIO18 &&
         r.signal_mask == RASPI4B_I2S_SIGNAL_ALL &&
         r.dma_present && r.dma_tx_channel == 2 && r.dma_rx_channel == 3);
  free(fixture);
  fixture = saved;
}

int main(int argc, char **argv)
{
  assert(argc >= 2);
  fixture = load(argv[1]);
  normal();
  invalid();
  if (argc > 2)
    {
      baseline(argv[2]);
    }
  free(fixture);
  printf("I2S board resources passed: %u read-only cases, routes, clock31, "
         "DMA description and shared conflicts.\n", cases);
  return 0;
}
