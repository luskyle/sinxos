/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_hdmi_resources.h"

#define CAPACITY (128u * 1024u)
#define HDMI0 "/soc/hdmi@7ef00700"
#define HDMI1 "/soc/hdmi@7ef05700"

static unsigned char g_raw[CAPACITY];
static unsigned char g_open[CAPACITY];
static unsigned char g_work[CAPACITY];
static unsigned int g_scenarios;

static int node(const char *path)
{
  int ret = fdt_path_offset(g_work, path);
  assert(ret >= 0);
  return ret;
}

static void reset(void)
{
  memcpy(g_work, g_open, sizeof(g_work));
}

static void set_u32(const char *path, const char *name, uint32_t value)
{
  assert(fdt_setprop_u32(g_work, node(path), name, value) == 0);
}

static void set_str(const char *path, const char *name, const char *value)
{
  assert(fdt_setprop_string(g_work, node(path), name, value) == 0);
}

static void set_u32s(const char *path, const char *name,
                     const uint32_t *values, unsigned int count)
{
  uint32_t encoded[24];
  unsigned int index;

  assert(count <= sizeof(encoded) / sizeof(encoded[0]));
  for (index = 0; index < count; index++)
    {
      encoded[index] = cpu_to_fdt32(values[index]);
    }
  assert(fdt_setprop(g_work, node(path), name, encoded,
                     (int)(count * sizeof(encoded[0]))) == 0);
}

static void parse_ok(struct raspi4b_hdmi_resources_s *result)
{
  int ret = raspi4b_hdmi_resources_parse(
    g_work, (unsigned int)fdt_totalsize(g_work), result);
  if (ret != 0)
    {
      fprintf(stderr, "unexpected HDMI resource parse failure: %d (%s)\n",
              ret, fdt_strerror(ret));
    }
  assert(ret == 0);
  g_scenarios++;
}

static void fail(void)
{
  struct raspi4b_hdmi_resources_s before;
  struct raspi4b_hdmi_resources_s after;

  memset(&before, 0x5a, sizeof(before));
  after = before;
  if (raspi4b_hdmi_resources_parse(
        g_work, (unsigned int)fdt_totalsize(g_work), &after) >= 0)
    {
      fprintf(stderr, "unexpected HDMI resource failure accepted: %u\n",
              g_scenarios);
      assert(false);
    }
  assert(memcmp(&before, &after, sizeof(before)) == 0);
  g_scenarios++;
}

static void test_active_disabled_absent(void)
{
  struct raspi4b_hdmi_resources_s result;

  reset();
  parse_ok(&result);
  assert(result.port[0].present && result.port[0].active &&
         result.port[1].present && result.port[1].active);
  assert(result.port[0].window[0].base == UINT32_C(0xfef00700) &&
         result.port[0].window[0].size == 0x300u &&
         result.port[0].window[9].base == UINT32_C(0xfef00100) &&
         result.port[0].window[9].size == 0x30u);
  assert(result.port[1].window[0].base == UINT32_C(0xfef05700) &&
         result.port[1].window[7].base == UINT32_C(0xfef09300) &&
         result.port[0].audio_dma == UINT32_C(0x41fa000a) &&
         result.port[1].audio_dma == UINT32_C(0x41fa0011));
  assert(result.port[0].l2_line[0] == 0u &&
         result.port[0].l2_line[5] == 5u &&
         result.port[1].l2_line[0] == 8u &&
         result.port[1].l2_line[5] == 11u);
  assert(result.port[0].ddc_bsc.base == UINT32_C(0xfef04500) &&
         result.port[0].ddc_auto.base == UINT32_C(0xfef00b00) &&
         result.port[1].ddc_bsc.base == UINT32_C(0xfef09500) &&
         result.port[1].ddc_auto.base == UINT32_C(0xfef05b00));
  assert(result.port[0].wifi_coexistence &&
         !result.port[1].wifi_coexistence);

  reset();
  set_str(HDMI0, "status", "disabled");
  set_str(HDMI1, "status", "disabled");
  set_u32(HDMI0, "reg", 0u);
  parse_ok(&result);
  assert(result.port[0].present && !result.port[0].active &&
         result.port[1].present && !result.port[1].active &&
         result.port[0].window[0].base == 0u);

  reset();
  assert(fdt_del_node(g_work, node(HDMI0)) == 0);
  assert(fdt_del_node(g_work, node(HDMI1)) == 0);
  parse_ok(&result);
  assert(!result.port[0].present && !result.port[1].present);
}

