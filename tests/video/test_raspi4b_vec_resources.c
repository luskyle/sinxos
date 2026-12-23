/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_vec_resources.h"

#define BLOB_CAPACITY (128u * 1024u)
#define VEC_PATH "/soc/vec@7ec13000"
#define CLOCKS_PATH "/soc/firmware/clocks"
#define POWER_PATH "/soc/power"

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

static void parse_ok(struct raspi4b_vec_resources_s *result)
{
  int ret = raspi4b_vec_resources_parse(
    g_work, (unsigned int)fdt_totalsize(g_work), result);

  if (ret != 0)
    {
      fprintf(stderr, "unexpected VEC resource parse failure: %d (%s)\n",
              ret, fdt_strerror(ret));
    }
  assert(ret == 0);
  g_scenarios++;
}

static void expect_failure(void)
{
  struct raspi4b_vec_resources_s before;
  struct raspi4b_vec_resources_s after;

  memset(&before, 0x5a, sizeof(before));
  after = before;
  assert(raspi4b_vec_resources_parse(
           g_work, (unsigned int)fdt_totalsize(g_work), &after) < 0);
  assert(memcmp(&before, &after, sizeof(before)) == 0);
  g_scenarios++;
}

static void set_soc_range(uint32_t parent, uint32_t span)
{
  static const uint32_t prefix = UINT32_C(0x7ec13000);
  uint32_t values[4] = { prefix, 0u, parent, span };

  set_u32_array("/soc", "ranges", values, 4u);
}

static int add_matching_node(const char *path, const char *compatible)
{
  int index = fdt_add_subnode(g_work, 0, path);

  assert(index >= 0);
  assert(fdt_setprop_string(g_work, index, "compatible", compatible) == 0);
  return index;
}

static void test_inputs_absent_and_disabled(void)
{
  struct raspi4b_vec_resources_s result;
  struct raspi4b_vec_resources_s original;

  memset(&original, 0x3c, sizeof(original));
  result = original;
  assert(raspi4b_vec_resources_parse(
           g_work, (unsigned int)fdt_totalsize(g_work), NULL) == -EINVAL);
  assert(memcmp(&original, &result, sizeof(original)) == 0);
  assert(raspi4b_vec_resources_parse(NULL, 0u, &result) == -EINVAL);
  assert(memcmp(&original, &result, sizeof(original)) == 0);
  assert(raspi4b_vec_resources_parse(g_work, 8u, &result) == -EINVAL);
  assert(memcmp(&original, &result, sizeof(original)) == 0);

  reset_work();
  parse_ok(&result);
  assert(result.present && result.active && result.node > 0 &&
         result.base == RASPI4B_VEC_CPU_BASE &&
         result.size == RASPI4B_VEC_WINDOW_SIZE &&
         result.irq == RASPI4B_VEC_IRQ &&
         result.clock_id == RASPI4B_VEC_CLOCK_ID &&
         result.power_domain == RASPI4B_VEC_POWER_DOMAIN);

  reset_work();
  set_string(VEC_PATH, "status", "disabled");
  parse_ok(&result);
  assert(result.present && !result.active && result.node > 0 &&
         result.base == 0u && result.size == 0u && result.irq == 0u &&
         result.clock_id == 0u && result.power_domain == 0u);

  reset_work();
  set_string(VEC_PATH, "status", "disabled");
  set_u32(VEC_PATH, "reg", 0u);
  delete_property(VEC_PATH, "clocks");
  parse_ok(&result);
  assert(result.present && !result.active);

  reset_work();
  assert(fdt_del_node(g_work, node(VEC_PATH)) == 0);
  parse_ok(&result);
  assert(!result.present && !result.active && result.node == 0 &&
         result.base == 0u);
}

