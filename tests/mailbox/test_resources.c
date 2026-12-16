/****************************************************************************
 * tests/mailbox/test_resources.c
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

#include "bsp/arm64/raspi4b/src/raspi4b_mailbox.h"

static int node(void *fdt, const char *path)
{
  int result = fdt_path_offset(fdt, path);
  assert(result >= 0);
  return result;
}

static void cells(void *fdt, const char *path, const char *name,
                  const uint32_t *values, unsigned int count)
{
  fdt32_t encoded[8];
  unsigned int i;

  assert(count <= 8);
  for (i = 0; i < count; i++)
    {
      encoded[i] = cpu_to_fdt32(values[i]);
    }

  assert(fdt_setprop(fdt, node(fdt, path), name, encoded,
                     count * sizeof(encoded[0])) == 0);
}

static void check(void *fdt, unsigned int size)
{
  uintptr_t base = 0x11;
  uint32_t bus = 0x22;

  assert(raspi4b_mailbox_resources(fdt, size, 0x100000, &base, &bus) == 0);
  assert(base == 0xfe00b880 && bus == 0xc0100000);
  base = 0x11;
  bus = 0x22;
  assert(raspi4b_mailbox_resources(fdt, size, 0x100001, &base, &bus) == -EINVAL);
  assert(raspi4b_mailbox_resources(fdt, size, 0x30000000, &base, &bus) == -EINVAL);
  assert(base == 0x11 && bus == 0x22);
}

int main(int argc, char **argv)
{
  unsigned char buffer[16384] __attribute__((aligned(8)));
  FILE *input;
  long size;
  void *fixture;
  uintptr_t base = 0x11;
  uint32_t bus = 0x22;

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

  assert(fdt_setprop_string(buffer, node(buffer, "/soc"), "compatible",
                            "simple-bus") == 0);
  cells(buffer, "/soc", "ranges",
        (uint32_t[]){0x7e000000, 0, 0xfe000000, 0x01800000}, 4);
  cells(buffer, "/soc", "dma-ranges",
        (uint32_t[]){0xc0000000, 0, 0, 0x40000000,
                     0x7c000000, 0, 0xfc000000, 0x03800000}, 8);
  assert(fdt_add_subnode(buffer, node(buffer, "/soc"), "mailbox") >= 0);
  assert(fdt_setprop_string(buffer, node(buffer, "/soc/mailbox"), "compatible",
                            "brcm,bcm2835-mbox") == 0);
  cells(buffer, "/soc/mailbox", "reg",
        (uint32_t[]){0x7e00b880, 0x40}, 2);
  check(buffer, sizeof(buffer));

  assert(fdt_setprop_string(buffer, node(buffer, "/soc"), "status",
                            "disabled") == 0);
  assert(raspi4b_mailbox_resources(buffer, sizeof(buffer), 0x100000,
                                  &base, &bus) == -ENODEV);
  assert(base == 0x11 && bus == 0x22);
  assert(fdt_delprop(buffer, node(buffer, "/soc"), "status") == 0);
  assert(fdt_setprop(buffer, 0, "iommu-map", NULL, 0) == 0);
  assert(raspi4b_mailbox_resources(buffer, sizeof(buffer), 0x100000,
                                  &base, &bus) == -ENOTSUP);
  assert(fdt_delprop(buffer, 0, "iommu-map") == 0);
  assert(fdt_setprop(buffer, node(buffer, "/soc/mailbox"),
                     "dma-ranges", NULL, 0) == 0);
  assert(raspi4b_mailbox_resources(buffer, sizeof(buffer), 0x100000,
                                  &base, &bus) == -ENOTSUP);
  assert(fdt_delprop(buffer, node(buffer, "/soc/mailbox"), "dma-ranges") == 0);
  cells(buffer, "/soc", "dma-ranges", (uint32_t[]){0, 0, 0, 1}, 4);
  assert(raspi4b_mailbox_resources(buffer, sizeof(buffer), 0x100000,
                                  &base, &bus) == -ENOTSUP);
  assert(base == 0x11 && bus == 0x22);

  if (argc == 3)
    {
      input = fopen(argv[2], "rb");
      assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
      size = ftell(input);
      assert(size > 0);
      rewind(input);
      fixture = malloc((size_t)size);
      assert(fixture != NULL);
      assert(fread(fixture, 1, (size_t)size, input) == (size_t)size);
      assert(fclose(input) == 0);
      check(fixture, (unsigned int)size);
      free(fixture);
    }

  puts("BCM2835 mailbox device-tree tests passed.");
  return 0;
}
