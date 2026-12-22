// SPDX-License-Identifier: Apache-2.0

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_csi_dsi_resources.h"

#define BLOB_CAPACITY (128u * 1024u)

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

static void replace_remote(const char *path, const char *target)
{
  int target_node = node(target);
  uint32_t phandle = fdt_get_phandle(g_work, target_node);

  assert(phandle != 0);
  set_u32(path, "remote-endpoint", phandle);
}

static void parse_ok(struct raspi4b_csi_dsi_resources_s *result)
{
  int ret;

  memset(result, 0xa5, sizeof(*result));
  ret = raspi4b_csi_dsi_resources_parse(
    g_work, fdt_totalsize(g_work), result);
  if (ret != 0)
    {
      fprintf(stderr, "unexpected parse failure: %d (%s)\n", ret,
              fdt_strerror(ret));
    }
  assert(ret == 0);
  g_scenarios++;
}

static void expect_failure(void)
{
  struct raspi4b_csi_dsi_resources_s before;
  struct raspi4b_csi_dsi_resources_s after;

  memset(&before, 0x5a, sizeof(before));
  after = before;
  assert(raspi4b_csi_dsi_resources_parse(
           g_work, fdt_totalsize(g_work), &after) < 0);
  assert(memcmp(&before, &after, sizeof(before)) == 0);
  g_scenarios++;
}

static void check_lanes(const uint8_t *lanes, unsigned int count,
                        const uint8_t *expected)
{
  assert(memcmp(lanes, expected, count) == 0);
  if (count < RASPI4B_VIDEO_MAX_LANES)
    {
      uint8_t zero = 0;

      assert(memcmp(lanes + count, &zero, 1) == 0);
    }
}

static void check_all_enabled(const struct raspi4b_csi_dsi_resources_s *r)
{
  static const uint8_t two_lanes[] = { 1, 2 };
  static const uint8_t four_lanes[] = { 1, 2, 3, 4 };
  unsigned int index;

  assert(r->active_count == 4);
  assert(r->csi[0].present && r->csi[0].active &&
         r->csi[0].base == 0x7e800000u && r->csi[0].size == 0x800u &&
         r->csi[0].control_base == 0x7e802000u &&
         r->csi[0].control_size == 4u && r->csi[0].irq == 134u &&
         r->csi[0].lp_clock == 0x2du && r->csi[0].vpu_clock == 4u &&
         r->csi[0].power_domain == 0x0cu && r->csi[0].lane_count == 2u &&
         r->csi[0].clock_noncontinuous);
  assert(r->csi[1].present && r->csi[1].active &&
         r->csi[1].base == 0x7e801000u && r->csi[1].size == 0x800u &&
         r->csi[1].control_base == 0x7e802004u &&
         r->csi[1].control_size == 4u && r->csi[1].irq == 135u &&
         r->csi[1].lp_clock == 0x2eu && r->csi[1].vpu_clock == 4u &&
         r->csi[1].power_domain == 0x0du && r->csi[1].lane_count == 2u &&
         r->csi[1].clock_noncontinuous);
  assert(r->dsi[0].present && r->dsi[0].active &&
         r->dsi[0].base == 0x7e209000u && r->dsi[0].size == 0x78u &&
         r->dsi[0].irq == 132u && r->dsi[0].phy_clock == 0x22u &&
         r->dsi[0].escape_clock == 0x2fu &&
         r->dsi[0].pixel_clock == 0x31u &&
         r->dsi[0].power_domain == 0x11u &&
         r->dsi[0].lane_count == 2u && r->dsi[0].clock_noncontinuous);
  assert(r->dsi[1].present && r->dsi[1].active &&
         r->dsi[1].base == 0x7e700000u && r->dsi[1].size == 0x8cu &&
         r->dsi[1].irq == 140u && r->dsi[1].phy_clock == 0x23u &&
         r->dsi[1].escape_clock == 0x30u &&
         r->dsi[1].pixel_clock == 0x32u &&
         r->dsi[1].power_domain == 0x12u &&
         r->dsi[1].lane_count == 4u && !r->dsi[1].clock_noncontinuous);
  check_lanes(r->csi[0].data_lanes, 2, two_lanes);
  check_lanes(r->csi[1].data_lanes, 2, two_lanes);
  check_lanes(r->dsi[0].data_lanes, 2, two_lanes);
  check_lanes(r->dsi[1].data_lanes, 4, four_lanes);
  for (index = 0; index < 2; index++)
    {
      assert(r->csi[index].node > 0 && r->csi[index].endpoint > 0 &&
             r->csi[index].remote_endpoint > 0);
      assert(r->dsi[index].node > 0 && r->dsi[index].endpoint > 0 &&
             r->dsi[index].remote_endpoint > 0);
    }
}

