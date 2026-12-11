/****************************************************************************
 * libs/libc/fdt/dt_access.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <libfdt.h>

#include "sinxos/libs/dtb.h"

_Static_assert(DTB_ERR_NOTFOUND == -FDT_ERR_NOTFOUND,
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
