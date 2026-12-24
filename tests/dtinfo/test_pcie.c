/****************************************************************************
 * tests/dtinfo/test_pcie.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "../../bsp/arm64/raspi4b/src/raspi4b_pcie.h"

#define PCIE "/scb/pcie"

static int node(void *fdt, const char *path)
{
  int result = fdt_path_offset(fdt, path);
  assert(result >= 0);
  return result;
}

static void cells(void *fdt, const char *path, const char *name,
                  const uint32_t *values, unsigned int count)
{
  fdt32_t encoded[24];
  unsigned int i;

  assert(count <= 24);
  for (i = 0; i < count; i++)
    {
      encoded[i] = cpu_to_fdt32(values[i]);
    }

  assert(fdt_setprop(fdt, node(fdt, path), name, encoded,
                     count * sizeof(encoded[0])) == 0);
}

static void setup(void *fdt)
{
  uint32_t self;

  assert(fdt_add_subnode(fdt, 0, "scb") >= 0);
  assert(fdt_setprop_string(fdt, node(fdt, "/scb"), "compatible",
                            "simple-bus") == 0);
  cells(fdt, "/scb", "#address-cells", (uint32_t[]){2}, 1);
  cells(fdt, "/scb", "#size-cells", (uint32_t[]){2}, 1);
  cells(fdt, "/scb", "ranges",
        (uint32_t[]){0, 0x7c000000, 0, 0xfc000000, 0, 0x03800000,
                     6, 0, 6, 0, 0, 0x80000000}, 12);
  cells(fdt, "/scb", "dma-ranges",
        (uint32_t[]){0, 0, 0, 0, 4, 0}, 6);
  assert(fdt_add_subnode(fdt, node(fdt, "/scb"), "pcie") >= 0);
  self = (uint32_t)node(fdt, PCIE) + 1u;
  cells(fdt, PCIE, "phandle", &self, 1);
  cells(fdt, PCIE, "msi-parent", &self, 1);
  assert(fdt_setprop_string(fdt, node(fdt, PCIE), "interrupt-names",
                            "pcie") == 0);
  assert(fdt_appendprop_string(fdt, node(fdt, PCIE), "interrupt-names",
                               "msi") == 0);
  assert(fdt_setprop(fdt, node(fdt, PCIE), "msi-controller", NULL, 0) == 0);
  assert(fdt_setprop_string(fdt, node(fdt, PCIE), "compatible",
                            "brcm,bcm2711-pcie") == 0);
  cells(fdt, PCIE, "#address-cells", (uint32_t[]){3}, 1);
  cells(fdt, PCIE, "#size-cells", (uint32_t[]){2}, 1);
  cells(fdt, PCIE, "reg", (uint32_t[]){0, 0x7d500000, 0, 0x9310}, 4);
  cells(fdt, PCIE, "interrupts", (uint32_t[]){0, 147, 4, 0, 148, 4}, 6);
  cells(fdt, PCIE, "ranges",
        (uint32_t[]){0x02000000, 0, 0x80000000, 6, 0, 0, 0x80000000}, 7);
  cells(fdt, PCIE, "dma-ranges",
        (uint32_t[]){0x02000000, 4, 0, 0, 0, 0, 0xc0000000}, 7);
}

static void expect_success(void *fdt, unsigned int size)
{
  struct raspi4b_pcie_resources_s info;
  int ret = raspi4b_pcie_resources(fdt, size, &info);

  if (ret != 0)
    {
      fprintf(stderr, "PCIe resource discovery failed: %d\n", ret);
    }

  assert(ret == 0);
  assert(info.address == 0xfd500000 && info.size == 0x9310);
  assert(info.irq[0] == 179 && info.irq[1] == 180);
  assert(info.msi_controller);
  assert(info.irq_flags[0] == 4 && info.irq_flags[1] == 4);
  assert(info.pci_address == 0x80000000 && info.cpu_address == 0x600000000ULL);
  assert(info.window_size == 0x80000000);
  assert(info.dma_address == 0x400000000ULL && info.dma_cpu_address == 0);
  assert(info.dma_size == 0xc0000000);
}

static void expect_board_success(void *fdt, unsigned int size)
{
  struct raspi4b_pcie_resources_s info;

  assert(raspi4b_pcie_resources(fdt, size, &info) == 0);
  assert(info.address == 0xfd500000 && info.size == 0x9310);
  assert(info.irq[0] == 179 && info.irq[1] == 180);
  assert(info.msi_controller);
  assert(info.pci_address == 0x80000000 &&
         info.cpu_address == 0x600000000ULL &&
         info.window_size == 0x80000000);
  assert(info.dma_address == 0 && info.dma_cpu_address == 0 &&
         info.dma_size == 0xc0000000);
}

static void expect_failure(void *fdt, unsigned int size)
{
  struct raspi4b_pcie_resources_s before;
  struct raspi4b_pcie_resources_s after;

  memset(&before, 0x5a, sizeof(before));
  after = before;
  assert(raspi4b_pcie_resources(fdt, size, &after) < 0);
  assert(memcmp(&before, &after, sizeof(after)) == 0);
}

static void check_board_tree(const char *path)
{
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
  expect_board_success(fdt, (unsigned int)size);
  free(fdt);
  puts("Captured Pi 4B PCIe resources passed.");
}

int main(int argc, char **argv)
{
  unsigned char buffer[16384] __attribute__((aligned(8)));
  uint32_t self;
  FILE *input;
  void *fixture;
  long size;

  assert(argc == 2 || argc == 3);
  input = fopen(argv[1], "rb");
  assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
  size = ftell(input);
  assert(size > 0);
  rewind(input);
  fixture = malloc((size_t)size);
  assert(fixture != NULL);
  assert(fread(fixture, 1, (size_t)size, input) == (size_t)size);
  assert(fclose(input) == 0);
  assert(fdt_open_into(fixture, buffer, sizeof(buffer)) == 0);
  free(fixture);
  setup(buffer);
  expect_success(buffer, sizeof(buffer));

  assert(fdt_setprop_string(buffer, node(buffer, "/scb"), "status",
                            "disabled") == 0);
  expect_failure(buffer, sizeof(buffer));
  assert(fdt_delprop(buffer, node(buffer, "/scb"), "status") == 0);
  assert(fdt_delprop(buffer, node(buffer, PCIE), "msi-controller") == 0);
  expect_failure(buffer, sizeof(buffer));
  assert(fdt_setprop(buffer, node(buffer, PCIE), "msi-controller", NULL, 0) == 0);
  assert(fdt_setprop_u32(buffer, node(buffer, PCIE), "msi-parent", 0) == 0);
  expect_failure(buffer, sizeof(buffer));
  self = (uint32_t)node(buffer, PCIE) + 1u;
  assert(fdt_setprop_u32(buffer, node(buffer, PCIE), "msi-parent", self) == 0);
  assert(fdt_setprop_string(buffer, node(buffer, PCIE), "interrupt-names",
                            "pcie") == 0);
  expect_failure(buffer, sizeof(buffer));
  assert(fdt_appendprop_string(buffer, node(buffer, PCIE), "interrupt-names",
                               "msi") == 0);
  assert(fdt_setprop(buffer, 0, "iommu-map", NULL, 0) == 0);
  expect_failure(buffer, sizeof(buffer));
  assert(fdt_delprop(buffer, 0, "iommu-map") == 0);
  cells(buffer, PCIE, "interrupts",
        (uint32_t[]){0, 147, 4, 0, 148, 4, 0, 149, 4}, 9);
  expect_failure(buffer, sizeof(buffer));
  cells(buffer, PCIE, "interrupts", (uint32_t[]){0, 147, 4, 0, 148, 4}, 6);
  cells(buffer, PCIE, "dma-ranges",
        (uint32_t[]){0x02000000, 4, 0, 3, 0x80000000, 0, 0xc0000000}, 7);
  expect_failure(buffer, sizeof(buffer));
  cells(buffer, PCIE, "dma-ranges",
        (uint32_t[]){0x02000000, 4, 0, 0, 0, 0, 0xc0000000}, 7);
  cells(buffer, "/scb", "dma-ranges",
        (uint32_t[]){0, 0, 0, 0, 4, 0, 0, 0x1000, 1, 0, 0, 0x1000}, 12);
  expect_failure(buffer, sizeof(buffer));
  cells(buffer, "/scb", "dma-ranges", (uint32_t[]){0, 0, 0, 0, 4, 0}, 6);
  cells(buffer, PCIE, "ranges",
        (uint32_t[]){0x03000000, 0, 0x80000000, 6, 0, 0, 0x80000000}, 7);
  expect_failure(buffer, sizeof(buffer));
  cells(buffer, PCIE, "ranges",
        (uint32_t[]){0x02000000, 0xffffffff, 0xfffffff0, 6, 0, 0, 0x20}, 7);
  expect_failure(buffer, sizeof(buffer));

  if (argc == 3)
    {
      check_board_tree(argv[2]);
    }

  puts("PCIe device-tree resource tests passed.");
  return 0;
}
