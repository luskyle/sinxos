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

  assert(argc == 2 || argc == 3);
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
  if (argc == 3)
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
