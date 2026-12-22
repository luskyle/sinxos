/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_pixelvalve_resources.h"

#define BLOB_CAPACITY (128u * 1024u)
#define PV0 "/soc/pixelvalve@7e206000"
#define PV1 "/soc/pixelvalve@7e207000"
#define PV2 "/soc/pixelvalve@7e20a000"
#define PV3 "/soc/pixelvalve@7ec12000"
#define PV4 "/soc/pixelvalve@7e216000"

static unsigned char g_raw[BLOB_CAPACITY];
static unsigned char g_opened[BLOB_CAPACITY];
static unsigned char g_work[BLOB_CAPACITY];
static unsigned int g_scenarios;

static void reset_work(void)
{
  memcpy(g_work, g_opened, sizeof(g_work));
}

static int node(const char *path)
{
  int ret = fdt_path_offset(g_work, path);

  assert(ret >= 0);
  return ret;
}

static void set_u32_array(const char *path, const char *property,
                          const uint32_t *values, unsigned int count)
{
  uint32_t encoded[8];
  unsigned int index;

  assert(count <= sizeof(encoded) / sizeof(encoded[0]));
  for (index = 0; index < count; index++)
    {
      encoded[index] = cpu_to_fdt32(values[index]);
    }
  assert(fdt_setprop(g_work, node(path), property, encoded,
                     (int)(count * sizeof(encoded[0]))) == 0);
}

static void set_string(const char *path, const char *property,
                       const char *value)
{
  assert(fdt_setprop_string(g_work, node(path), property, value) == 0);
}

static void delete_property(const char *path, const char *property)
{
  assert(fdt_delprop(g_work, node(path), property) == 0);
}

static void parse_ok(struct raspi4b_pixelvalve_resources_s *result)
{
  int ret = raspi4b_pixelvalve_resources_parse(
    g_work, (unsigned int)fdt_totalsize(g_work), result);

  if (ret != 0)
    {
      fprintf(stderr, "unexpected PixelValve resource failure: %d (%s)\n",
              ret, fdt_strerror(ret));
    }
  assert(ret == 0);
  g_scenarios++;
}

static void expect_failure(void)
{
  struct raspi4b_pixelvalve_resources_s before;
  struct raspi4b_pixelvalve_resources_s after;

  memset(&before, 0x5a, sizeof(before));
  after = before;
  assert(raspi4b_pixelvalve_resources_parse(
           g_work, (unsigned int)fdt_totalsize(g_work), &after) < 0);
  assert(memcmp(&before, &after, sizeof(before)) == 0);
  g_scenarios++;
}

static void check_port(const struct raspi4b_pixelvalve_resource_s *port,
                       uintptr_t base, unsigned int irq, uint8_t output,
                       uint8_t channels, uint16_t fifo, uint8_t ppc)
{
  assert(port->present && port->active && port->node > 0 &&
         port->base == base && port->size == 0x100u && port->irq == irq &&
         port->hvs_output == output && port->hvs_channels == channels &&
         port->fifo_depth == fifo && port->pixels_per_clock == ppc);
}

static void test_inputs_and_profiles(void)
{
  struct raspi4b_pixelvalve_resources_s result;
  struct raspi4b_pixelvalve_resources_s original;

  memset(&original, 0x3c, sizeof(original));
  result = original;
  assert(raspi4b_pixelvalve_resources_parse(
           g_work, (unsigned int)fdt_totalsize(g_work), NULL) == -EINVAL);
  assert(memcmp(&original, &result, sizeof(original)) == 0);
  assert(raspi4b_pixelvalve_resources_parse(NULL, 0u, &result) == -EINVAL);
  assert(memcmp(&original, &result, sizeof(original)) == 0);
  assert(raspi4b_pixelvalve_resources_parse(g_work, 8u, &result) ==
         -EINVAL);
  assert(memcmp(&original, &result, sizeof(original)) == 0);

  reset_work();
  parse_ok(&result);
  assert(result.active_count == 5u);
  check_port(&result.port[0], UINT32_C(0xfe206000), 141u, 0u, 0x01u,
             64u, 1u);
  check_port(&result.port[1], UINT32_C(0xfe207000), 142u, 3u, 0x07u,
             64u, 1u);
  check_port(&result.port[2], UINT32_C(0xfe20a000), 133u, 4u, 0x07u,
             256u, 2u);
  check_port(&result.port[3], UINT32_C(0xfec12000), 138u, 1u, 0x02u,
             64u, 1u);
  check_port(&result.port[4], UINT32_C(0xfe216000), 142u, 5u, 0x07u,
             64u, 2u);
}

