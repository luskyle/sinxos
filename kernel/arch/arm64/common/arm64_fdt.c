/****************************************************************************
 * arch/arm64/src/common/arm64_fdt.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 ****************************************************************************/

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include "sinxos-conf.h"

#include <sinxos/errno.h>
#include <sinxos/stdint.h>
#include <sinxos/string.h>
#include <sinxos/libs/fdt.h>

/****************************************************************************
 * Private Data
 ****************************************************************************/

#define FDT_STORAGE_SIZE (128 * 1024)

static uint64_t g_fdt_storage[FDT_STORAGE_SIZE / sizeof(uint64_t)];
static FAR const char *g_fdt;
static uint32_t g_fdt_size;

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static uint32_t fdt_read_be32(FAR const uint8_t *data)
{
  return ((uint32_t)data[0] << 24) |
         ((uint32_t)data[1] << 16) |
         ((uint32_t)data[2] << 8) |
         (uint32_t)data[3];
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

int fdt_register(FAR const char *fdt_base)
{
  FAR const uint8_t *data = (FAR const uint8_t *)fdt_base;
  uint32_t total_size;
  uint32_t struct_offset;
  uint32_t struct_size;
  uint32_t strings_offset;
  uint32_t strings_size;
  uint32_t reserve_offset;

  if (data == 0 || ((uintptr_t)data & 7) != 0)
    {
      return -EINVAL;
    }

  if (fdt_read_be32(data) != FDT_MAGIC)
    {
      return -EINVAL;
    }

  total_size = fdt_read_be32(data + 4);
  if (total_size < sizeof(struct fdt_header_s))
    {
      return -EINVAL;
    }

  struct_offset = fdt_read_be32(data + 8);
  strings_offset = fdt_read_be32(data + 12);
  reserve_offset = fdt_read_be32(data + 16);
  struct_size = fdt_read_be32(data + 36);
  strings_size = fdt_read_be32(data + 32);

  if (struct_offset > total_size || struct_size > total_size - struct_offset ||
      strings_offset > total_size ||
      strings_size > total_size - strings_offset ||
      reserve_offset > total_size || total_size - reserve_offset < 16)
    {
      return -EINVAL;
    }

  if (total_size > sizeof(g_fdt_storage))
    {
      return -E2BIG;
    }

  if (data != (FAR const uint8_t *)g_fdt_storage)
    {
      memcpy(g_fdt_storage, fdt_base, total_size);
    }

  g_fdt = (FAR const char *)g_fdt_storage;
  g_fdt_size = total_size;
  return 0;
}

FAR const char *fdt_get(void)
{
  return g_fdt;
}

uint32_t fdt_get_size(void)
{
  return g_fdt_size;
}