static void test_inputs_and_disabled(void)
{
  struct raspi4b_csi_dsi_resources_s result;
  struct raspi4b_csi_dsi_resources_s original;

  memset(&original, 0x3c, sizeof(original));
  result = original;
  assert(raspi4b_csi_dsi_resources_parse(
           g_work, fdt_totalsize(g_work), NULL) == -EINVAL);
  assert(memcmp(&original, &result, sizeof(original)) == 0);
  assert(raspi4b_csi_dsi_resources_parse(NULL, 0, &result) == -EINVAL);
  assert(memcmp(&original, &result, sizeof(original)) == 0);

  reset_work();
  set_string("/soc/dsi@7e209000", "status", "disabled");
  set_string("/soc/dsi@7e700000", "status", "disabled");
  set_string("/soc/csi@7e800000", "status", "disabled");
  set_string("/soc/csi@7e801000", "status", "disabled");
  parse_ok(&result);
  assert(result.active_count == 0);
  assert(result.csi[0].present && !result.csi[0].active &&
         result.csi[1].present && !result.csi[1].active &&
         result.dsi[0].present && !result.dsi[0].active &&
         result.dsi[1].present && !result.dsi[1].active);
  assert(result.csi[0].node > 0 && result.csi[1].node > 0 &&
         result.dsi[0].node > 0 && result.dsi[1].node > 0);
  assert(result.csi[0].base == 0 && result.csi[1].base == 0 &&
         result.dsi[0].base == 0 && result.dsi[1].base == 0);
}

static void test_absent_and_enabled(void)
{
  struct raspi4b_csi_dsi_resources_s result;

  reset_work();
  assert(fdt_del_node(g_work, node("/soc/dsi@7e209000")) == 0);
  parse_ok(&result);
  assert(!result.dsi[0].present && !result.dsi[0].active);
  assert(result.active_count == 3);
  assert(result.dsi[1].active && result.csi[0].active &&
         result.csi[1].active);

  reset_work();
  parse_ok(&result);
  check_all_enabled(&result);
}

static void test_graph_variants(void)
{
  static const uint32_t local_two[] = { 1, 2 };
  static const uint32_t two[] = { 1, 2 };
  static const uint8_t normalized_two[] = { 1, 2 };
  struct raspi4b_csi_dsi_resources_s result;

  /* A bridge without endpoint lane properties is a legal DSI graph. */
  reset_work();
  delete_property("/soc/dsi@7e700000/bridge@0/ports/port@0/endpoint",
                  "data-lanes");
  parse_ok(&result);
  assert(result.dsi[1].active && result.dsi[1].lane_count == 0);

  /* DSI controllers can also state the same lanes on both endpoints. */
  reset_work();
  set_u32_array("/soc/dsi@7e209000/port/endpoint", "data-lanes",
                local_two, 2);
  parse_ok(&result);
  assert(result.dsi[0].lane_count == 2);

  /* CSI clock-lanes is optional on endpoints, but zero when present. */
  reset_work();
  delete_property("/soc/csi@7e800000/port/endpoint", "clock-lanes");
  delete_property("/soc/camera@10/port/endpoint", "clock-lanes");
  parse_ok(&result);
  assert(result.csi[0].active);

  /* Only the first endpoint property supplies the normalized lanes. */
  reset_work();
  set_u32_array("/soc/dsi@7e209000/port/endpoint", "data-lanes",
                two, 2);
  parse_ok(&result);
  check_lanes(result.dsi[0].data_lanes, 2, normalized_two);
}

