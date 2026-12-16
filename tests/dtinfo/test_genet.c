/****************************************************************************
 * tests/dtinfo/test_genet.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "../../bsp/arm64/raspi4b/src/raspi4b_genet.h"
#include "sinxos/libs/dtb.h"

#define MAC "/scb/ethernet"
#define MDIO MAC "/mdio"
#define PHY MDIO "/phy"

static int node(void *fdt, const char *path)
{
  int result = fdt_path_offset(fdt, path);
  assert(result >= 0);
  return result;
}

static void cells(void *fdt, const char *path, const char *name,
                  const uint32_t *values, unsigned int count)
{
  fdt32_t encoded[12];
  unsigned int i;

  assert(count <= 12);
  for (i = 0; i < count; i++)
    {
      encoded[i] = cpu_to_fdt32(values[i]);
    }

  assert(fdt_setprop(fdt, node(fdt, path), name, encoded,
                     count * sizeof(encoded[0])) == 0);
}

static void setup(void *fdt)
{
  assert(fdt_add_subnode(fdt, 0, "scb") >= 0);
  assert(fdt_setprop_string(fdt, node(fdt, "/scb"), "compatible",
                            "simple-bus") == 0);
  cells(fdt, "/scb", "#address-cells", (uint32_t[]){2}, 1);
  cells(fdt, "/scb", "#size-cells", (uint32_t[]){2}, 1);
  assert(fdt_setprop(fdt, node(fdt, "/scb"), "ranges", NULL, 0) == 0);
  assert(fdt_add_subnode(fdt, node(fdt, "/scb"), "ethernet") >= 0);
  assert(fdt_setprop_string(fdt, node(fdt, MAC), "compatible",
                            "brcm,bcm2711-genet-v5") == 0);
  assert(fdt_setprop_string(fdt, node(fdt, MAC), "phy-mode",
                            "rgmii-rxid") == 0);
  cells(fdt, MAC, "reg", (uint32_t[]){0, 0xfd580000, 0, 0x10000}, 4);
  cells(fdt, MAC, "#address-cells", (uint32_t[]){1}, 1);
  cells(fdt, MAC, "#size-cells", (uint32_t[]){1}, 1);
  cells(fdt, MAC, "interrupts", (uint32_t[]){0, 157, 4, 0, 158, 4}, 6);
  cells(fdt, MAC, "phy-handle", (uint32_t[]){0x123}, 1);
  assert(fdt_add_subnode(fdt, node(fdt, MAC), "mdio") >= 0);
  assert(fdt_setprop_string(fdt, node(fdt, MDIO), "compatible",
                            "brcm,genet-mdio-v5") == 0);
  cells(fdt, MDIO, "reg", (uint32_t[]){0xe14, 8}, 2);
  cells(fdt, MDIO, "#address-cells", (uint32_t[]){1}, 1);
  cells(fdt, MDIO, "#size-cells", (uint32_t[]){0}, 1);
  assert(fdt_add_subnode(fdt, node(fdt, MDIO), "phy") >= 0);
  cells(fdt, PHY, "reg", (uint32_t[]){1}, 1);
  cells(fdt, PHY, "phandle", (uint32_t[]){0x123}, 1);
}

static void expect_failure(void *fdt, unsigned int size)
{
  struct raspi4b_genet_resources_s before;
  struct raspi4b_genet_resources_s after;

  memset(&before, 0x5a, sizeof(before));
  after = before;
  assert(raspi4b_genet_discover(fdt, size, &after) < 0);
  assert(memcmp(&before, &after, sizeof(after)) == 0);
}

static void check_board_tree(const char *path)
{
  struct raspi4b_genet_resources_s info;
  unsigned long long dma;
  FILE *input = fopen(path, "rb");
  void *fdt;
  long size;

  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  size = ftell(input);
  assert(size > 0);
  rewind(input);
  fdt = malloc((size_t)size);
  assert(fdt != NULL);
  assert(fread(fdt, 1, (size_t)size, input) == (size_t)size);
  assert(fclose(input) == 0);
  assert(raspi4b_genet_discover(fdt, (unsigned int)size, &info) == 0);
  assert(info.address == 0xfd580000 && info.size == 0x10000);
  assert(info.mdio_address == 0xfd580e14 && info.mdio_size == 8);
  assert(info.irq[0] == 189 && info.irq[1] == 190);
  assert(info.irq_flags[0] == 4 && info.irq_flags[1] == 4);
  assert(info.phy_address == 1);
  assert(raspi4b_genet_dma_translate(fdt, (unsigned int)size,
                                    0x1000, 0x1000, &dma) == 0);
  assert(dma == 0x1000);
  assert(raspi4b_genet_dma_translate(fdt, (unsigned int)size,
                                    0x100000000ULL, 1, &dma) == 0);
  assert(dma == 0x100000000ULL);
  assert(raspi4b_genet_dma_translate(fdt, (unsigned int)size,
                                    0xfc000000, 1, &dma) == -ERANGE);
  free(fdt);
  puts("Captured Pi 4B GENET resources passed.");
}

static void check_dma(void *fdt, unsigned int size)
{
  unsigned long long dma = 0xdeadbeef;

  assert(raspi4b_genet_dma_translate(fdt, size, 0x1000, 1, &dma) == -EINVAL);
  assert(dma == 0xdeadbeef);
  assert(fdt_setprop(fdt, node(fdt, "/scb"), "dma-ranges", NULL, 0) == 0);
  assert(raspi4b_genet_dma_translate(fdt, size, 0x1000, 1, &dma) == -EINVAL);
  cells(fdt, "/scb", "dma-ranges",
        (uint32_t[]){0, 0x80000000, 0, 0x1000, 0, 0x1000,
                     1, 0, 0, 0x4000, 0, 0x1000}, 12);
  assert(raspi4b_genet_dma_translate(fdt, size, 0x1800, 0x800, &dma) == 0);
  assert(dma == 0x80000800);
  assert(raspi4b_genet_dma_translate(fdt, size, 0x4000, 0x1000, &dma) == 0);
  assert(dma == 0x100000000ULL);
  assert(raspi4b_genet_dma_translate(fdt, size, 0x1fff, 2, &dma) == -ERANGE);
  assert(raspi4b_genet_dma_translate(fdt, size, 0x2000, 1, &dma) == -ERANGE);
  assert(raspi4b_genet_dma_translate(fdt, size, ~0ULL, 2, &dma) == -EINVAL);
  assert(raspi4b_genet_dma_translate(fdt, size, 0, 0, &dma) == -EINVAL);
  assert(raspi4b_genet_dma_translate(fdt, size, 0, 1, NULL) == -EINVAL);
  assert(dma == 0x100000000ULL);

  cells(fdt, "/scb", "dma-ranges",
        (uint32_t[]){0, 0x80000000, 0, 0x1000, 0, 0x1000,
                     1, 0, 0, 0x1800, 0, 0x1000}, 12);
  assert(raspi4b_genet_dma_translate(fdt, size, 0x1700, 0x200, &dma) == -ERANGE);
  cells(fdt, "/scb", "dma-ranges",
        (uint32_t[]){0, 0x80000000, 0, 0x1000, 0, 0x1000,
                     0, 0x80000800, 0, 0x4000, 0, 0x1000}, 12);
  assert(raspi4b_genet_dma_translate(fdt, size, 0x1700, 0x200, &dma) == -ERANGE);
  cells(fdt, "/scb", "dma-ranges",
        (uint32_t[]){0xffffffff, 0xfffffff0, 0, 0, 0, 0x20}, 6);
  assert(raspi4b_genet_dma_translate(fdt, size, 0, 1, &dma) == -EINVAL);
  cells(fdt, "/scb", "dma-ranges",
        (uint32_t[]){0, 0, 0xffffffff, 0xfffffff0, 0, 0x20}, 6);
  assert(raspi4b_genet_dma_translate(fdt, size, 0, 1, &dma) == -EINVAL);
  cells(fdt, "/scb", "dma-ranges",
        (uint32_t[]){0, 0, 0, 0, 0, 0}, 6);
  assert(raspi4b_genet_dma_translate(fdt, size, 0, 1, &dma) == -EINVAL);
  cells(fdt, "/scb", "dma-ranges", (uint32_t[]){0, 0, 0}, 3);
  assert(raspi4b_genet_dma_translate(fdt, size, 0, 1, &dma) == -EINVAL);
  assert(fdt_setprop(fdt, node(fdt, MAC), "iommus", NULL, 0) == 0);
  assert(raspi4b_genet_dma_translate(fdt, size, 0, 1, &dma) == -ENOTSUP);
  assert(fdt_delprop(fdt, node(fdt, MAC), "iommus") == 0);
  assert(fdt_setprop(fdt, 0, "iommu-map", NULL, 0) == 0);
  assert(raspi4b_genet_dma_translate(fdt, size, 0, 1, &dma) == -ENOTSUP);
  assert(fdt_delprop(fdt, 0, "iommu-map") == 0);
  assert(fdt_setprop_string(fdt, node(fdt, "/scb"), "compatible",
                            "example,other-bus") == 0);
  assert(raspi4b_genet_dma_translate(fdt, size, 0, 1, &dma) == -ENOTSUP);
  assert(fdt_setprop_string(fdt, node(fdt, "/scb"), "compatible",
                            "simple-bus") == 0);
  assert(fdt_delprop(fdt, node(fdt, "/scb"), "dma-ranges") == 0);
  assert(dma == 0x100000000ULL);
}

static void check_mac(void *fdt, unsigned int size)
{
  static const unsigned char local[6] = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
  static const unsigned char assigned[6] = { 0x04, 0xaa, 0xbb, 0xcc, 0xdd, 0xee };
  static const unsigned char zero[6] = { 0 };
  static const unsigned char multicast[6] = { 0x01, 0, 0, 0, 0, 1 };
  unsigned char result[6];
  unsigned char original[6];

  memset(result, 0x5a, sizeof(result));
  memcpy(original, result, sizeof(result));
  assert(raspi4b_genet_mac_address(fdt, size, NULL) == -EINVAL);
  assert(raspi4b_genet_mac_address(fdt, size, result) == -ENOENT);
  assert(memcmp(result, original, sizeof(result)) == 0);
  assert(fdt_setprop(fdt, node(fdt, MAC), "local-mac-address",
                     local, sizeof(local)) == 0);
  assert(raspi4b_genet_mac_address(fdt, size, result) == 0);
  assert(memcmp(result, local, sizeof(result)) == 0);
  assert(fdt_setprop(fdt, node(fdt, MAC), "mac-address",
                     assigned, sizeof(assigned)) == 0);
  assert(raspi4b_genet_mac_address(fdt, size, result) == 0);
  assert(memcmp(result, assigned, sizeof(result)) == 0);

  memcpy(result, original, sizeof(result));
  assert(fdt_setprop(fdt, node(fdt, MAC), "mac-address",
                     assigned, sizeof(assigned) - 1) == 0);
  assert(raspi4b_genet_mac_address(fdt, size, result) == -EINVAL);
  assert(memcmp(result, original, sizeof(result)) == 0);
  assert(fdt_setprop(fdt, node(fdt, MAC), "mac-address",
                     zero, sizeof(zero)) == 0);
  assert(raspi4b_genet_mac_address(fdt, size, result) == -EINVAL);
  assert(fdt_setprop(fdt, node(fdt, MAC), "mac-address",
                     multicast, sizeof(multicast)) == 0);
  assert(raspi4b_genet_mac_address(fdt, size, result) == -EINVAL);
  assert(memcmp(result, original, sizeof(result)) == 0);
  assert(fdt_delprop(fdt, node(fdt, MAC), "mac-address") == 0);
  assert(fdt_delprop(fdt, node(fdt, MAC), "local-mac-address") == 0);
}

int main(int argc, char **argv)
{
  struct raspi4b_genet_resources_s info;
  FILE *input;
  void *fixture;
  void *fdt;
  long size;
  int capacity;

  assert(argc == 2 || argc == 3);
  input = fopen(argv[1], "rb");
  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  size = ftell(input);
  assert(size > 0);
  rewind(input);
  fixture = malloc((size_t)size);
  capacity = (int)size + 8192;
  fdt = malloc((size_t)capacity);
  assert(fixture != NULL && fdt != NULL);
  assert(fread(fixture, 1, (size_t)size, input) == (size_t)size);
  assert(fclose(input) == 0);
  assert(fdt_open_into(fixture, fdt, capacity) == 0);
  setup(fdt);

  assert(raspi4b_genet_discover(fdt, capacity, &info) == 0);
  assert(info.address == 0xfd580000 && info.size == 0x10000);
  assert(info.mdio_address == 0xfd580e14 && info.mdio_size == 8);
  assert(info.irq[0] == 189 && info.irq[1] == 190);
  assert(info.irq_flags[0] == 4 && info.irq_flags[1] == 4);
  assert(info.phy_address == 1);
  assert(raspi4b_genet_discover(fdt, capacity, NULL) == -EINVAL);
  expect_failure(fdt, 40);
  check_dma(fdt, (unsigned int)capacity);
  check_mac(fdt, (unsigned int)capacity);

  cells(fdt, PHY, "reg", (uint32_t[]){32}, 1);
  expect_failure(fdt, capacity);
  cells(fdt, PHY, "reg", (uint32_t[]){1, 2}, 2);
  expect_failure(fdt, capacity);
  cells(fdt, PHY, "reg", (uint32_t[]){1}, 1);
  assert(fdt_setprop_string(fdt, node(fdt, "/scb"), "status", "disabled") == 0);
  expect_failure(fdt, capacity);
  assert(fdt_delprop(fdt, node(fdt, "/scb"), "status") == 0);
  assert(fdt_setprop_string(fdt, node(fdt, MAC), "phy-mode", "rgmii") == 0);
  expect_failure(fdt, capacity);
  assert(fdt_setprop_string(fdt, node(fdt, MAC), "phy-mode", "rgmii-rxid") == 0);
  cells(fdt, MAC, "phy-handle", (uint32_t[]){0x999}, 1);
  expect_failure(fdt, capacity);
  cells(fdt, MAC, "phy-handle", (uint32_t[]){0x123}, 1);
  assert(fdt_add_subnode(fdt, 0, "duplicate") >= 0);
  cells(fdt, "/duplicate", "phandle", (uint32_t[]){0x123}, 1);
  expect_failure(fdt, capacity);
  assert(fdt_del_node(fdt, node(fdt, "/duplicate")) == 0);
  assert(fdt_setprop_string(fdt, node(fdt, MDIO), "compatible",
                            "example,other-mdio") == 0);
  expect_failure(fdt, capacity);
  assert(fdt_setprop_string(fdt, node(fdt, MDIO), "compatible",
                            "brcm,genet-mdio-v5") == 0);
  cells(fdt, MDIO, "reg", (uint32_t[]){0xfffc, 8}, 2);
  expect_failure(fdt, capacity);
  cells(fdt, MDIO, "reg", (uint32_t[]){0xe14, 8, 0xe20, 8}, 4);
  expect_failure(fdt, capacity);
  cells(fdt, MDIO, "reg", (uint32_t[]){0xe14, 8}, 2);
  assert(fdt_setprop(fdt, node(fdt, MAC), "phy-handle", "bad", 3) == 0);
  expect_failure(fdt, capacity);
  cells(fdt, MAC, "phy-handle", (uint32_t[]){0x123}, 1);
  cells(fdt, MAC, "interrupts", (uint32_t[]){0, 157, 4, 0, 157, 4}, 6);
  expect_failure(fdt, capacity);
  cells(fdt, MAC, "interrupts", (uint32_t[]){0, 157, 4}, 3);
  expect_failure(fdt, capacity);

  free(fdt);
  free(fixture);
  if (argc == 3)
    {
      check_board_tree(argv[2]);
    }

  puts("GENET device-tree resource tests passed.");
  return 0;
}
