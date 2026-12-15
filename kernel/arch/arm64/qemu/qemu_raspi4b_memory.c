/****************************************************************************
 * kernel/arch/arm64/qemu/qemu_raspi4b_memory.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <limits.h>
#include <string.h>

#include "sinxos/libs/dtb.h"

#include "qemu_raspi4b_memory.h"

static int limit_reservation(unsigned long long address,
                             unsigned long long size,
                             uintptr_t image_start, uintptr_t start,
                             uintptr_t *end)
{
  unsigned long long last;

  if (size == 0)
    {
      return 0;
    }

  if (size - 1 > ULLONG_MAX - address)
    {
      return DTB_ERR_BADVALUE;
    }

  last = address + size - 1;
  if (address <= start && last >= image_start)
    {
      return DTB_ERR_BADVALUE;
    }

  if (address > start && address < *end)
    {
      *end = (uintptr_t)address;
    }

  return 0;
}

static int find_memory(const void *fdt, uintptr_t image_start,
                       uintptr_t start, uintptr_t *end, bool *found)
{
  int node;

  for (node = dtb_first_child(fdt, 0); node >= 0;
       node = dtb_next_child(fdt, node))
    {
      const char *name = dtb_node_name(fdt, node);
      const char *type;
      unsigned int index;
      int length;
      int ret;

      if (name == NULL)
        {
          return DTB_ERR_BADVALUE;
        }

      type = dtb_property(fdt, node, "device_type", &length);
      if (type == NULL)
        {
          if (length != DTB_ERR_NOTFOUND)
            {
              return length;
            }

          if (strcmp(name, "memory") == 0 ||
              strncmp(name, "memory@", 7) == 0)
            {
              return DTB_ERR_BADVALUE;
            }

          continue;
        }

      if (length <= 0 || memchr(type, '\0', (size_t)length) !=
                         type + length - 1)
        {
          return DTB_ERR_BADVALUE;
        }

      if (strcmp(type, "memory") != 0)
        {
          continue;
        }

      ret = dtb_node_available(fdt, node);
      if (ret <= 0)
        {
          if (ret < 0)
            {
              return ret;
            }

          continue;
        }

      for (index = 0; ; index++)
        {
          unsigned long long address;
          unsigned long long size;
          unsigned long long remaining;

          ret = dtb_reg(fdt, node, index, &address, &size);
          if (ret == DTB_ERR_NOTFOUND && index > 0)
            {
              break;
            }

          if (ret < 0)
            {
              return ret;
            }

          if (size != 0 && size - 1 > ULLONG_MAX - address)
            {
              return DTB_ERR_BADVALUE;
            }

          if (size == 0 || address > start || size <= start - address)
            {
              continue;
            }

          if (*found)
            {
              return DTB_ERR_BADVALUE;
            }

          if (address > image_start)
            {
              return DTB_ERR_BADVALUE;
            }

          remaining = size - (start - address);
          if (remaining < *end - start)
            {
              *end = start + (uintptr_t)remaining;
            }

          *found = true;
        }
    }

  return node == DTB_ERR_NOTFOUND ? 0 : node;
}

static int reserved_memory_parent(const void *fdt)
{
  int parent = dtb_path_offset(fdt, "/reserved-memory");
  int ret;
  int length;
  const void *ranges;

  if (parent < 0)
    {
      return parent;
    }

  ret = dtb_node_available(fdt, parent);
  if (ret <= 0)
    {
      return ret == 0 ? DTB_ERR_NOTFOUND : ret;
    }

  ranges = dtb_property(fdt, parent, "ranges", &length);
  if (ranges == NULL || length != 0 ||
      dtb_address_cells(fdt, parent) != dtb_address_cells(fdt, 0) ||
      dtb_size_cells(fdt, parent) != dtb_size_cells(fdt, 0))
    {
      return DTB_ERR_BADVALUE;
    }

  return parent;
}

int raspi4b_nomap_check(const void *fdt, unsigned int fdt_size,
                        uintptr_t ram_start, uintptr_t ram_end,
                        uintptr_t device_start, uintptr_t device_end,
                        bool allow_unverified)
{
  int parent;
  int node;
  int ret;

  if (ram_start >= ram_end || device_start >= device_end)
    {
      return DTB_ERR_BADVALUE;
    }

  if (fdt == NULL)
    {
      return allow_unverified ? 0 : DTB_ERR_NOTFOUND;
    }

  ret = dtb_check(fdt, fdt_size);
  if (ret < 0)
    {
      return ret;
    }

  parent = reserved_memory_parent(fdt);
  if (parent == DTB_ERR_NOTFOUND)
    {
      return 0;
    }

  if (parent < 0)
    {
      return parent;
    }

  for (node = dtb_first_child(fdt, parent); node >= 0;
       node = dtb_next_child(fdt, node))
    {
      const void *nomap;
      unsigned int index;
      int length;

      ret = dtb_node_available(fdt, node);
      if (ret < 0)
        {
          return ret;
        }

      if (ret == 0)
        {
          continue;
        }

      nomap = dtb_property(fdt, node, "no-map", &length);
      if (nomap == NULL && length == DTB_ERR_NOTFOUND)
        {
          continue;
        }

      if (nomap == NULL || length != 0)
        {
          return length < 0 ? length : DTB_ERR_BADVALUE;
        }

      for (index = 0; ; index++)
        {
          unsigned long long address;
          unsigned long long size;
          unsigned long long last;

          ret = dtb_translate_reg(fdt, node, index, &address, &size);
          if (ret == DTB_ERR_NOTFOUND && index > 0)
            {
              break;
            }

          if (ret < 0)
            {
              return ret == DTB_ERR_NOTFOUND ? DTB_ERR_BADVALUE : ret;
            }

          if (size == 0)
            {
              continue;
            }

          if (size - 1 > ULLONG_MAX - address)
            {
              return DTB_ERR_BADVALUE;
            }

          last = address + size - 1;
          if ((address < ram_end && last >= ram_start) ||
              (address < device_end && last >= device_start))
            {
              return DTB_ERR_BADVALUE;
            }
        }
    }

  return node == DTB_ERR_NOTFOUND ? 0 : node;
}

static int limit_reserved_nodes(const void *fdt, uintptr_t image_start,
                                uintptr_t start, uintptr_t *end,
                                bool *dynamic_reserved)
{
  int parent = reserved_memory_parent(fdt);
  int node;
  int ret;

  if (parent == DTB_ERR_NOTFOUND)
    {
      return 0;
    }

  if (parent < 0)
    {
      return parent;
    }

  for (node = dtb_first_child(fdt, parent); node >= 0;
       node = dtb_next_child(fdt, node))
    {
      unsigned int index;
      const void *reg;
      int length;

      ret = dtb_node_available(fdt, node);
      if (ret <= 0)
        {
          if (ret < 0)
            {
              return ret;
            }

          continue;
        }

      reg = dtb_property(fdt, node, "reg", &length);
      if (reg == NULL)
        {
          if (length != DTB_ERR_NOTFOUND)
            {
              return length;
            }

          if (dtb_property(fdt, node, "size", &length) == NULL ||
              length != dtb_size_cells(fdt, parent) * 4)
            {
              return DTB_ERR_BADVALUE;
            }

          *dynamic_reserved = true;
          continue;
        }

      for (index = 0; ; index++)
        {
          unsigned long long address;
          unsigned long long size;

          ret = dtb_translate_reg(fdt, node, index, &address, &size);
          if (ret == DTB_ERR_NOTFOUND && index > 0)
            {
              break;
            }

          if (ret < 0)
            {
              return ret;
            }

          ret = limit_reservation(address, size, image_start, start, end);
          if (ret < 0)
            {
              return ret;
            }
        }
    }

  return node == DTB_ERR_NOTFOUND ? 0 : node;
}

int raspi4b_heap_limit(const void *fdt, unsigned int fdt_size,
                       uintptr_t image_start, uintptr_t start,
                       uintptr_t mapped_end,
                       bool allow_unverified, uintptr_t *heap_end,
                       bool *unverified, bool *dynamic_reserved)
{
  uintptr_t end = mapped_end;
  bool found = false;
  bool dynamic = false;
  int count;
  int ret;
  int i;

  if (image_start >= start || start >= mapped_end || heap_end == NULL ||
      unverified == NULL || dynamic_reserved == NULL)
    {
      return DTB_ERR_BADVALUE;
    }

  if (fdt == NULL)
    {
      if (!allow_unverified)
        {
          return DTB_ERR_NOTFOUND;
        }
    }
  else
    {
      ret = dtb_check(fdt, fdt_size);
      if (ret < 0)
        {
          return ret;
        }

      if (dtb_address_cells(fdt, 0) < 1 ||
          dtb_address_cells(fdt, 0) > 2 ||
          dtb_size_cells(fdt, 0) < 1 ||
          dtb_size_cells(fdt, 0) > 2)
        {
          return DTB_ERR_BADNCELLS;
        }

      ret = find_memory(fdt, image_start, start, &end, &found);
      if (ret < 0)
        {
          return ret;
        }

      if (!found && !allow_unverified)
        {
          return DTB_ERR_NOTFOUND;
        }

      count = dtb_reservation_count(fdt);
      if (count < 0)
        {
          return count;
        }

      for (i = 0; i < count; i++)
        {
          unsigned long long address;
          unsigned long long size;

          ret = dtb_reservation(fdt, i, &address, &size);
          if (ret < 0)
            {
              return ret;
            }

          ret = limit_reservation(address, size, image_start, start, &end);
          if (ret < 0)
            {
              return ret;
            }
        }

      ret = limit_reserved_nodes(fdt, image_start, start, &end, &dynamic);
      if (ret < 0)
        {
          return ret;
        }
    }

  *heap_end = end;
  *unverified = !found;
  *dynamic_reserved = dynamic;
  return 0;
}
