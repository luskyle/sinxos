/****************************************************************************
 * tests/dtinfo/test_raspi4b_memory.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libfdt.h>

#include "sinxos/libs/dtb.h"
#include "kernel/arch/arm64/qemu/qemu_raspi4b_memory.h"

#define START 0x200000
#define IMAGE_START 0x80000
#define LIMIT 0x30000000

static void set_reg(void *fdt, int node, uint64_t address, uint64_t size)
{
  fdt32_t cells[] =
    {
      cpu_to_fdt32((uint32_t)(address >> 32)),
      cpu_to_fdt32((uint32_t)address),
      cpu_to_fdt32((uint32_t)(size >> 32)),
      cpu_to_fdt32((uint32_t)size)
    };

  assert(fdt_setprop(fdt, node, "reg", cells, sizeof(cells)) == 0);
}

static void make_tree(void *fdt, int capacity)
{
  int node;

  assert(fdt_create_empty_tree(fdt, capacity) == 0);
  assert(fdt_setprop_u32(fdt, 0, "#address-cells", 2) == 0);
  assert(fdt_setprop_u32(fdt, 0, "#size-cells", 2) == 0);
  node = fdt_add_subnode(fdt, 0, "memory@0");
  assert(node >= 0);
  assert(fdt_setprop_string(fdt, node, "device_type", "memory") == 0);
  set_reg(fdt, node, 0, 0x20000000);
  node = fdt_add_subnode(fdt, 0, "memory@100000000");
  assert(node >= 0);
  assert(fdt_setprop_string(fdt, node, "device_type", "memory") == 0);
  set_reg(fdt, node, 0x100000000ULL, 0x80000000);
}

static int calculate(const void *fdt, bool fallback, uintptr_t *end,
                     bool *unverified, bool *dynamic)
{
  return raspi4b_heap_limit(fdt, fdt == NULL ? 0 : fdt_totalsize(fdt),
                            IMAGE_START, START, LIMIT, fallback, end,
                            unverified, dynamic);
}

static int check_nomap(const void *fdt, unsigned int fdt_size,
                       uintptr_t ram_start, uintptr_t ram_end,
                       bool fallback)
{
  return raspi4b_nomap_check(fdt, fdt_size, ram_start, ram_end,
                             0xfe000000ULL, 0x100000000ULL, fallback);
}

int main(int argc, char **argv)
{
  union
  {
    uint64_t alignment;
    unsigned char data[16384];
  } buffer;
  void *fdt = buffer.data;
  uintptr_t end;
  bool unverified;
  bool dynamic;
  int parent;
  int node;

  make_tree(fdt, sizeof(buffer.data));
  assert(calculate(fdt, false, &end, &unverified, &dynamic) == 0);
  assert(end == 0x20000000 && !unverified && !dynamic);

  assert(fdt_add_mem_rsv(fdt, IMAGE_START, 0x1000) == 0);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) ==
         DTB_ERR_BADVALUE);
  make_tree(fdt, sizeof(buffer.data));
  assert(fdt_add_mem_rsv(fdt, IMAGE_START + 0x1000, 0x1000) == 0);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) ==
         DTB_ERR_BADVALUE);
  make_tree(fdt, sizeof(buffer.data));
  assert(fdt_add_mem_rsv(fdt, IMAGE_START - 0x1000, 0x2000) == 0);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) ==
         DTB_ERR_BADVALUE);
  make_tree(fdt, sizeof(buffer.data));
  assert(fdt_add_mem_rsv(fdt, IMAGE_START - 0x1000, 0x1000) == 0);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) == 0);

  make_tree(fdt, sizeof(buffer.data));
  node = fdt_path_offset(fdt, "/memory@0");
  set_reg(fdt, node, IMAGE_START + 0x1000, 0x10000000);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) ==
         DTB_ERR_BADVALUE);

  make_tree(fdt, sizeof(buffer.data));
  assert(fdt_add_mem_rsv(fdt, 0x1000000, 0x1000) == 0);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) == 0);
  assert(end == 0x1000000);
  assert(fdt_add_mem_rsv(fdt, START - 0x1000, 0x2000) == 0);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) ==
         DTB_ERR_BADVALUE);

  make_tree(fdt, sizeof(buffer.data));
  assert(fdt_add_mem_rsv(fdt, UINT64_MAX - 0x10, 0x20) == 0);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) ==
         DTB_ERR_BADVALUE);

  make_tree(fdt, sizeof(buffer.data));
  node = fdt_path_offset(fdt, "/memory@0");
  set_reg(fdt, node, START - 0x1000, UINT64_MAX);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) ==
         DTB_ERR_BADVALUE);

  make_tree(fdt, sizeof(buffer.data));
  parent = fdt_add_subnode(fdt, 0, "reserved-memory");
  assert(parent >= 0);
  assert(fdt_setprop_u32(fdt, parent, "#address-cells", 2) == 0);
  assert(fdt_setprop_u32(fdt, parent, "#size-cells", 2) == 0);
  assert(fdt_setprop(fdt, parent, "ranges", NULL, 0) == 0);
  node = fdt_add_subnode(fdt, parent, "buffer@800000");
  assert(node >= 0);
  set_reg(fdt, node, 0x800000, 0x100000);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) == 0);
  assert(end == 0x800000);

  node = fdt_path_offset(fdt, "/reserved-memory/buffer@800000");
  assert(fdt_setprop(fdt, node, "no-map", NULL, 0) == 0);
  assert(check_nomap(fdt, fdt_totalsize(fdt), 0, LIMIT, false) ==
         DTB_ERR_BADVALUE);
  set_reg(fdt, node, LIMIT, 0x1000);
  assert(check_nomap(fdt, fdt_totalsize(fdt), 0, LIMIT, false) == 0);
  set_reg(fdt, node, LIMIT - 0x1000, 0x2000);
  assert(check_nomap(fdt, fdt_totalsize(fdt), 0, LIMIT, false) ==
         DTB_ERR_BADVALUE);
  assert(fdt_setprop_string(fdt, node, "status", "disabled") == 0);
  assert(check_nomap(fdt, fdt_totalsize(fdt), 0, LIMIT, false) == 0);
  assert(fdt_delprop(fdt, node, "status") == 0);
  assert(fdt_delprop(fdt, node, "no-map") == 0);
  assert(fdt_setprop_u32(fdt, node, "no-map", 1) == 0);
  assert(check_nomap(fdt, fdt_totalsize(fdt), 0, LIMIT, false) ==
         DTB_ERR_BADVALUE);
  assert(fdt_delprop(fdt, node, "no-map") == 0);

  assert(fdt_setprop(fdt, node, "no-map", NULL, 0) == 0);
  set_reg(fdt, node, 0xfe000000ULL, 1);
  assert(check_nomap(fdt, fdt_totalsize(fdt), 0, LIMIT, false) ==
         DTB_ERR_BADVALUE);
  set_reg(fdt, node, 0xfdffffffULL, 1);
  assert(check_nomap(fdt, fdt_totalsize(fdt), 0, LIMIT, false) == 0);
  set_reg(fdt, node, 0xfdffffffULL, 2);
  assert(check_nomap(fdt, fdt_totalsize(fdt), 0, LIMIT, false) ==
         DTB_ERR_BADVALUE);
  set_reg(fdt, node, 0xffffffffULL, 1);
  assert(check_nomap(fdt, fdt_totalsize(fdt), 0, LIMIT, false) ==
         DTB_ERR_BADVALUE);
  set_reg(fdt, node, 0x100000000ULL, 1);
  assert(check_nomap(fdt, fdt_totalsize(fdt), 0, LIMIT, false) == 0);
  set_reg(fdt, node, 0xfd580000ULL, 1);
  assert(raspi4b_nomap_check(fdt, fdt_totalsize(fdt), 0, LIMIT,
                             0xfd580000ULL, 0xfd590000ULL, false) ==
         DTB_ERR_BADVALUE);
  set_reg(fdt, node, 0xfd57ffffULL, 1);
  assert(raspi4b_nomap_check(fdt, fdt_totalsize(fdt), 0, LIMIT,
                             0xfd580000ULL, 0xfd590000ULL, false) == 0);
  set_reg(fdt, node, 0xfd58ffffULL, 1);
  assert(raspi4b_nomap_check(fdt, fdt_totalsize(fdt), 0, LIMIT,
                             0xfd580000ULL, 0xfd590000ULL, false) ==
         DTB_ERR_BADVALUE);
  set_reg(fdt, node, 0xfd590000ULL, 1);
  assert(raspi4b_nomap_check(fdt, fdt_totalsize(fdt), 0, LIMIT,
                             0xfd580000ULL, 0xfd590000ULL, false) == 0);
  assert(fdt_delprop(fdt, node, "no-map") == 0);

  set_reg(fdt, node, IMAGE_START + 0x1000, 0x1000);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) ==
         DTB_ERR_BADVALUE);
  set_reg(fdt, node, START, 0x1000);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) ==
         DTB_ERR_BADVALUE);
  assert(fdt_setprop_string(fdt, node, "status", "disabled") == 0);
  parent = fdt_path_offset(fdt, "/reserved-memory");
  node = fdt_add_subnode(fdt, parent, "dynamic");
  assert(node >= 0);
  assert(fdt_setprop_u64(fdt, node, "size", 0x100000) == 0);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) == 0);
  assert(end == 0x20000000 && dynamic);
  assert(fdt_setprop(fdt, node, "no-map", NULL, 0) == 0);
  assert(check_nomap(fdt, fdt_totalsize(fdt), 0, LIMIT, false) ==
         DTB_ERR_BADVALUE);
  assert(fdt_delprop(fdt, node, "no-map") == 0);
  parent = fdt_path_offset(fdt, "/reserved-memory");
  assert(fdt_delprop(fdt, parent, "ranges") == 0);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) ==
         DTB_ERR_BADVALUE);

  make_tree(fdt, sizeof(buffer.data));
  node = fdt_path_offset(fdt, "/memory@0");
  set_reg(fdt, node, 0, 0);
  assert(calculate(fdt, false, &end, &unverified, &dynamic) ==
         DTB_ERR_NOTFOUND);
  assert(calculate(fdt, true, &end, &unverified, &dynamic) == 0);
  assert(end == LIMIT && unverified);
  assert(fdt_setprop(fdt, node, "reg", "bad", 3) == 0);
  end = 0x1234;
  unverified = true;
  dynamic = true;
  assert(calculate(fdt, true, &end, &unverified, &dynamic) ==
         DTB_ERR_BADVALUE);
  assert(end == 0x1234 && unverified && dynamic);

  assert(calculate(NULL, false, &end, &unverified, &dynamic) ==
         DTB_ERR_NOTFOUND);
  assert(calculate(NULL, true, &end, &unverified, &dynamic) == 0);
  assert(end == LIMIT && unverified);
  assert(raspi4b_heap_limit(fdt, 16, IMAGE_START, START, LIMIT, false, &end,
                            &unverified, &dynamic) < 0);
  assert(raspi4b_heap_limit(fdt, fdt_totalsize(fdt), START, START, LIMIT,
                            false, &end, &unverified, &dynamic) ==
         DTB_ERR_BADVALUE);
  assert(check_nomap(NULL, 0, 0, LIMIT, false) ==
         DTB_ERR_NOTFOUND);
  assert(check_nomap(NULL, 0, 0, LIMIT, true) == 0);
  assert(raspi4b_nomap_check(NULL, 0, 0, LIMIT, 1, 1, true) ==
         DTB_ERR_BADVALUE);
  if (argc == 2)
    {
      FILE *input = fopen(argv[1], "rb");
      void *real_dtb;
      long size;

      assert(input != NULL && fseek(input, 0, SEEK_END) == 0);
      size = ftell(input);
      assert(size > 0);
      rewind(input);
      real_dtb = malloc((size_t)size);
      assert(real_dtb != NULL);
      assert(fread(real_dtb, 1, (size_t)size, input) == (size_t)size);
      assert(fclose(input) == 0);
      assert(raspi4b_nomap_check(real_dtb, (unsigned int)size, 0, LIMIT,
                                 0xfd580000ULL, 0xfd590000ULL, false) == 0);
      assert(raspi4b_nomap_check(real_dtb, (unsigned int)size, 0, LIMIT,
                                 0xfd500000ULL, 0xfd505000ULL, false) == 0);
      free(real_dtb);
      puts("Pi 4B GENET and PCIe mappings do not overlap DTB no-map ranges.");
    }
  else
    {
      assert(argc == 1);
    }

  puts("Pi 4B DTB heap range tests passed.");
  return 0;
}
