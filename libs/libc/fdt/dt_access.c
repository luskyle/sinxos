/****************************************************************************
 * libs/libc/fdt/dt_access.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <libfdt.h>
#include <string.h>

#include "sinxos/libs/dtb.h"

_Static_assert(DTB_ERR_NOTFOUND == -FDT_ERR_NOTFOUND,
               "DTB and libfdt error codes must agree");
_Static_assert(DTB_ERR_BADNCELLS == -FDT_ERR_BADNCELLS &&
               DTB_ERR_BADVALUE == -FDT_ERR_BADVALUE,
               "DTB and libfdt error codes must agree");

int dtb_check(const void *blob, unsigned int size)
{
  const char *name;
  int length;
  int ret;

  if (blob == NULL)
    {
      return -FDT_ERR_BADMAGIC;
    }

  ret = fdt_check_full(blob, size);
  if (ret < 0)
    {
      return ret;
    }

  name = fdt_get_name(blob, 0, &length);
  if (name == NULL)
    {
      return length;
    }

  return length == 0 ? 0 : -FDT_ERR_BADSTRUCTURE;
}

const char *dtb_error(int error)
{
  return fdt_strerror(error);
}

int dtb_path_offset(const void *blob, const char *path)
{
  return fdt_path_offset(blob, path);
}

int dtb_parent(const void *blob, int node)
{
  return fdt_parent_offset(blob, node);
}

int dtb_property_node(const void *blob, int node, const char *property)
{
  const fdt32_t *value;
  uint32_t phandle;
  int length;
  int target;
  int next;

  if (property == NULL || property[0] == '\0')
    {
      return -FDT_ERR_BADVALUE;
    }

  value = fdt_getprop(blob, node, property, &length);
  if (value == NULL)
    {
      return length;
    }

  if (length != sizeof(*value))
    {
      return -FDT_ERR_BADVALUE;
    }

  phandle = fdt32_to_cpu(*value);
  target = fdt_node_offset_by_phandle(blob, phandle);
  if (target < 0)
    {
      return target;
    }

  for (next = fdt_next_node(blob, target, NULL); next >= 0;
       next = fdt_next_node(blob, next, NULL))
    {
      if (fdt_get_phandle(blob, next) == phandle)
        {
          return -FDT_ERR_BADPHANDLE;
        }
    }

  return next == -FDT_ERR_NOTFOUND ? target : next;
}

int dtb_phandle_node(const void *blob, unsigned int phandle)
{
  int target;
  int next;

  if (blob == NULL || phandle == 0)
    {
      return -FDT_ERR_BADPHANDLE;
    }

  target = fdt_node_offset_by_phandle(blob, phandle);
  if (target < 0)
    {
      return target;
    }

  for (next = fdt_next_node(blob, target, NULL); next >= 0;
       next = fdt_next_node(blob, next, NULL))
    {
      if (fdt_get_phandle(blob, next) == phandle)
        {
          return -FDT_ERR_BADPHANDLE;
        }
    }

  return next == -FDT_ERR_NOTFOUND ? target : next;
}

int dtb_next_compatible(const void *blob, int previous,
                        const char *compatible)
{
  int node;

  if (compatible == NULL || compatible[0] == '\0')
    {
      return -FDT_ERR_BADVALUE;
    }

  for (node = fdt_next_node(blob, previous, NULL); node >= 0;
       node = fdt_next_node(blob, node, NULL))
    {
      int count = fdt_stringlist_count(blob, node, "compatible");
      int match;

      if (count == -FDT_ERR_NOTFOUND)
        {
          continue;
        }

      if (count <= 0)
        {
          return count < 0 ? count : -FDT_ERR_BADVALUE;
        }

      match = fdt_stringlist_search(blob, node, "compatible", compatible);
      if (match >= 0)
        {
          return node;
        }

      if (match != -FDT_ERR_NOTFOUND)
        {
          return match;
        }
    }

  return node;
}

int dtb_node_available(const void *blob, int node)
{
  const char *status;
  const char *end;
  int length;

  status = fdt_getprop(blob, node, "status", &length);
  if (status == NULL)
    {
      return length == -FDT_ERR_NOTFOUND ? 1 : length;
    }

  end = memchr(status, '\0', (size_t)length);
  if (end == NULL || end != status + length - 1)
    {
      return -FDT_ERR_BADVALUE;
    }

  return strcmp(status, "ok") == 0 || strcmp(status, "okay") == 0;
}

int dtb_node_available_recursive(const void *blob, int node)
{
  int ret;

  for (;;)
    {
      ret = dtb_node_available(blob, node);
      if (ret <= 0 || node == 0)
        {
          return ret;
        }

      node = dtb_parent(blob, node);
      if (node < 0)
        {
          return node;
        }
    }
}

int dtb_gicv2_interrupt(const void *blob, int node, unsigned int index,
                        unsigned int *id, unsigned int *flags)
{
  const fdt32_t *value;
  const fdt32_t *interrupts;
  uint32_t type;
  uint32_t number;
  uint32_t irqflags;
  uint32_t phandle;
  uint32_t trigger;
  int parent = node;
  int controller;
  int next;
  int count;
  int length;
  int ret;

  if (id == NULL || flags == NULL || id == flags)
    {
      return -FDT_ERR_BADVALUE;
    }

  ret = dtb_node_available_recursive(blob, node);
  if (ret <= 0)
    {
      return ret < 0 ? ret : -FDT_ERR_BADVALUE;
    }

  value = fdt_getprop(blob, node, "interrupts-extended", &length);
  if (value != NULL)
    {
      return -FDT_ERR_BADVALUE;
    }
  if (length != -FDT_ERR_NOTFOUND)
    {
      return length;
    }

  for (;;)
    {
      if (parent != node)
        {
          value = fdt_getprop(blob, parent, "interrupt-map", &length);
          if (value != NULL)
            {
              return -FDT_ERR_BADVALUE;
            }
          if (length != -FDT_ERR_NOTFOUND)
            {
              return length;
            }
        }

      value = fdt_getprop(blob, parent, "interrupt-parent", &length);
      if (value != NULL)
        {
          if (length != sizeof(*value))
            {
              return -FDT_ERR_BADVALUE;
            }
          phandle = fdt32_to_cpu(*value);
          controller = fdt_node_offset_by_phandle(blob, phandle);
          break;
        }
      if (length != -FDT_ERR_NOTFOUND)
        {
          return length;
        }
      if (parent == 0)
        {
          return -FDT_ERR_NOTFOUND;
        }
      parent = fdt_parent_offset(blob, parent);
      if (parent < 0)
        {
          return parent;
        }
    }

  if (controller < 0)
    {
      return controller;
    }
  for (next = fdt_next_node(blob, controller, NULL); next >= 0;
       next = fdt_next_node(blob, next, NULL))
    {
      if (fdt_get_phandle(blob, next) == phandle)
        {
          return -FDT_ERR_BADPHANDLE;
        }
    }
  if (next != -FDT_ERR_NOTFOUND)
    {
      return next;
    }
  ret = dtb_node_available_recursive(blob, controller);
  if (ret <= 0)
    {
      return ret < 0 ? ret : -FDT_ERR_BADVALUE;
    }
  value = fdt_getprop(blob, controller, "interrupt-map", &length);
  if (value != NULL)
    {
      return -FDT_ERR_BADVALUE;
    }
  if (length != -FDT_ERR_NOTFOUND)
    {
      return length;
    }
  count = fdt_stringlist_count(blob, controller, "compatible");
  if (count <= 0)
    {
      return count < 0 ? count : -FDT_ERR_BADVALUE;
    }
  ret = fdt_node_check_compatible(blob, controller, "arm,gic-400");
  if (ret == 1)
    {
      ret = fdt_node_check_compatible(blob, controller, "arm,cortex-a15-gic");
    }
  if (ret != 0)
    {
      return ret < 0 ? ret : -FDT_ERR_BADVALUE;
    }

  value = fdt_getprop(blob, controller, "interrupt-controller", &length);
  if (value == NULL)
    {
      return length;
    }
  if (length != 0)
    {
      return -FDT_ERR_BADVALUE;
    }
  value = fdt_getprop(blob, controller, "#interrupt-cells", &length);
  if (value == NULL)
    {
      return length;
    }
  if (length != sizeof(*value) || fdt32_to_cpu(*value) != 3)
    {
      return -FDT_ERR_BADNCELLS;
    }

  interrupts = fdt_getprop(blob, node, "interrupts", &length);
  if (interrupts == NULL)
    {
      return length;
    }
  if (length == 0 || length % (3 * sizeof(*interrupts)) != 0)
    {
      return -FDT_ERR_BADVALUE;
    }
  if (index >= (unsigned int)length / (3 * sizeof(*interrupts)))
    {
      return -FDT_ERR_NOTFOUND;
    }

  interrupts += index * 3;
  type = fdt32_to_cpu(interrupts[0]);
  number = fdt32_to_cpu(interrupts[1]);
  irqflags = fdt32_to_cpu(interrupts[2]);
  trigger = irqflags & 15;
  if ((irqflags & ~0xff0fU) != 0 ||
      (trigger != 1 && trigger != 2 && trigger != 4 && trigger != 8) ||
      (type == 0 && (number > 987 || (irqflags & 0xff00U) != 0)) ||
      (type == 1 && number > 15) || type > 1)
    {
      return -FDT_ERR_BADVALUE;
    }

  *id = number + (type == 0 ? 32 : 16);
  *flags = irqflags;
  return 0;
}

const char *dtb_node_name(const void *blob, int node)
{
  return fdt_get_name(blob, node, NULL);
}

const void *dtb_property(const void *blob, int node, const char *name,
                         int *length)
{
  return fdt_getprop(blob, node, name, length);
}

int dtb_first_child(const void *blob, int node)
{
  return fdt_first_subnode(blob, node);
}

int dtb_next_child(const void *blob, int node)
{
  return fdt_next_subnode(blob, node);
}

int dtb_next_node(const void *blob, int node, int *depth)
{
  return fdt_next_node(blob, node, depth);
}

int dtb_node_depth(const void *blob, int node)
{
  return fdt_node_depth(blob, node);
}

int dtb_reservation_count(const void *blob)
{
  return fdt_num_mem_rsv(blob);
}

int dtb_reservation(const void *blob, int index,
                    unsigned long long *address, unsigned long long *size)
{
  uint64_t start;
  uint64_t length;
  int ret = fdt_get_mem_rsv(blob, index, &start, &length);

  if (ret == 0)
    {
      *address = start;
      *size = length;
    }

  return ret;
}

static int dtb_find_property(const void *blob, int offset)
{
  int nesting = 0;

  for (;;)
    {
      int next;
      uint32_t tag = fdt_next_tag(blob, offset, &next);

      if (next < 0)
        {
          return next;
        }

      if (tag == FDT_PROP && nesting == 0)
        {
          return offset;
        }
      else if (tag == FDT_BEGIN_NODE)
        {
          nesting++;
        }
      else if (tag == FDT_END_NODE)
        {
          if (nesting == 0)
            {
              return -FDT_ERR_NOTFOUND;
            }

          nesting--;
        }
      else if (tag == FDT_END)
        {
          return -FDT_ERR_BADSTRUCTURE;
        }

      offset = next;
    }
}

int dtb_first_property(const void *blob, int node)
{
  int next;
  uint32_t tag = fdt_next_tag(blob, node, &next);

  if (next < 0)
    {
      return next;
    }

  return tag == FDT_BEGIN_NODE ? dtb_find_property(blob, next) :
                                -FDT_ERR_BADOFFSET;
}

int dtb_next_property(const void *blob, int property)
{
  int next;
  uint32_t tag = fdt_next_tag(blob, property, &next);

  if (next < 0)
    {
      return next;
    }

  return tag == FDT_PROP ? dtb_find_property(blob, next) :
                           -FDT_ERR_BADOFFSET;
}

const void *dtb_property_by_offset(const void *blob, int property,
                                   const char **name, int *length)
{
  return fdt_getprop_by_offset(blob, property, name, length);
}

int dtb_address_cells(const void *blob, int node)
{
  return fdt_address_cells(blob, node);
}

int dtb_size_cells(const void *blob, int node)
{
  return fdt_size_cells(blob, node);
}

static int dtb_bus_cells(const void *blob, int node, int *address_cells,
                         int *size_cells)
{
  int address = fdt_address_cells(blob, node);
  int size = fdt_size_cells(blob, node);

  if (address < 0)
    {
      return address;
    }

  if (size < 0)
    {
      return size;
    }

  if (address > 2 || size > 2)
    {
      return -FDT_ERR_BADNCELLS;
    }

  *address_cells = address;
  *size_cells = size;
  return 0;
}

static uint64_t dtb_read_cells(const unsigned char *data, int cells)
{
  uint64_t value = 0;
  int i;

  for (i = 0; i < cells * 4; i++)
    {
      value = (value << 8) | data[i];
    }

  return value;
}

static int dtb_range_fits(uint64_t address, uint64_t size, int cells)
{
  uint64_t max = cells == 1 ? UINT32_MAX : UINT64_MAX;

  return address <= max && (size == 0 || size - 1 <= max - address);
}

int dtb_reg(const void *blob, int node, unsigned int index,
            unsigned long long *address, unsigned long long *size)
{
  const unsigned char *reg;
  uint64_t start;
  uint64_t length_value;
  int parent;
  int address_cells;
  int size_cells;
  int length;
  int stride;
  int ret;

  if (address == NULL || size == NULL)
    {
      return -FDT_ERR_BADVALUE;
    }

  parent = fdt_parent_offset(blob, node);
  if (parent < 0)
    {
      return parent;
    }

  ret = dtb_bus_cells(blob, parent, &address_cells, &size_cells);
  if (ret < 0)
    {
      return ret;
    }

  reg = fdt_getprop(blob, node, "reg", &length);
  if (reg == NULL)
    {
      return length;
    }

  stride = (address_cells + size_cells) * 4;
  if (length == 0 || length % stride != 0)
    {
      return -FDT_ERR_BADVALUE;
    }

  if (index >= (unsigned int)(length / stride))
    {
      return -FDT_ERR_NOTFOUND;
    }

  reg += index * (unsigned int)stride;
  start = dtb_read_cells(reg, address_cells);
  length_value = dtb_read_cells(reg + address_cells * 4, size_cells);
  if (!dtb_range_fits(start, length_value, address_cells))
    {
      return -FDT_ERR_BADVALUE;
    }

  *address = start;
  *size = length_value;
  return 0;
}

int dtb_translate_reg(const void *blob, int node, unsigned int index,
                      unsigned long long *address, unsigned long long *size)
{
  unsigned long long start;
  unsigned long long length_value;
  int bus;
  int ret;

  if (address == NULL || size == NULL)
    {
      return -FDT_ERR_BADVALUE;
    }

  ret = dtb_reg(blob, node, index, &start, &length_value);
  if (ret < 0)
    {
      return ret;
    }

  bus = fdt_parent_offset(blob, node);
  while (bus != 0)
    {
      const unsigned char *ranges;
      int parent = fdt_parent_offset(blob, bus);
      int child_cells;
      int size_cells;
      int parent_cells;
      int length;
      int stride;
      int offset;
      int matched = 0;

      if (parent < 0)
        {
          return parent;
        }

      ret = dtb_bus_cells(blob, bus, &child_cells, &size_cells);
      if (ret < 0)
        {
          return ret;
        }

      parent_cells = fdt_address_cells(blob, parent);
      if (parent_cells < 0)
        {
          return parent_cells;
        }

      if (parent_cells > 2)
        {
          return -FDT_ERR_BADNCELLS;
        }

      ranges = fdt_getprop(blob, bus, "ranges", &length);
      if (ranges == NULL)
        {
          return length;
        }

      if (length == 0)
        {
          if (!dtb_range_fits(start, length_value, parent_cells))
            {
              return -FDT_ERR_BADVALUE;
            }

          bus = parent;
          continue;
        }

      if (size_cells == 0)
        {
          return -FDT_ERR_BADNCELLS;
        }

      stride = (child_cells + parent_cells + size_cells) * 4;
      if (length % stride != 0)
        {
          return -FDT_ERR_BADVALUE;
        }

      for (offset = 0; offset < length; offset += stride)
        {
          const unsigned char *entry = ranges + offset;
          uint64_t child = dtb_read_cells(entry, child_cells);
          uint64_t base = dtb_read_cells(entry + child_cells * 4,
                                         parent_cells);
          uint64_t span = dtb_read_cells(entry +
                                         (child_cells + parent_cells) * 4,
                                         size_cells);
          uint64_t delta;

          if (!dtb_range_fits(child, span, child_cells) ||
              !dtb_range_fits(base, span, parent_cells))
            {
              return -FDT_ERR_BADVALUE;
            }

          if (start < child)
            {
              continue;
            }

          delta = start - child;
          if (delta >= span || length_value > span - delta)
            {
              continue;
            }

          start = base + delta;
          matched = 1;
          break;
        }

      if (!matched)
        {
          return -FDT_ERR_NOTFOUND;
        }

      bus = parent;
    }

  *address = start;
  *size = length_value;
  return 0;
}
