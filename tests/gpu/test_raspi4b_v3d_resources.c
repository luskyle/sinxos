/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_v3d_resources.h"

#define TREE_SIZE 131072u

static unsigned char g_source[TREE_SIZE];
static unsigned char g_tree[TREE_SIZE];
static unsigned int g_source_size;

static uint32_t cells(uint32_t value)
{
  return cpu_to_fdt32(value);
}

static void fresh_tree(void)
{
  memset(g_tree, 0, sizeof(g_tree));
  assert(fdt_open_into(g_source, g_tree, sizeof(g_tree)) == 0);
}

static int path(const char *name)
{
  int node = fdt_path_offset(g_tree, name);
  assert(node >= 0);
  return node;
}

static uint32_t phandle(const char *name)
{
  uint32_t value = fdt_get_phandle(g_tree, path(name));

  assert(value != 0);
  return value;
}

static void set_u32(const char *node, const char *property, uint32_t value)
{
  assert(fdt_setprop_u32(g_tree, path(node), property, value) == 0);
}

static void set_pair(const char *node, const char *property,
                     uint32_t first, uint32_t second)
{
  uint32_t value[2] = { cells(first), cells(second) };

  assert(fdt_setprop(g_tree, path(node), property, value,
                     sizeof(value)) == 0);
}

static void set_interrupts(const char *node, uint32_t type,
                           uint32_t number, uint32_t flags)
{
  uint32_t value[3] = { cells(type), cells(number), cells(flags) };

  assert(fdt_setprop(g_tree, path(node), "interrupts", value,
                     sizeof(value)) == 0);
}

static void set_reg(const char *node, uint32_t hub, uint32_t core)
{
  uint32_t value[6] =
    {
      cells(hub), cells(0), cells(0x4000),
      cells(core), cells(0), cells(0x4000)
    };

  assert(fdt_setprop(g_tree, path(node), "reg", value, sizeof(value)) == 0);
}

static void disable(const char *node)
{
  assert(fdt_setprop_string(g_tree, path(node), "status", "disabled") == 0);
}

static int discover(struct raspi4b_v3d_resources_s *result)
{
  return raspi4b_v3d_resources_discover(g_tree, fdt_totalsize(g_tree),
                                        result);
}

