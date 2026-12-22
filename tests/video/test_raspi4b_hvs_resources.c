/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_hvs_resources.h"

#define BLOB_CAPACITY (128u * 1024u)
#define HVS_PATH "/soc/hvs@7e400000"
#define CLOCKS_PATH "/soc/firmware/clocks"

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

static void set_u32(const char *path, const char *property, uint32_t value)
{
  assert(fdt_setprop_u32(g_work, node(path), property, value) == 0);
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

static void parse_ok(struct raspi4b_hvs_resources_s *result)
{
  int ret = raspi4b_hvs_resources_parse(
    g_work, (unsigned int)fdt_totalsize(g_work), result);

  if (ret != 0)
    {
      fprintf(stderr, "unexpected HVS resource parse failure: %d (%s)\n",
              ret, fdt_strerror(ret));
    }
  assert(ret == 0);
  g_scenarios++;
}

static void expect_failure(void)
{
  struct raspi4b_hvs_resources_s before;
  struct raspi4b_hvs_resources_s after;

  memset(&before, 0x5a, sizeof(before));
  after = before;
  assert(raspi4b_hvs_resources_parse(
           g_work, (unsigned int)fdt_totalsize(g_work), &after) < 0);
  assert(memcmp(&before, &after, sizeof(before)) == 0);
  g_scenarios++;
}

static void set_soc_range(uint32_t parent, uint32_t span)
{
  static const uint32_t prefix = UINT32_C(0x7e400000);
  uint32_t values[4] =
  {
    prefix, 0u, parent, span
  };

  set_u32_array("/soc", "ranges", values, 4u);
}

static int add_matching_node(const char *path, const char *compatible)
{
  int index = fdt_add_subnode(g_work, 0, path);

  assert(index >= 0);
  assert(fdt_setprop_string(g_work, index, "compatible", compatible) == 0);
  return index;
}

static void test_inputs_disabled_and_absent(void)
{
  struct raspi4b_hvs_resources_s result;
  struct raspi4b_hvs_resources_s original;

  memset(&original, 0x3c, sizeof(original));
  result = original;
  assert(raspi4b_hvs_resources_parse(
           g_work, (unsigned int)fdt_totalsize(g_work), NULL) == -EINVAL);
  assert(memcmp(&original, &result, sizeof(original)) == 0);
  assert(raspi4b_hvs_resources_parse(NULL, 0u, &result) == -EINVAL);
  assert(memcmp(&original, &result, sizeof(original)) == 0);
  assert(raspi4b_hvs_resources_parse(g_work, 8u, &result) == -EINVAL);
  assert(memcmp(&original, &result, sizeof(original)) == 0);

  reset_work();
  parse_ok(&result);
  assert(result.present && result.active && result.node > 0 &&
         result.base == UINT32_C(0xfe400000) &&
         result.size == UINT32_C(0x8000) && result.irq == 129u &&
         result.core_clock == 4u);

  reset_work();
  set_string(HVS_PATH, "status", "disabled");
  parse_ok(&result);
  assert(result.present && !result.active && result.node > 0 &&
         result.base == 0u && result.size == 0u && result.irq == 0u &&
         result.core_clock == 0u);

  /* Disabled nodes are not selectively validated or incidentally enabled. */
  reset_work();
  set_string(HVS_PATH, "status", "disabled");
  set_u32(HVS_PATH, "reg", 0u);
  delete_property(HVS_PATH, "clocks");
  parse_ok(&result);
  assert(result.present && !result.active);

  reset_work();
  assert(fdt_del_node(g_work, node(HVS_PATH)) == 0);
  parse_ok(&result);
  assert(!result.present && !result.active && result.node == 0 &&
         result.base == 0u);
}

static void test_node_and_window_failures(void)
{
  static const uint32_t wrong_number[] = { 0u, 96u, 4u };
  static const uint32_t wrong_flags[] = { 0u, 97u, 1u };
  static const uint32_t extra_irq[] = { 0u, 97u, 4u, 0u, 98u, 4u };
  static const uint32_t wrong_size[] = { UINT32_C(0x7e400000), UINT32_C(0x7fff) };
  static const uint32_t extra_reg[] =
  {
    UINT32_C(0x7e400000), UINT32_C(0x8000),
    UINT32_C(0x7e408000), UINT32_C(0x100)
  };
  int index;

  reset_work();
  set_string("/", "compatible", "raspberrypi,3-model-b");
  expect_failure();

  reset_work();
  set_string("/soc", "compatible", "not-a-simple-bus");
  expect_failure();

  reset_work();
  set_string(HVS_PATH, "compatible", "brcm,bcm2711-hvs-other");
  expect_failure();

  reset_work();
  index = add_matching_node("hvs-other", "brcm,bcm2711-hvs");
  assert(index > 0);
  expect_failure();

  reset_work();
  set_soc_range(UINT32_C(0xfe500000), UINT32_C(0x8000));
  expect_failure();

  reset_work();
  set_soc_range(UINT32_C(0xfe400000), UINT32_C(0x7fff));
  expect_failure();

  reset_work();
  set_u32_array(HVS_PATH, "reg", wrong_size, 2u);
  expect_failure();

  reset_work();
  set_u32_array(HVS_PATH, "reg", extra_reg, 4u);
  expect_failure();

  reset_work();
  set_u32_array(HVS_PATH, "interrupts", wrong_number, 3u);
  expect_failure();

  reset_work();
  set_u32_array(HVS_PATH, "interrupts", wrong_flags, 3u);
  expect_failure();

  reset_work();
  set_u32_array(HVS_PATH, "interrupts", extra_irq, 6u);
  expect_failure();

  reset_work();
  delete_property(HVS_PATH, "interrupts");
  expect_failure();
}

static void test_clock_and_power_failures(void)
{
  uint32_t wrong_id[] = { 0u, 3u };
  uint32_t two_clocks[] = { 0u, 4u, 0u, 4u };
  uint32_t wrong_provider[] = { 0u, 4u };
  uint32_t power[] = { 0u, 4u };
  uint32_t gic_phandle;
  int clocks_phandle = fdt_get_phandle(g_work, node(CLOCKS_PATH));
  int index;

  assert(clocks_phandle != 0);

  reset_work();
  assert(fdt_del_node(g_work, node(CLOCKS_PATH)) == 0);
  expect_failure();

  reset_work();
  set_string(CLOCKS_PATH, "status", "disabled");
  expect_failure();

  reset_work();
  index = add_matching_node("clocks-other", "raspberrypi,firmware-clocks");
  assert(fdt_setprop_u32(g_work, index, "#clock-cells", 1u) == 0);
  expect_failure();

  reset_work();
  set_u32(CLOCKS_PATH, "#clock-cells", 0u);
  expect_failure();

  reset_work();
  wrong_id[0] = (uint32_t)fdt_get_phandle(
    g_work, node(CLOCKS_PATH));
  set_u32_array(HVS_PATH, "clocks", wrong_id, 2u);
  expect_failure();

  set_u32(CLOCKS_PATH, "#clock-cells", 2u);
  expect_failure();

  reset_work();
  gic_phandle = fdt_get_phandle(
    g_work, node("/interrupt-controller@40041000"));
  assert(gic_phandle != 0);
  wrong_provider[0] = gic_phandle;
  set_u32_array(HVS_PATH, "clocks", wrong_provider, 2u);
  expect_failure();

  reset_work();
  two_clocks[0] = (uint32_t)fdt_get_phandle(g_work, node(CLOCKS_PATH));
  two_clocks[2] = two_clocks[0];
  set_u32_array(HVS_PATH, "clocks", two_clocks, 4u);
  expect_failure();

  reset_work();
  delete_property(HVS_PATH, "clocks");
  expect_failure();

  reset_work();
  set_string(HVS_PATH, "clock-names", "core");
  expect_failure();

  reset_work();
  power[0] = 0u;
  power[1] = 4u;
  set_u32_array(HVS_PATH, "power-domains", power, 0u);
  expect_failure();

  reset_work();
  set_u32_array(HVS_PATH, "power-domains", power, 2u);
  expect_failure();
}

static void test_real_base_dtb(const char *path)
{
  struct raspi4b_hvs_resources_s result;
  unsigned char *file;
  FILE *stream;
  long size;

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
  memset(&result, 0x7e, sizeof(result));
  assert(raspi4b_hvs_resources_parse(
           file, (unsigned int)size, &result) == 0);
  free(file);
  assert(result.present && !result.active && result.node > 0 &&
         result.base == 0u && result.size == 0u && result.irq == 0u &&
         result.core_clock == 0u);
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

  test_inputs_disabled_and_absent();
  test_node_and_window_failures();
  test_clock_and_power_failures();
  if (argc == 3)
    {
      test_real_base_dtb(argv[2]);
    }

  printf("Pi 4B HVS resource tests passed: %u scenarios.\n", g_scenarios);
  return 0;
}
