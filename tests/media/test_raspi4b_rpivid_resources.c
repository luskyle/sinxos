/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <libfdt.h>

#include "bsp/arm64/raspi4b/src/raspi4b_rpivid_resources.h"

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

static void set_reg(const char *node, uint32_t intc, uint32_t hevc)
{
  uint32_t value[4] = { cells(intc), cells(0x1000),
                        cells(hevc), cells(0x10000) };
  assert(fdt_setprop(g_tree, path(node), "reg", value, sizeof(value)) == 0);
}

static void set_interrupts(const char *node, uint32_t number, uint32_t flags)
{
  uint32_t value[3] = { cells(0), cells(number), cells(flags) };
  assert(fdt_setprop(g_tree, path(node), "interrupts", value,
                     sizeof(value)) == 0);
}

static void set_clock_pair(const char *node, uint32_t provider,
                           uint32_t cell)
{
  uint32_t value[2] = { cells(provider), cells(cell) };
  assert(fdt_setprop(g_tree, path(node), "clocks", value, sizeof(value)) == 0);
}

static int discover(struct raspi4b_rpivid_resources_s *result)
{
  return raspi4b_rpivid_resources_discover(g_tree, fdt_totalsize(g_tree),
                                           result);
}

int main(int argc, char **argv)
{
  static const char *const codec = "/scb/codec@7eb10000";
  static const char *const clocks = "/soc/firmware/clocks";
  struct raspi4b_rpivid_resources_s result;
  int copies;

  assert(argc >= 2);
  FILE *input = fopen(argv[1], "rb");
  assert(input != NULL);
  g_source_size = (unsigned int)fread(g_source, 1, sizeof(g_source), input);
  assert(g_source_size > 0 && fclose(input) == 0 &&
         fdt_check_full(g_source, g_source_size) == 0);

  fresh_tree();
  memset(&result, 0xa5, sizeof(result));
  assert(raspi4b_rpivid_resources_discover(NULL, g_source_size, &result) ==
         -EINVAL);
  assert(raspi4b_rpivid_resources_discover(g_tree, g_source_size, NULL) ==
         -EINVAL);
  assert(raspi4b_rpivid_resources_discover(g_tree, 4, &result) == -EINVAL);

  fresh_tree();
  assert(discover(&result) == 0);
  assert(result.node == path(codec) &&
         result.intc_base == RASPI4B_RPIVID_INTC_ADDRESS &&
         result.hevc_base == RASPI4B_RPIVID_HEVC_ADDRESS &&
         result.intc_size == RASPI4B_RPIVID_INTC_SIZE &&
         result.hevc_size == RASPI4B_RPIVID_HEVC_SIZE &&
         result.irq == RASPI4B_RPIVID_IRQ &&
         result.clock_id == RASPI4B_RPIVID_CLOCK_ID);

#define RESET_CASE() do { fresh_tree(); memset(&result, 0xa5, sizeof(result)); } while (0)

  RESET_CASE();
  assert(fdt_setprop_string(g_tree, path(codec), "status", "disabled") == 0);
  assert(discover(&result) == -ENODEV);
  RESET_CASE();
  assert(fdt_delprop(g_tree, path(codec), "compatible") == 0);
  assert(discover(&result) == -ENODEV);
  RESET_CASE();
  copies = fdt_add_subnode(g_tree, path("/scb"), "codec@7eb20000");
  assert(copies >= 0);
  assert(fdt_setprop_string(g_tree, copies, "compatible",
                            "raspberrypi,rpivid-vid-decoder") == 0);
  assert(discover(&result) == -ENODEV);

  RESET_CASE();
  assert(fdt_setprop_string(g_tree, path(codec), "reg-names", "hevc") == 0);
  assert(discover(&result) == -EINVAL);
  RESET_CASE();
  set_reg(codec, 0x7eb11000, 0x7eb00000);
  assert(discover(&result) == -EINVAL);
  RESET_CASE();
  set_reg(codec, 0x7eb10000, 0x7eb00100);
  assert(discover(&result) == -EINVAL);
  RESET_CASE();
  {
    uint32_t value[6] = { cells(0x7eb10000), cells(0x1000),
                          cells(0x7eb00000), cells(0x10000),
                          cells(0x7eb20000), cells(0x1000) };
    assert(fdt_setprop(g_tree, path(codec), "reg", value, sizeof(value)) == 0);
    assert(discover(&result) == -EINVAL);
  }

  RESET_CASE();
  set_interrupts(codec, 97, 4);
  assert(discover(&result) == -EINVAL);
  RESET_CASE();
  set_interrupts(codec, 98, 1);
  assert(discover(&result) == -EINVAL);
  RESET_CASE();
  {
    uint32_t value[6] = { cells(0), cells(98), cells(4),
                          cells(0), cells(99), cells(4) };
    assert(fdt_setprop(g_tree, path(codec), "interrupts", value,
                       sizeof(value)) == 0);
    assert(discover(&result) == -EINVAL);
  }

  RESET_CASE();
  set_clock_pair(codec, phandle(clocks), 12);
  assert(discover(&result) == -EINVAL);
  RESET_CASE();
  set_clock_pair(codec, 1, 11);
  assert(discover(&result) == -EINVAL);
  RESET_CASE();
  {
    uint32_t value = cells(phandle(clocks));
    assert(fdt_setprop(g_tree, path(codec), "clocks", &value,
                       sizeof(value)) == 0);
    assert(discover(&result) == -EINVAL);
  }
  RESET_CASE();
  assert(fdt_setprop_string(g_tree, path(codec), "clock-names", "h264") == 0);
  assert(discover(&result) == -EINVAL);
  RESET_CASE();
  assert(fdt_delprop(g_tree, path(clocks), "#clock-cells") == 0);
  assert(discover(&result) < 0);
  RESET_CASE();
  assert(fdt_setprop_string(g_tree, path(clocks), "compatible",
                            "raspberrypi,firmware-clocks-bad") == 0);
  assert(discover(&result) < 0);

  for (int arg = 2; arg < argc; arg++)
    {
      memset(g_source, 0, sizeof(g_source));
      input = fopen(argv[arg], "rb");
      assert(input != NULL);
      g_source_size = (unsigned int)fread(g_source, 1, sizeof(g_source),
                                            input);
      assert(g_source_size > 0 && fclose(input) == 0 &&
             fdt_check_full(g_source, g_source_size) == 0);
      fresh_tree();
      int actual = discover(&result);
      if (actual != 0)
        {
          fprintf(stderr, "valid RPiVid DTB rejected: %d\n", actual);
        }
      assert(actual == 0);
      assert(result.intc_base == RASPI4B_RPIVID_INTC_ADDRESS &&
             result.hevc_base == RASPI4B_RPIVID_HEVC_ADDRESS);
    }

  return 0;
}