int main(int argc, char **argv)
{
  static const char *const v3d = "/v3dbus/v3d@7ec04000";
  static const char *const bus = "/v3dbus";
  static const char *const pm = "/soc/watchdog@7e100000";
  static const char *const clock = "/soc/cprman@7e101000";
  struct raspi4b_v3d_resources_s result;
  int original;
  int copies;

  assert(argc >= 2);
  FILE *input = fopen(argv[1], "rb");
  assert(input != NULL);
  g_source_size = (unsigned int)fread(g_source, 1, sizeof(g_source), input);
  assert(g_source_size > 0 && fclose(input) == 0 &&
         fdt_check_full(g_source, g_source_size) == 0);

  fresh_tree();
  memset(&result, 0xa5, sizeof(result));
  assert(raspi4b_v3d_resources_discover(NULL, g_source_size, &result) ==
         -EINVAL);
  assert(raspi4b_v3d_resources_discover(g_tree, g_source_size, NULL) ==
         -EINVAL);
  assert(raspi4b_v3d_resources_discover(g_tree, 4, &result) == -EINVAL);

  fresh_tree();
  original = discover(&result);
  if (original != 0)
    {
      fprintf(stderr, "valid V3D fixture rejected: %d\n", original);
    }
  assert(original == 0);
  assert(result.node == path(v3d) &&
         result.hub_base == RASPI4B_V3D_HUB_ADDRESS &&
         result.core_base == RASPI4B_V3D_CORE0_ADDRESS &&
         result.hub_size == RASPI4B_V3D_WINDOW_SIZE &&
         result.core_size == RASPI4B_V3D_WINDOW_SIZE &&
         result.irq == RASPI4B_V3D_IRQ &&
         result.clock_id == RASPI4B_V3D_CLOCK_ID &&
         result.power_domain == RASPI4B_V3D_POWER_DOMAIN &&
         result.reset_id == RASPI4B_V3D_RESET_ID);

#define RESET_CASE() do { fresh_tree(); memset(&result, 0xa5, sizeof(result)); } while (0)
#define EXPECT_FAIL(call) do { assert((call) < 0); } while (0)

  RESET_CASE();
  disable(v3d);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  assert(discover(&result) == 0);
  assert(result.irq == RASPI4B_V3D_IRQ);
  RESET_CASE();
  assert(fdt_delprop(g_tree, path(v3d), "compatible") == 0);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  assert(fdt_setprop_string(g_tree, path(v3d), "compatible",
                            "brcm,2712-v3d") == 0);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  copies = fdt_add_subnode(g_tree, path(bus), "v3d@7ec08000");
  assert(copies >= 0);
  assert(fdt_setprop_string(g_tree, copies, "compatible",
                            "brcm,2711-v3d") == 0);
  EXPECT_FAIL(discover(&result));

  RESET_CASE();
  assert(fdt_setprop_string(g_tree, path(v3d), "reg-names", "core0") == 0);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  set_reg(v3d, 0x7ec01000, 0x7ec04000);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  set_reg(v3d, 0x7ec00000, 0x7ec08000);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  {
    uint32_t value[4] = { cells(0x7ec00000), cells(0), cells(0x2000),
                          cells(0x7ec04000) };
    assert(fdt_setprop(g_tree, path(v3d), "reg", value, sizeof(value)) == 0);
    EXPECT_FAIL(discover(&result));
  }
  RESET_CASE();
  {
    uint32_t value[9] = { cells(0x7ec00000), cells(0), cells(0x4000),
                          cells(0x7ec04000), cells(0), cells(0x4000),
                          cells(0x7ec08000), cells(0), cells(0x4000) };
    assert(fdt_setprop(g_tree, path(v3d), "reg", value, sizeof(value)) == 0);
    EXPECT_FAIL(discover(&result));
  }

  RESET_CASE();
  assert(fdt_delprop(g_tree, path(v3d), "interrupts") == 0);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  set_interrupts(v3d, 0, 73, 4);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  set_interrupts(v3d, 0, 74, 1);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  {
    uint32_t value[6] = { cells(0), cells(74), cells(4),
                          cells(0), cells(75), cells(4) };
    assert(fdt_setprop(g_tree, path(v3d), "interrupts", value,
                       sizeof(value)) == 0);
    EXPECT_FAIL(discover(&result));
  }

  RESET_CASE();
  set_pair(v3d, "power-domains", phandle(pm), 2);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  set_pair(v3d, "power-domains", 1, 1);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  set_pair(v3d, "resets", phandle(pm), 1);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  set_u32(v3d, "resets", phandle(pm));
  EXPECT_FAIL(discover(&result));

  RESET_CASE();
  set_pair(v3d, "clocks", phandle(clock), 6);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  set_pair(v3d, "clocks", 1, 5);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  set_u32(v3d, "clocks", phandle(clock));
  EXPECT_FAIL(discover(&result));

  RESET_CASE();
  disable(pm);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  assert(fdt_delprop(g_tree, path(pm), "#power-domain-cells") == 0);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  assert(fdt_delprop(g_tree, path(pm), "#reset-cells") == 0);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  assert(fdt_setprop_string(g_tree, path(pm), "compatible",
                            "brcm,bcm2711-pm") == 0);
  EXPECT_FAIL(discover(&result));

  RESET_CASE();
  disable(clock);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  assert(fdt_delprop(g_tree, path(clock), "#clock-cells") == 0);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  assert(fdt_setprop_string(g_tree, path(clock), "compatible",
                            "wrong,clock") == 0);
  EXPECT_FAIL(discover(&result));

  RESET_CASE();
  assert(fdt_setprop_string(g_tree, path(bus), "compatible",
                            "wrong,bus") == 0);
  EXPECT_FAIL(discover(&result));
  RESET_CASE();
  {
    uint32_t value[5] = { cells(0x7c500000), cells(0), cells(0xfc500000),
                          cells(0), cells(0x2600000) };
    assert(fdt_setprop(g_tree, path(bus), "ranges", value,
                       sizeof(value)) == 0);
    EXPECT_FAIL(discover(&result));
  }
  RESET_CASE();
  original = path(v3d);
  assert(fdt_set_name(g_tree, original, "different") == 0);
  EXPECT_FAIL(discover(&result));

  if (argc >= 3)
    {
      FILE *actual = fopen(argv[2], "rb");
      assert(actual != NULL);
      g_source_size = (unsigned int)fread(g_source, 1, sizeof(g_source),
                                           actual);
      assert(g_source_size > 0 && fclose(actual) == 0);
      fresh_tree();
      memset(&result, 0xa5, sizeof(result));
      assert(discover(&result) == -ENODEV);
    }

#undef RESET_CASE
#undef EXPECT_FAIL
  return 0;
}