static void test_disabled_and_absent(void)
{
  struct raspi4b_pixelvalve_resources_s result;
  static const char *paths[RASPI4B_PIXELVALVE_COUNT] =
  {
    PV0, PV1, PV2, PV3, PV4
  };
  unsigned int index;

  for (index = 0; index < RASPI4B_PIXELVALVE_COUNT; index++)
    {
      reset_work();
      set_string(paths[index], "status", "disabled");
      delete_property(paths[index], "interrupts");
      parse_ok(&result);
      assert(result.active_count == 4u);
      assert(result.port[index].present && !result.port[index].active &&
             result.port[index].node > 0 && result.port[index].base == 0u &&
             result.port[index].hvs_channels == 0u);
    }

  for (index = 0; index < RASPI4B_PIXELVALVE_COUNT; index++)
    {
      reset_work();
      assert(fdt_del_node(g_work, node(paths[index])) == 0);
      parse_ok(&result);
      assert(result.active_count == 4u);
      assert(!result.port[index].present && !result.port[index].active &&
             result.port[index].node == 0);
    }
}

static void test_node_window_and_irq_failures(void)
{
  static const uint32_t wrong_number[] = { 0u, 108u, 4u };
  static const uint32_t wrong_flags[] = { 0u, 109u, 1u };
  static const uint32_t extra_irq[] = { 0u, 109u, 4u, 0u, 110u, 4u };
  static const uint32_t wrong_size[] = { UINT32_C(0x7e206000), 0xffu };
  static const uint32_t wrong_base[] = { UINT32_C(0x7e206100), 0x100u };
  static const uint32_t extra_reg[] =
  {
    UINT32_C(0x7e206000), 0x100u, UINT32_C(0x7e206100), 0x100u
  };
  int foreign;

  reset_work();
  set_string("/", "compatible", "raspberrypi,3-model-b");
  expect_failure();

  reset_work();
  set_string(PV0, "compatible", "brcm,bcm2711-pixelvalve-other");
  expect_failure();

  reset_work();
  foreign = fdt_add_subnode(g_work, 0, "pixelvalve-foreign");
  assert(foreign >= 0);
  assert(fdt_setprop_string(g_work, foreign, "compatible",
                            "brcm,bcm2711-pixelvalve0") == 0);
  expect_failure();

  reset_work();
  set_u32_array(PV0, "reg", wrong_base, 2u);
  expect_failure();

  reset_work();
  set_u32_array(PV0, "reg", wrong_size, 2u);
  expect_failure();

  reset_work();
  set_u32_array(PV0, "reg", extra_reg, 4u);
  expect_failure();

  reset_work();
  set_u32_array(PV0, "interrupts", wrong_number, 3u);
  expect_failure();

  reset_work();
  set_u32_array(PV0, "interrupts", wrong_flags, 3u);
  expect_failure();

  reset_work();
  set_u32_array(PV0, "interrupts", extra_irq, 6u);
  expect_failure();

  reset_work();
  delete_property(PV0, "interrupts");
  expect_failure();
}

static void test_unowned_properties(void)
{
  static const uint32_t cells[] = { 0u, 4u };

  reset_work();
  set_u32_array(PV0, "clocks", cells, 2u);
  expect_failure();

  reset_work();
  set_u32_array(PV0, "resets", cells, 2u);
  expect_failure();

  reset_work();
  set_u32_array(PV0, "power-domains", cells, 2u);
  expect_failure();
}

static void test_real_base_dtb(const char *path)
{
  struct raspi4b_pixelvalve_resources_s result;
  unsigned char *file;
  FILE *stream;
  long size;
  unsigned int index;

  stream = fopen(path, "rb");
  if (stream == NULL)
    {
      printf("Base DTB unavailable, skipped: %s\n", path);
      return;
    }
  assert(fseek(stream, 0, SEEK_END) == 0);
  size = ftell(stream);
  assert(size > 0 && size <= (long)BLOB_CAPACITY);
  assert(fseek(stream, 0, SEEK_SET) == 0);
  file = malloc((size_t)size);
  assert(file != NULL);
  assert(fread(file, 1, (size_t)size, stream) == (size_t)size);
  assert(fclose(stream) == 0);
  assert(raspi4b_pixelvalve_resources_parse(
           file, (unsigned int)size, &result) == 0);
  free(file);
  assert(result.active_count == 0u);
  for (index = 0; index < RASPI4B_PIXELVALVE_COUNT; index++)
    {
      assert(result.port[index].present && !result.port[index].active &&
             result.port[index].node > 0 &&
             result.port[index].base == 0u);
    }
  g_scenarios++;
}

int main(int argc, char **argv)
{
  FILE *stream;
  unsigned int size;

  assert(argc == 2 || argc == 3);
  stream = fopen(argv[1], "rb");
  assert(stream != NULL);
  size = (unsigned int)fread(g_raw, 1, sizeof(g_raw), stream);
  assert(size > 0 && !ferror(stream));
  assert(fclose(stream) == 0);
  assert(fdt_check_header(g_raw) == 0);
  assert(fdt_open_into(g_raw, g_opened, sizeof(g_opened)) == 0);
  reset_work();

  test_inputs_and_profiles();
  test_disabled_and_absent();
  test_node_window_and_irq_failures();
  test_unowned_properties();
  if (argc == 3)
    {
      test_real_base_dtb(argv[2]);
    }

  printf("Pi 4B PixelValve resource tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