static void test_controller_and_provider_failures(void)
{
  uint32_t cprman_phandle;
  int duplicate;
  unsigned int index;

  for (index = 0; index < 4; index++)
    {
      reset_work();
      duplicate = fdt_add_subnode(g_work, node("/soc"), "duplicate");
      assert(duplicate >= 0);
      assert(fdt_setprop_string(
               g_work, duplicate, "compatible",
               index == 0 ? "brcm,bcm2835-dsi0" :
               index == 1 ? "brcm,bcm2711-dsi1" :
                            "brcm,bcm2835-unicam") == 0);
      expect_failure();
    }

  reset_work();
  duplicate = fdt_add_subnode(g_work, node("/soc"), "duplicate-cprman");
  assert(duplicate >= 0);
  assert(fdt_setprop_string(g_work, duplicate, "compatible",
                            "brcm,bcm2711-cprman") == 0);
  expect_failure();

  reset_work();
  duplicate = fdt_add_subnode(g_work, node("/soc"), "duplicate-pm");
  assert(duplicate >= 0);
  assert(fdt_setprop_string(g_work, duplicate, "compatible",
                            "brcm,bcm2711-pm") == 0);
  expect_failure();

  reset_work();
  cprman_phandle = fdt_get_phandle(g_work, node("/soc/cprman@7e101000"));
  assert(cprman_phandle != 0);
  set_u32("/soc/interrupt-controller@40041000", "phandle", cprman_phandle);
  expect_failure();

  reset_work();
  set_string("/", "compatible", "raspberrypi,3-model-b");
  expect_failure();

  reset_work();
  set_u32("/soc", "#address-cells", 2);
  expect_failure();

  reset_work();
  set_u32("/soc/dsi@7e209000", "reg", 0x7e208000u);
  expect_failure();

  reset_work();
  {
    static const uint32_t bad_reg[] =
      { 0x7e209000u, 0x78u, 0x7e20a000u, 4u };

    set_u32_array("/soc/dsi@7e209000", "reg", bad_reg, 4);
  }
  expect_failure();

  reset_work();
  {
    static const uint32_t bad_irq[] = { 0, 101, 4 };

    set_u32_array("/soc/dsi@7e209000", "interrupts", bad_irq, 3);
  }
  expect_failure();

  reset_work();
  set_u32("/soc/dsi@7e209000", "clocks", 0);
  expect_failure();

  reset_work();
  {
    static const uint32_t bad_clocks[] =
      { 0, 0x23u, 0, 0x2fu, 0, 0x31u };

    set_u32_array("/soc/dsi@7e209000", "clocks", bad_clocks, 6);
  }
  expect_failure();

  reset_work();
  set_string("/soc/dsi@7e209000", "clock-names", "phy");
  expect_failure();

  reset_work();
  set_u32("/soc/cprman@7e101000", "#clock-cells", 2);
  expect_failure();

  reset_work();
  set_u32("/soc/dsi@7e209000", "power-domains", 0);
  expect_failure();

  reset_work();
  {
    static const uint32_t bad_domain[] = { 0, 0x13u };

    set_u32_array("/soc/dsi@7e209000", "power-domains",
                  bad_domain, 2);
  }
  expect_failure();

  reset_work();
  set_u32("/soc/watchdog@7e100000", "#power-domain-cells", 2);
  expect_failure();

  reset_work();
  set_u32("/soc/firmware/clocks", "#clock-cells", 2);
  expect_failure();
}

