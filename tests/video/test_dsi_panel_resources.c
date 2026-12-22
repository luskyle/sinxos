/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <libfdt.h>

#include "raspi4b_dsi_panel_resources.h"

#define CAPACITY (128u * 1024u)
#define PANEL "/soc/dsi@7e209000/panel@0"
#define DSI0 "/soc/dsi@7e209000"
#define GPIO "/soc/gpio@7e200000"
#define CPRMAN "/soc/cprman@7e101000"
#define PWM "/soc/pwm@7e20c000"
#define BACKLIGHT "/soc/backlight"

static unsigned char g_raw[CAPACITY];
static unsigned char g_opened[CAPACITY];
static unsigned char g_work[CAPACITY];
static unsigned int g_scenarios;

static void reset(void)
{
  memcpy(g_work, g_opened, sizeof(g_work));
}

static int offset(const char *path)
{
  int ret = fdt_path_offset(g_work, path);

  assert(ret >= 0);
  return ret;
}

static void set_string(const char *path, const char *property,
                       const char *value)
{
  assert(fdt_setprop_string(g_work, offset(path), property, value) == 0);
}

static void set_u32(const char *path, const char *property, uint32_t value)
{
  assert(fdt_setprop_u32(g_work, offset(path), property, value) == 0);
}

static void set_u32s(const char *path, const char *property,
                     const uint32_t *values, unsigned int count)
{
  uint32_t encoded[4];

  assert(count <= 4u);
  for (unsigned int index = 0u; index < count; index++)
    {
      encoded[index] = cpu_to_fdt32(values[index]);
    }
  assert(fdt_setprop(g_work, offset(path), property, encoded,
                     (int)(count * 4u)) == 0);
}

static void parse_ok(const char *compatible,
                     struct raspi4b_dsi_panel_resources_s *result)
{
  int ret = raspi4b_dsi_panel_resources_parse(
    g_work, fdt_totalsize(g_work), compatible, result);

  if (ret != 0)
    {
      fprintf(stderr, "unexpected panel parse failure: %d\n", ret);
    }
  assert(ret == 0);
  g_scenarios++;
}

static void expect_failure(const char *compatible)
{
  struct raspi4b_dsi_panel_resources_s before;
  struct raspi4b_dsi_panel_resources_s after;

  memset(&before, 0x5a, sizeof(before));
  after = before;
  assert(raspi4b_dsi_panel_resources_parse(
           g_work, fdt_totalsize(g_work), compatible, &after) < 0);
  assert(memcmp(&before, &after, sizeof(before)) == 0);
  g_scenarios++;
}

static void test_success_and_absence(void)
{
  struct raspi4b_dsi_panel_resources_s result;

  reset();
  parse_ok("generic,panel-dsi", &result);
  assert(result.present && result.active && result.dsi_index == 0u &&
         result.dsi_node > 0 && result.endpoint > 0 &&
         result.panel_node > 0 && result.gpio_node > 0 &&
         result.backlight_node > 0 && result.backlight_pwm_index == 0u &&
         result.backlight_channel == 0u &&
         result.backlight_period_ns == 1000000u &&
         !result.backlight_inverted && result.reset.present &&
         result.reset.pin == 4u && !result.reset.active_high &&
         result.enable.present && result.enable.pin == 17u &&
         result.enable.active_high);

  reset();
  parse_ok("vendor,absent-panel", &result);
  assert(!result.present && !result.active);

  reset();
  assert(fdt_delprop(g_work, offset(PANEL), "reset-gpios") == 0);
  assert(fdt_delprop(g_work, offset(PANEL), "enable-gpios") == 0);
  parse_ok("generic,panel-dsi", &result);
  assert(result.present && result.active && !result.reset.present &&
         !result.enable.present && result.gpio_node < 0);

  reset();
  assert(fdt_delprop(g_work, offset(PANEL), "backlight") == 0);
  parse_ok("generic,panel-dsi", &result);
  assert(result.present && result.active && result.backlight_node < 0);
}

static void test_inactive_and_unlinked(void)
{
  struct raspi4b_dsi_panel_resources_s result;
  int node;

  reset();
  set_string(PANEL, "status", "disabled");
  parse_ok("generic,panel-dsi", &result);
  assert(result.present && !result.active && result.panel_node == 0);

  reset();
  set_string(DSI0, "status", "disabled");
  parse_ok("generic,panel-dsi", &result);
  assert(result.present && !result.active);

  reset();
  set_string(DSI0, "status", "disabled");
  node = fdt_add_subnode(g_work, 0, "unlinked-panel");
  assert(node >= 0);
  assert(fdt_setprop_string(g_work, node, "compatible",
                            "generic,panel-dsi") == 0);
  parse_ok("generic,panel-dsi", &result);
  assert(result.present && !result.active);

  reset();
  set_string(PANEL, "compatible", "vendor,other-panel");
  node = fdt_add_subnode(g_work, 0, "unlinked-panel");
  assert(node >= 0);
  assert(fdt_setprop_string(g_work, node, "compatible",
                            "generic,panel-dsi") == 0);
  parse_ok("generic,panel-dsi", &result);
  assert(result.present && !result.active);

  reset();
  node = fdt_add_subnode(g_work, offset(DSI0), "panel@1");
  assert(node >= 0);
  assert(fdt_setprop_string(g_work, node, "compatible",
                            "generic,panel-dsi") == 0);
  expect_failure("generic,panel-dsi");
}

