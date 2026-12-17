/****************************************************************************
 * tests/dtinfo/test_dt_access.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "sinxos/libs/dtb.h"

static uint32_t read_be32(const unsigned char *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | p[3];
}

static void write_be32(unsigned char *p, uint32_t value)
{
  p[0] = value >> 24;
  p[1] = value >> 16;
  p[2] = value >> 8;
  p[3] = value;
}

static int find_node(const void *blob, const char *path)
{
  int node = dtb_path_offset(blob, path);

  assert(node >= 0);
  return node;
}

static void set_cells(void *blob, const char *path, const char *property,
                      const uint32_t *values, int count)
{
  fdt32_t cells[8];
  int i;

  assert(count >= 0 && count <= 8);
  for (i = 0; i < count; i++)
    {
      cells[i] = cpu_to_fdt32(values[i]);
    }

  assert(fdt_setprop(blob, find_node(blob, path), property, cells,
                     count * (int)sizeof(cells[0])) == 0);
}

static void test_interrupts(const void *blob, size_t size)
{
  const char *timer = "/timer";
  const char *gic = "/interrupt-controller";
  const char *serial = "/soc/serial@1000";
  unsigned int irq = 123;
  unsigned int flags = 456;
  void *copy = malloc(size + 4096);
  int node = find_node(blob, timer);

  assert(copy != NULL);
  assert(dtb_gicv2_interrupt(blob, node, 2, &irq, &flags) == 0);
  assert(irq == 27 && flags == 0xf08);
  irq = 123;
  flags = 456;
  assert(dtb_gicv2_interrupt(blob, node, 4, &irq, &flags) ==
         DTB_ERR_NOTFOUND);
  assert(irq == 123 && flags == 456);
  assert(dtb_gicv2_interrupt(blob, node, 0, NULL, &flags) ==
         DTB_ERR_BADVALUE);
  assert(dtb_gicv2_interrupt(blob, node, 0, &irq, &irq) ==
         DTB_ERR_BADVALUE);

  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  set_cells(copy, serial, "interrupts", (const uint32_t[]){0, 17, 4}, 3);
  node = find_node(copy, serial);
  assert(dtb_gicv2_interrupt(copy, node, 0, &irq, &flags) == 0);
  assert(irq == 49 && flags == 4);
  set_cells(copy, "/soc", "interrupt-parent",
            (const uint32_t[]){fdt_get_phandle(copy, find_node(copy, gic))}, 1);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, serial), 0,
                             &irq, &flags) == 0);
  assert(irq == 49 && flags == 4);
  assert(fdt_setprop_string(copy, find_node(copy, gic), "compatible",
                            "arm,cortex-a15-gic") == 0);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, serial), 0,
                             &irq, &flags) == 0);
  assert(irq == 49 && flags == 4);

  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  assert(fdt_setprop(copy, find_node(copy, timer), "interrupts",
                     "bad", 3) == 0);
  irq = 123;
  flags = 456;
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 0,
                             &irq, &flags) == DTB_ERR_BADVALUE);
  assert(irq == 123 && flags == 456);
  set_cells(copy, timer, "interrupts", (const uint32_t[]){1, 16, 8}, 3);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 0,
                             &irq, &flags) == DTB_ERR_BADVALUE);
  set_cells(copy, timer, "interrupts", (const uint32_t[]){0, 988, 4}, 3);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 0,
                             &irq, &flags) == DTB_ERR_BADVALUE);
  set_cells(copy, timer, "interrupts", (const uint32_t[]){1, 11, 0xf00}, 3);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 0,
                             &irq, &flags) == DTB_ERR_BADVALUE);
  set_cells(copy, timer, "interrupts", (const uint32_t[]){0, 1, 0xf04}, 3);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 0,
                             &irq, &flags) == DTB_ERR_BADVALUE);

  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  assert(fdt_setprop(copy, find_node(copy, timer), "interrupts-extended",
                     NULL, 0) == 0);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 2,
                             &irq, &flags) == DTB_ERR_BADVALUE);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  assert(fdt_setprop(copy, 0, "interrupt-parent", "bad", 3) == 0);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 2,
                             &irq, &flags) == DTB_ERR_BADVALUE);
  set_cells(copy, "/", "interrupt-parent", (const uint32_t[]){0xdeadbeef}, 1);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 2, &irq, &flags) < 0);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  set_cells(copy, gic, "#interrupt-cells", (const uint32_t[]){2}, 1);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 2,
                             &irq, &flags) == DTB_ERR_BADNCELLS);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  assert(fdt_setprop_string(copy, find_node(copy, gic),
                            "status", "disabled") == 0);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 2,
                             &irq, &flags) == DTB_ERR_BADVALUE);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  assert(fdt_setprop(copy, find_node(copy, timer), "interrupt-map", NULL, 0)
         == 0);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 2,
                             &irq, &flags) == 0);
  assert(irq == 27 && flags == 0xf08);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  assert(fdt_setprop(copy, 0, "interrupt-map", NULL, 0) == 0);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 2,
                             &irq, &flags) == DTB_ERR_BADVALUE);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  assert(fdt_setprop(copy, find_node(copy, gic), "interrupt-map", NULL, 0)
         == 0);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 2,
                             &irq, &flags) == DTB_ERR_BADVALUE);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  assert(fdt_setprop(copy, find_node(copy, gic), "compatible",
                     "arm,gic-400\0bad", 15) == 0);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 2,
                             &irq, &flags) == DTB_ERR_BADVALUE);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  set_cells(copy, timer, "phandle",
            (const uint32_t[]){fdt_get_phandle(copy, find_node(copy, gic))}, 1);
  assert(dtb_gicv2_interrupt(copy, find_node(copy, timer), 2, &irq, &flags) < 0);
  free(copy);
}

static void test_queries(const void *blob, size_t size)
{
  const char *serial = "/soc/serial@1000";
  const char *nested = "/soc/bridge@1800/device@10";
  const char *identity = "/soc/identity@1900/device@1900";
  const char *unmapped = "/soc/unmapped@1a00/device@10";
  const uint32_t outside[] = {0x4000, 0x10};
  const uint32_t second[] = {0x3010, 0x10};
  const uint32_t crossing[] = {0xf0, 0x20};
  const uint32_t end_exact[] = {0xf0, 0x10};
  const uint32_t three[] = {3};
  const uint32_t wide_reg[] = {1, 0, 0x10};
  const uint32_t overflowing_reg[] = {0xffffffff, 0xfffffff0, 0, 0x20};
  const uint32_t overflowing_range[] = {0xfffffff0, 0, 0, 0x20};
  const uint32_t overflowing_parent[] =
    {0x1000, 0xffffffff, 0xfffffff0, 0x20};
  unsigned long long address;
  unsigned long long length;
  void *copy = malloc(size + 4096);
  int node = find_node(blob, serial);
  int memory = find_node(blob, "/memory@100000000");
  int cpu = find_node(blob, "/cpus/cpu@0");

  assert(copy != NULL);
  assert(dtb_parent(blob, node) == find_node(blob, "/soc"));
  assert(dtb_next_compatible(blob, -1, "example,uart") == node);
  assert(dtb_next_compatible(blob, node, "example,uart") ==
         DTB_ERR_NOTFOUND);
  assert(dtb_next_compatible(blob, -1, "ns16550a") == node);
  assert(dtb_next_compatible(blob, -1, NULL) == DTB_ERR_BADVALUE);
  assert(dtb_node_available(blob, node) == 1);
  assert(dtb_node_available(blob, cpu) == 0);
  assert(dtb_node_available(blob, memory) == 1);
  assert(dtb_node_available(blob, -1) < 0);
  assert(dtb_node_available_recursive(blob, node) == 1);
  assert(dtb_phandle_node(blob, 0) < 0);
  assert(dtb_phandle_node(blob, 0xdeadbeefu) < 0);
  {
    uint32_t phandle = (uint32_t)fdt_get_phandle(blob, node);
    if (phandle != 0)
      {
        assert(dtb_phandle_node(blob, phandle) == node);
      }
  }
  assert(dtb_node_available_recursive(blob, cpu) == 0);
  assert(dtb_node_available_recursive(blob, 0) == 1);
  assert(dtb_node_available_recursive(blob, -1) < 0);
  assert(dtb_reg(blob, node, 0, &address, &length) == 0);
  assert(address == 0x1000 && length == 0x100);
  assert(dtb_reg(blob, node, 1, &address, &length) == DTB_ERR_NOTFOUND);
  assert(dtb_reg(blob, node, 0, NULL, &length) == DTB_ERR_BADVALUE);
  assert(dtb_reg(blob, memory, 1, &address, &length) == 0);
  assert(address == 0x200000000ULL && length == 0x10000000);
  assert(dtb_translate_reg(blob, memory, 0, &address, &length) == 0);
  assert(address == 0x100000000ULL && length == 0x40000000);
  assert(dtb_reg(blob, cpu, 0, &address, &length) == 0);
  assert(address == 0 && length == 0);
  assert(dtb_translate_reg(blob, node, 0, &address, &length) == 0);
  assert(address == 0xfe201000 && length == 0x100);
  assert(dtb_translate_reg(blob, find_node(blob, nested), 0,
                           &address, &length) == 0);
  assert(address == 0xfe201810 && length == 0x20);
  assert(dtb_translate_reg(blob, find_node(blob, identity), 0,
                           &address, &length) == 0);
  assert(address == 0xfe201900 && length == 0x10);
  address = 123;
  length = 456;
  assert(dtb_translate_reg(blob, find_node(blob, unmapped), 0,
                           &address, &length) == DTB_ERR_NOTFOUND);
  assert(address == 123 && length == 456);

  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  assert(fdt_setprop_string(copy, find_node(copy, "/soc"), "status",
                            "disabled") == 0);
  assert(dtb_node_available(copy, find_node(copy, serial)) == 1);
  assert(dtb_node_available_recursive(copy, find_node(copy, serial)) == 0);
  assert(fdt_setprop(copy, find_node(copy, "/soc"), "status", "bad", 3) == 0);
  assert(dtb_node_available_recursive(copy, find_node(copy, serial)) ==
         DTB_ERR_BADVALUE);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  assert(fdt_setprop(copy, find_node(copy, serial), "compatible",
                     "example,uart\0bad", 16) == 0);
  assert(dtb_next_compatible(copy, find_node(copy, "/soc"), "example,uart")
         == DTB_ERR_BADVALUE);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  set_cells(copy, serial, "reg", second, 2);
  assert(dtb_translate_reg(copy, find_node(copy, serial), 0,
                           &address, &length) == 0);
  assert(address == 0xfd000010 && length == 0x10);
  set_cells(copy, serial, "reg", outside, 2);
  assert(dtb_translate_reg(copy, find_node(copy, serial), 0,
                           &address, &length) == DTB_ERR_NOTFOUND);
  set_cells(copy, nested, "reg", end_exact, 2);
  assert(dtb_translate_reg(copy, find_node(copy, nested), 0,
                           &address, &length) == 0);
  assert(address == 0xfe2018f0 && length == 0x10);
  set_cells(copy, nested, "reg", crossing, 2);
  assert(dtb_translate_reg(copy, find_node(copy, nested), 0,
                           &address, &length) == DTB_ERR_NOTFOUND);

  assert(fdt_setprop(copy, find_node(copy, serial), "status", "bad", 3) == 0);
  assert(dtb_node_available(copy, find_node(copy, serial)) == DTB_ERR_BADVALUE);
  assert(fdt_setprop_string(copy, find_node(copy, serial), "status", "ok") == 0);
  assert(dtb_node_available(copy, find_node(copy, serial)) == 1);
  assert(fdt_setprop(copy, find_node(copy, serial), "reg", "bad", 3) == 0);
  address = 123;
  length = 456;
  assert(dtb_reg(copy, find_node(copy, serial), 0, &address, &length) ==
         DTB_ERR_BADVALUE);
  assert(address == 123 && length == 456);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  assert(fdt_setprop(copy, find_node(copy, "/soc"), "ranges", "bad", 3) == 0);
  assert(dtb_translate_reg(copy, find_node(copy, serial), 0,
                           &address, &length) == DTB_ERR_BADVALUE);
  set_cells(copy, "/soc", "ranges", overflowing_parent, 4);
  assert(dtb_translate_reg(copy, find_node(copy, serial), 0,
                           &address, &length) == DTB_ERR_BADVALUE);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  set_cells(copy, "/soc/bridge@1800", "#size-cells",
            (const uint32_t[]){0}, 1);
  set_cells(copy, nested, "reg", (const uint32_t[]){0x10}, 1);
  assert(dtb_reg(copy, find_node(copy, nested), 0, &address, &length) == 0);
  assert(address == 0x10 && length == 0);
  assert(dtb_translate_reg(copy, find_node(copy, nested), 0,
                           &address, &length) == DTB_ERR_BADNCELLS);
  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  set_cells(copy, "/soc", "#address-cells", three, 1);
  assert(dtb_reg(copy, find_node(copy, serial), 0, &address, &length) ==
         DTB_ERR_BADNCELLS);

  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  set_cells(copy, "/soc/identity@1900", "#address-cells",
            (const uint32_t[]){2}, 1);
  set_cells(copy, identity, "reg", wide_reg, 3);
  assert(dtb_translate_reg(copy, find_node(copy, identity), 0,
                           &address, &length) == DTB_ERR_BADVALUE);
  set_cells(copy, "/memory@100000000", "reg", overflowing_reg, 4);
  assert(dtb_reg(copy, find_node(copy, "/memory@100000000"), 0,
                 &address, &length) == DTB_ERR_BADVALUE);

  assert(fdt_open_into(blob, copy, (int)size + 4096) == 0);
  set_cells(copy, "/soc", "ranges", overflowing_range, 4);
  assert(dtb_translate_reg(copy, find_node(copy, serial), 0,
                           &address, &length) == DTB_ERR_BADVALUE);
  free(copy);
}

static void test_pi4b(const char *path)
{
  unsigned long long address;
  unsigned long long size;
  unsigned int irq;
  unsigned int flags;
  FILE *input = fopen(path, "rb");
  void *blob;
  long length;
  int node;

  assert(input != NULL);
  assert(fseek(input, 0, SEEK_END) == 0);
  length = ftell(input);
  assert(length > 0);
  rewind(input);
  blob = malloc((size_t)length);
  assert(blob != NULL);
  assert(fread(blob, 1, (size_t)length, input) == (size_t)length);
  assert(fclose(input) == 0);
  assert(dtb_check(blob, (unsigned int)length) == 0);
  node = find_node(blob, "/soc/serial@7e201000");
  assert(dtb_reg(blob, node, 0, &address, &size) == 0);
  assert(address == 0x7e201000 && size == 0x200);
  assert(dtb_translate_reg(blob, node, 0, &address, &size) == 0);
  assert(address == 0xfe201000 && size == 0x200);
  node = find_node(blob, "/timer");
  assert(dtb_gicv2_interrupt(blob, node, 2, &irq, &flags) == 0);
  assert(irq == 27 && flags == 0xf08);
  free(blob);
  puts("Pi 4B UART address translation passed.");
}

int main(int argc, char **argv)
{
  FILE *input;
  unsigned char *data;
  unsigned char *copy;
  unsigned char *saved_property;
  const unsigned char *reg;
  const char *compatible;
  long size;
  uint32_t structure;
  int node;
  int property;
  int length;
  int next_property;
  int saw_property;
  unsigned int truncated;

  assert(argc >= 2 && argc <= 4);
  input = fopen(argv[1], "rb");
  assert(input != NULL);
  assert(fseek(input, 0, SEEK_END) == 0);
  size = ftell(input);
  assert(size > 40);
  rewind(input);
  data = malloc((size_t)size);
  copy = malloc((size_t)size);
  assert(data != NULL && copy != NULL);
  assert(fread(data, 1, (size_t)size, input) == (size_t)size);
  assert(fclose(input) == 0);

  assert(dtb_check(data, (unsigned int)size) == 0);
  test_queries(data, (size_t)size);
  test_interrupts(data, (size_t)size);
  if (argc == 4)
    {
      test_pi4b(argv[3]);
    }
  for (truncated = 0; truncated < (unsigned int)size; truncated++)
    {
      assert(dtb_check(data, truncated) < 0);
    }
  assert(dtb_check(NULL, 0) < 0);
  assert(dtb_path_offset(data, "/missing") == DTB_ERR_NOTFOUND);
  node = dtb_path_offset(data, "/soc/serial@1000");
  assert(node >= 0);
  compatible = dtb_property(data, node, "compatible", &length);
  assert(compatible != NULL && length == 22);
  assert(memcmp(compatible, "example,uart\0ns16550a\0", 22) == 0);
  assert(dtb_property(data, node, "test-flag", &length) != NULL &&
         length == 0);
  assert(dtb_property(data, node, "missing", &length) == NULL &&
         length == DTB_ERR_NOTFOUND);
  assert(dtb_address_cells(data, 0) == 2);
  assert(dtb_size_cells(data, 0) == 2);
  node = dtb_path_offset(data, "/memory@100000000");
  assert(node >= 0);
  reg = dtb_property(data, node, "reg", &length);
  assert(reg != NULL && length == 32);
  assert(read_be32(reg) == 1 && read_be32(reg + 12) == 0x40000000 &&
         read_be32(reg + 16) == 2 && read_be32(reg + 28) == 0x10000000);

  structure = read_be32(data + 8);
  property = dtb_first_property(data, 0);
  assert(property >= 0);

  memcpy(copy, data, (size_t)size);
  write_be32(copy + structure, 9); /* FDT_END without a root node. */
  assert(dtb_check(copy, (unsigned int)size) < 0);

  memcpy(copy, data, (size_t)size);
  write_be32(copy + structure + property + 4, UINT32_MAX);
  assert(dtb_check(copy, (unsigned int)size) < 0);

  memcpy(copy, data, (size_t)size);
  write_be32(copy + structure + property + 8, UINT32_MAX);
  assert(dtb_check(copy, (unsigned int)size) < 0);

  memcpy(copy, data, (size_t)size);
  for (property = dtb_first_property(copy, 0); property >= 0;
       property = dtb_next_property(copy, property))
    {
      const char *name;

      assert(dtb_property_by_offset(copy, property, &name, &length) != NULL);
      if (strcmp(name, "test-bytes") == 0)
        {
          break;
        }
    }

  assert(property >= 0);
  next_property = dtb_next_property(copy, property);
  assert(next_property > property);
  length = next_property - property;
  saved_property = malloc((size_t)length);
  assert(saved_property != NULL);
  memcpy(saved_property, copy + structure + property, (size_t)length);
  {
    uint32_t end = structure + read_be32(data + 36) - 8;
    uint32_t start = structure + property;

    assert(end >= start + (uint32_t)length);
    memmove(copy + start, copy + start + length, end - start - length);
    memcpy(copy + end - length, saved_property, (size_t)length);
  }

  free(saved_property);
  assert(dtb_check(copy, (unsigned int)size) == 0);
  saw_property = 0;
  for (property = dtb_first_property(copy, 0); property >= 0;
       property = dtb_next_property(copy, property))
    {
      const char *name;

      assert(dtb_property_by_offset(copy, property, &name, &length) != NULL);
      if (strcmp(name, "test-bytes") == 0)
        {
          saw_property = 1;
        }
    }

  assert(property == DTB_ERR_NOTFOUND && saw_property);
  if (argc >= 3)
    {
      FILE *output = fopen(argv[2], "wb");

      assert(output != NULL);
      assert(fwrite(copy, 1, (size_t)size, output) == (size_t)size);
      assert(fclose(output) == 0);
    }

  free(copy);
  free(data);
  puts("DTB access tests passed.");
  return 0;
}