static void test_graph_failures(void)
{
  static const uint32_t lane_zero[] = { 0 };
  static const uint32_t lane_duplicate[] = { 1, 1 };
  static const uint32_t lane_large[] = { 5 };
  static const uint32_t lane_reversed[] = { 2, 1 };
  static const uint32_t lane_five[] = { 1, 2, 3, 4, 5 };
  static const uint32_t lane_mismatch[] = { 1, 3 };
  static const uint32_t clock_one[] = { 1 };
  unsigned char bad_byte = 1;
  int bad_node;

  reset_work();
  delete_property("/soc/dsi@7e209000/port/endpoint", "remote-endpoint");
  expect_failure();

  reset_work();
  assert(fdt_setprop(g_work, node("/soc/dsi@7e209000/port/endpoint"),
                     "remote-endpoint", &bad_byte, 1) == 0);
  expect_failure();

  reset_work();
  set_u32("/soc/dsi@7e209000/port/endpoint", "remote-endpoint", 0xffffu);
  expect_failure();

  reset_work();
  {
    uint32_t self = fdt_get_phandle(
      g_work, node("/soc/dsi@7e209000/port/endpoint"));

    assert(self != 0);
    set_u32("/soc/dsi@7e209000/port/endpoint", "remote-endpoint", self);
  }
  expect_failure();

  reset_work();
  replace_remote("/soc/dsi@7e209000/panel@0/port/endpoint",
                 "/soc/dsi@7e209000/panel@0/port/endpoint");
  expect_failure();

  reset_work();
  replace_remote("/soc/dsi@7e209000/port/endpoint",
                 "/soc/interrupt-controller@40041000");
  expect_failure();

  reset_work();
  set_string("/soc/dsi@7e209000/panel@0", "status", "disabled");
  expect_failure();

  reset_work();
  set_string("/soc/dsi@7e209000/port/endpoint", "status", "disabled");
  expect_failure();

  reset_work();
  bad_node = fdt_add_subnode(g_work, node("/soc/dsi@7e209000"), "port@1");
  assert(bad_node >= 0);
  expect_failure();

  reset_work();
  bad_node = fdt_add_subnode(g_work, node("/soc/dsi@7e209000"), "endpoint");
  assert(bad_node >= 0);
  expect_failure();

  reset_work();
  set_u32_array("/soc/dsi@7e209000/panel@0/port/endpoint",
                "data-lanes", lane_zero, 1);
  expect_failure();

  reset_work();
  set_u32_array("/soc/dsi@7e209000/panel@0/port/endpoint",
                "data-lanes", lane_duplicate, 2);
  expect_failure();

  reset_work();
  set_u32_array("/soc/dsi@7e209000/panel@0/port/endpoint",
                "data-lanes", lane_large, 1);
  expect_failure();

  reset_work();
  set_u32_array("/soc/dsi@7e209000/panel@0/port/endpoint",
                "data-lanes", lane_reversed, 2);
  expect_failure();

  reset_work();
  set_u32_array("/soc/dsi@7e209000/panel@0/port/endpoint",
                "data-lanes", lane_five, 5);
  expect_failure();

  reset_work();
  set_u32_array("/soc/dsi@7e209000/port/endpoint",
                "data-lanes", lane_mismatch, 2);
  expect_failure();

  reset_work();
  set_u32_array("/soc/dsi@7e209000/panel@0/port/endpoint",
                "clock-lanes", clock_one, 1);
  expect_failure();

  reset_work();
  assert(fdt_setprop(g_work,
                     node("/soc/dsi@7e209000/panel@0/port/endpoint"),
                     "clock-noncontinuous", &bad_byte, 1) == 0);
  expect_failure();

  reset_work();
  delete_property("/soc/csi@7e800000/port/endpoint", "data-lanes");
  expect_failure();

  reset_work();
  set_u32_array("/soc/camera@10/port/endpoint",
                "data-lanes", lane_mismatch, 2);
  expect_failure();

  reset_work();
  set_string("/soc/camera@36", "status", "disabled");
  expect_failure();

  reset_work();
  set_u32("/soc/csi@7e801000", "brcm,num-data-lanes", 3);
  expect_failure();
}

static void test_real_base_dtb(const char *path)
{
  struct raspi4b_csi_dsi_resources_s result;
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
  assert(raspi4b_csi_dsi_resources_parse(file, (unsigned int)size,
                                         &result) == 0);
  free(file);
  assert(result.active_count == 0);
  assert(result.csi[0].present && !result.csi[0].active &&
         result.csi[1].present && !result.csi[1].active &&
         result.dsi[0].present && !result.dsi[0].active &&
         result.dsi[1].present && !result.dsi[1].active);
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

  test_inputs_and_disabled();
  test_absent_and_enabled();
  test_graph_variants();
  test_controller_and_provider_failures();
  test_graph_failures();
  if (argc == 3)
    {
      test_real_base_dtb(argv[2]);
    }

  printf("CSI/DSI resource tests passed: %u scenarios.\n", g_scenarios);
  return 0;
}