static void test_gpio_validation(void)
{
  uint32_t phandle;
  uint32_t cprman;
  uint32_t value[3];

  reset();
  phandle = fdt_get_phandle(g_work, offset(GPIO));
  cprman = fdt_get_phandle(g_work, offset(CPRMAN));
  value[0] = phandle;
  value[1] = 4u;
  value[2] = 2u;
  set_u32s(PANEL, "reset-gpios", value, 3u);
  expect_failure("generic,panel-dsi");

  reset();
  value[1] = 1u;
  value[2] = 0u;
  set_u32s(PANEL, "reset-gpios", value, 3u);
  expect_failure("generic,panel-dsi");

  reset();
  value[1] = 28u;
  set_u32s(PANEL, "reset-gpios", value, 3u);
  expect_failure("generic,panel-dsi");

  reset();
  value[0] = cprman;
  value[1] = 4u;
  value[2] = 0u;
  set_u32s(PANEL, "reset-gpios", value, 3u);
  expect_failure("generic,panel-dsi");

  reset();
  value[0] = phandle;
  set_u32s(PANEL, "reset-gpios", value, 2u);
  expect_failure("generic,panel-dsi");

  reset();
  value[0] = phandle;
  value[1] = 4u;
  value[2] = 0u;
  set_u32s(PANEL, "enable-gpios", value, 3u);
  expect_failure("generic,panel-dsi");

  reset();
  set_string(GPIO, "status", "disabled");
  expect_failure("generic,panel-dsi");

  reset();
  set_u32(GPIO, "#gpio-cells", 1u);
  expect_failure("generic,panel-dsi");

  reset();
  assert(fdt_delprop(g_work, offset(GPIO), "gpio-controller") == 0);
  expect_failure("generic,panel-dsi");
}

static void test_backlight_and_graph(void)
{
  struct raspi4b_dsi_panel_resources_s result;
  uint32_t value[4];
  uint32_t pwm;

  reset();
  pwm = fdt_get_phandle(g_work, offset(PWM));
  value[0] = pwm;
  value[1] = 0u;
  value[2] = 1000000u;
  value[3] = 0u;

  reset();
  set_string(BACKLIGHT, "status", "disabled");
  expect_failure("generic,panel-dsi");

  reset();
  set_u32s(BACKLIGHT, "pwms", value, 3u);
  expect_failure("generic,panel-dsi");

  reset();
  value[1] = 2u;
  set_u32s(BACKLIGHT, "pwms", value, 4u);
  expect_failure("generic,panel-dsi");

  reset();
  value[1] = 0u;
  value[2] = 0u;
  set_u32s(BACKLIGHT, "pwms", value, 4u);
  expect_failure("generic,panel-dsi");

  reset();
  value[2] = 1000000u;
  value[3] = 2u;
  set_u32s(BACKLIGHT, "pwms", value, 4u);
  expect_failure("generic,panel-dsi");

  reset();
  value[0] = fdt_get_phandle(g_work, offset(CPRMAN));
  value[3] = 0u;
  set_u32s(BACKLIGHT, "pwms", value, 4u);
  expect_failure("generic,panel-dsi");

  reset();
  set_string(PWM, "status", "disabled");
  expect_failure("generic,panel-dsi");

  reset();
  set_string(BACKLIGHT, "compatible", "vendor,backlight");
  expect_failure("generic,panel-dsi");

  reset();
  assert(fdt_delprop(g_work, offset(PANEL), "backlight") == 0);
  parse_ok("generic,panel-dsi", &result);
  assert(result.present && result.active && result.backlight_node < 0 &&
         result.backlight_pwm_index == 0u &&
         result.backlight_channel == 0u &&
         result.backlight_period_ns == 0u && !result.backlight_inverted);

  reset();
  set_u32(PANEL "/port/endpoint", "remote-endpoint",
          fdt_get_phandle(g_work,
                          offset("/soc/dsi@7e700000/port/endpoint")));
  expect_failure("generic,panel-dsi");
}

int main(int argc, char **argv)
{
  FILE *stream;
  unsigned int size;

  assert(argc == 2);
  stream = fopen(argv[1], "rb");
  assert(stream != NULL);
  size = (unsigned int)fread(g_raw, 1, sizeof(g_raw), stream);
  assert(size > 0u && !ferror(stream));
  assert(fclose(stream) == 0);
  assert(fdt_check_header(g_raw) == 0);
  assert(fdt_open_into(g_raw, g_opened, sizeof(g_opened)) == 0);

  test_success_and_absence();
  test_inactive_and_unlinked();
  test_gpio_validation();
  test_backlight_and_graph();

  printf("Pi 4B DSI panel resource tests passed: %u scenarios.\n",
         g_scenarios);
  return 0;
}