static void test_node_window_and_clock_failures(void)
{
  static const uint32_t wrong_regs[] =
  {
    UINT32_C(0x7ed00700), 0x300u, UINT32_C(0x7ef00300), 0x200u,
    UINT32_C(0x7ef00f00), 0x80u, UINT32_C(0x7ef00f80), 0x80u,
    UINT32_C(0x7ef01b00), 0x200u, UINT32_C(0x7ef01f00), 0x400u,
    UINT32_C(0x7ef00200), 0x80u, UINT32_C(0x7ef04300), 0x100u,
    UINT32_C(0x7ef20000), 0x100u, UINT32_C(0x7ef00100), 0x30u
  };
  uint32_t bad_clocks[] = { 0u, 13u, 0u, 14u, 0u, 0u, 0u };
  uint32_t fw;
  uint32_t dvp;
  uint32_t fixed;
  int index;

  reset();
  set_str("/", "compatible", "raspberrypi,3-model-b");
  fail();
  reset();
  set_str(HDMI0, "compatible", "brcm,bcm2711-hdmi-x");
  fail();
  reset();
  index = fdt_add_subnode(g_work, 0, "hdmi-copy");
  assert(index > 0);
  assert(fdt_setprop_string(g_work, index, "compatible",
                            "brcm,bcm2711-hdmi0") == 0);
  fail();
  reset();
  set_u32s(HDMI0, "reg", wrong_regs, 20u);
  fail();
  reset();
  set_u32(HDMI0, "reg", 0u);
  fail();
  reset();
  assert(fdt_delprop(g_work, node(HDMI1), "reg-names") == 0);
  fail();
  reset();
  assert(fdt_setprop_string(g_work, node(HDMI0), "clock-names",
                            "hdmi") == 0);
  fail();
  reset();
  fw = (uint32_t)fdt_get_phandle(g_work, node("/soc/firmware/clocks"));
  dvp = (uint32_t)fdt_get_phandle(g_work, node("/soc/clock@7ef00000"));
  fixed = (uint32_t)fdt_get_phandle(g_work, node("/clk-27M"));
  bad_clocks[0] = fw;
  bad_clocks[1] = 14u;
  bad_clocks[2] = fw;
  bad_clocks[3] = 14u;
  bad_clocks[4] = dvp;
  bad_clocks[5] = 0u;
  bad_clocks[6] = fixed;
  set_u32s(HDMI0, "clocks", bad_clocks, 7u);
  fail();
  reset();
  set_u32("/clk-27M", "clock-frequency", UINT32_C(26000000));
  fail();
  reset();
  set_u32(HDMI0, "resets", UINT32_C(0xdead));
  fail();
  reset();
  set_str("/soc/firmware/clocks", "status", "disabled");
  fail();
}

static void test_irq_ddc_dma_and_l2_failures(void)
{
  static const uint32_t bad_irq[] = { 0u, 1u, 2u, 3u, 4u, 6u };
  static const uint32_t bad_l2_irq[] = { 0u, 95u, 1u };
  uint32_t bad_dma[] = { 0u, UINT32_C(0x41fa000b) };
  uint32_t ddc_phandle;

  reset();
  set_u32s(HDMI1, "interrupts", bad_irq, 6u);
  fail();
  reset();
  ddc_phandle = (uint32_t)fdt_get_phandle(g_work,
                                          node("/soc/hdmi@7ef05700"));
  set_u32(HDMI0, "interrupt-parent", ddc_phandle);
  fail();
  reset();
  set_str("/soc/interrupt-controller@7ef00100", "status", "disabled");
  fail();
  reset();
  set_u32s("/soc/interrupt-controller@7ef00100", "interrupts",
           bad_l2_irq, 3u);
  fail();
  reset();
  set_u32("/soc/interrupt-controller@7ef00100", "reg", 0u);
  fail();
  reset();
  set_str("/soc/i2c@7ef04500", "status", "disabled");
  fail();
  reset();
  set_u32("/soc/i2c@7ef09500", "clock-frequency", UINT32_C(100000));
  fail();
  reset();
  ddc_phandle = (uint32_t)fdt_get_phandle(g_work, node("/soc/i2c@7ef04500"));
  set_u32(HDMI1, "ddc", ddc_phandle);
  fail();
  reset();
  bad_dma[0] = (uint32_t)fdt_get_phandle(
    g_work, node("/soc/dma-controller@7e007000"));
  set_u32s(HDMI0, "dmas", bad_dma, 2u);
  fail();
  reset();
  set_str(HDMI0, "dma-names", "wrong");
  fail();
  reset();
  set_u32(HDMI0, "wifi-2.4ghz-coexistence", 1u);
  fail();
}

static void test_base(const char *path)
{
  struct raspi4b_hdmi_resources_s result;
  FILE *stream = fopen(path, "rb");
  long size;
  unsigned char *blob;

  if (stream == NULL)
    {
      return;
    }
  assert(fseek(stream, 0, SEEK_END) == 0);
  size = ftell(stream);
  assert(size > 0 && size <= (long)CAPACITY);
  assert(fseek(stream, 0, SEEK_SET) == 0);
  blob = malloc((size_t)size);
  assert(blob != NULL);
  assert(fread(blob, 1, (size_t)size, stream) == (size_t)size);
  assert(fclose(stream) == 0);
  assert(raspi4b_hdmi_resources_parse(blob, (unsigned int)size,
                                      &result) == 0);
  free(blob);
  assert(result.port[0].present && !result.port[0].active &&
         result.port[1].present && !result.port[1].active);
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
  assert(fdt_open_into(g_raw, g_open, (int)sizeof(g_open)) == 0);
  test_active_disabled_absent();
  test_node_window_and_clock_failures();
  test_irq_ddc_dma_and_l2_failures();
  if (argc >= 3)
    {
      test_base(argv[2]);
    }
  printf("Pi 4B HDMI resource tests passed: %u scenarios\n", g_scenarios);
  return 0;
}