static void test_node_and_window_failures(void)
{
  static const uint32_t wrong_number[] = { 0u, 122u, 4u };
  static const uint32_t wrong_flags[] = { 0u, 123u, 1u };
  static const uint32_t extra_irq[] = { 0u, 123u, 4u, 0u, 124u, 4u };
  static const uint32_t wrong_size[] =
    { UINT32_C(0x7ec13000), UINT32_C(0xfff) };
  static const uint32_t extra_reg[] =
  {
    UINT32_C(0x7ec13000), UINT32_C(0x1000),
    UINT32_C(0x7ec14000), UINT32_C(0x100)
  };
  int index;

  reset_work();
  set_string("/", "compatible", "raspberrypi,3-model-b");
  expect_failure();

  reset_work();
  set_string("/soc", "compatible", "not-a-simple-bus");
  expect_failure();

  reset_work();
  set_string(VEC_PATH, "compatible", "brcm,bcm2711-vec-other");
  expect_failure();

  reset_work();
  index = add_matching_node("vec-other", "brcm,bcm2711-vec");
  assert(index > 0);
  expect_failure();

  reset_work();
  set_soc_range(UINT32_C(0xfed13000), UINT32_C(0x1000));
  expect_failure();

  reset_work();
  set_soc_range(UINT32_C(0xfec13000), UINT32_C(0xfff));
  expect_failure();

  reset_work();
  set_u32_array(VEC_PATH, "reg", wrong_size, 2u);
  expect_failure();

  reset_work();
  set_u32_array(VEC_PATH, "reg", extra_reg, 4u);
  expect_failure();

  reset_work();
  set_u32_array(VEC_PATH, "interrupts", wrong_number, 3u);
  expect_failure();

  reset_work();
  set_u32_array(VEC_PATH, "interrupts", wrong_flags, 3u);
  expect_failure();

  reset_work();
  set_u32_array(VEC_PATH, "interrupts", extra_irq, 6u);
  expect_failure();

  reset_work();
  delete_property(VEC_PATH, "interrupts");
  expect_failure();
}

static void test_clock_and_power_failures(void)
{
  uint32_t spec[4];
  int index;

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
  spec[0] = (uint32_t)fdt_get_phandle(g_work, node(CLOCKS_PATH));
  spec[1] = 14u;
  set_u32_array(VEC_PATH, "clocks", spec, 2u);
  expect_failure();

  reset_work();
  spec[0] = (uint32_t)fdt_get_phandle(g_work,
                                      node("/interrupt-controller@40041000"));
  spec[1] = 15u;
  set_u32_array(VEC_PATH, "clocks", spec, 2u);
  expect_failure();

  reset_work();
  spec[0] = (uint32_t)fdt_get_phandle(g_work, node(CLOCKS_PATH));
  spec[1] = 15u;
  spec[2] = spec[0];
  spec[3] = 15u;
  set_u32_array(VEC_PATH, "clocks", spec, 4u);
  expect_failure();

  reset_work();
  delete_property(VEC_PATH, "clocks");
  expect_failure();

  reset_work();
  set_string(VEC_PATH, "clock-names", "vec");
  expect_failure();

  reset_work();
  assert(fdt_del_node(g_work, node(POWER_PATH)) == 0);
  expect_failure();

  reset_work();
  set_string(POWER_PATH, "status", "disabled");
  expect_failure();

  reset_work();
  index = add_matching_node("power-other", "raspberrypi,bcm2835-power");
  assert(fdt_setprop_u32(g_work, index, "#power-domain-cells", 1u) == 0);
  expect_failure();

  reset_work();
  set_u32(POWER_PATH, "#power-domain-cells", 0u);
  expect_failure();

  reset_work();
  spec[0] = (uint32_t)fdt_get_phandle(g_work, node(POWER_PATH));
  spec[1] = 6u;
  set_u32_array(VEC_PATH, "power-domains", spec, 2u);
  expect_failure();

  reset_work();
  spec[0] = (uint32_t)fdt_get_phandle(g_work,
                                      node("/interrupt-controller@40041000"));
  spec[1] = 7u;
  set_u32_array(VEC_PATH, "power-domains", spec, 2u);
  expect_failure();

  reset_work();
  delete_property(VEC_PATH, "power-domains");
  expect_failure();

  reset_work();
  spec[0] = (uint32_t)fdt_get_phandle(g_work, node(POWER_PATH));
  spec[1] = 7u;
  spec[2] = 0u;
  set_u32_array(VEC_PATH, "power-domains", spec, 3u);
  expect_failure();
}

static void test_real_base_dtb(const char *path)
{
  struct raspi4b_vec_resources_s result;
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
  assert(raspi4b_vec_resources_parse(
           file, (unsigned int)size, &result) == 0);
  free(file);
  assert(result.present && !result.active && result.node > 0 &&
         result.base == 0u && result.size == 0u && result.irq == 0u &&
         result.clock_id == 0u && result.power_domain == 0u);
  g_scenarios++;
}

int main(int argc, char **argv)
{
  FILE *stream;
  size_t size;

  assert(argc >= 2);
  stream = fopen(argv[1], "rb");
  assert(stream != NULL);
  size = fread(g_raw, 1, sizeof(g_raw), stream);
  assert(size > 0 && fclose(stream) == 0);
  assert(fdt_check_header(g_raw) == 0);
  assert(fdt_open_into(g_raw, g_opened, (int)sizeof(g_opened)) == 0);

  test_inputs_absent_and_disabled();
  test_node_and_window_failures();
  test_clock_and_power_failures();
  if (argc >= 3)
    {
      test_real_base_dtb(argv[2]);
    }
  printf("Pi 4B VEC resource tests passed: %u scenarios\n", g_scenarios);
  return 0;
}
