/****************************************************************************
 * libs/shell/shell_cmd_dtinfo.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/stdint.h"
#include "sinxos/string.h"
#include "sinxos/libs/dtb.h"
#include "sinxos/libs/fdt.h"

#include "shell_internal.h"

static void dtinfo_hex(struct shell_context_s *context, uint64_t value,
                       unsigned int digits)
{
  static const char hex[] = "0123456789abcdef";

  shell_puts(context, "0x");
  while (digits > 0)
    {
      digits--;
      shell_putc(context, hex[(value >> (digits * 4)) & 15]);
    }
}

static void dtinfo_name(struct shell_context_s *context, const char *name)
{
  static const char hex[] = "0123456789abcdef";
  const unsigned char *p = (const unsigned char *)name;

  while (*p != 0)
    {
      if (*p < 0x20 || *p > 0x7e || *p == '\\')
        {
          shell_puts(context, "\\x");
          shell_putc(context, hex[*p >> 4]);
          shell_putc(context, hex[*p & 15]);
        }
      else
        {
          shell_putc(context, (char)*p);
        }

      p++;
    }
}

static int dtinfo_strings(const void *data, int length)
{
  const unsigned char *bytes = data;
  int i;

  if (length <= 0 || bytes[length - 1] != 0)
    {
      return 0;
    }

  for (i = 0; i < length; i++)
    {
      if (bytes[i] == 0)
        {
          if (i == 0 || bytes[i - 1] == 0)
            {
              return 0;
            }
        }
      else if (bytes[i] < 0x20 || bytes[i] > 0x7e)
        {
          return 0;
        }
    }

  return 1;
}

static void dtinfo_print_strings(struct shell_context_s *context,
                                 const char *data, int length)
{
  int i;

  shell_putc(context, '"');
  for (i = 0; i < length; i++)
    {
      if (data[i] == '\0')
        {
          shell_putc(context, '"');
          if (i + 1 < length)
            {
              shell_puts(context, ", \"");
            }
        }
      else
        {
          if (data[i] == '"' || data[i] == '\\')
            {
              shell_putc(context, '\\');
            }

          shell_putc(context, data[i]);
        }
    }
}

static void dtinfo_named_string(struct shell_context_s *context,
                                const void *fdt, int node,
                                const char *property)
{
  const char *value;
  int length;

  value = dtb_property(fdt, node, property, &length);
  if (value == NULL)
    {
      shell_puts(context, length == DTB_ERR_NOTFOUND ?
                 "(not specified)" : "(property error)");
    }
  else if (!dtinfo_strings(value, length))
    {
      shell_puts(context, "(invalid string property)");
    }
  else
    {
      dtinfo_print_strings(context, value, length);
    }
}

static int dtinfo_type_is(const void *fdt, int node, const char *type)
{
  const char *value;
  int length;
  size_t expected = strlen(type) + 1;

  value = dtb_property(fdt, node, "device_type", &length);
  return value != NULL && length > 0 && (size_t)length == expected &&
         memcmp(value, type, expected) == 0;
}

static uint64_t dtinfo_cells(const unsigned char *data, int cells)
{
  uint64_t value = 0;
  int i;

  for (i = 0; i < cells * 4; i++)
    {
      value = (value << 8) | data[i];
    }

  return value;
}

static void dtinfo_memory(struct shell_context_s *context,
                          const void *fdt, int node, int root)
{
  const unsigned char *reg;
  int address_cells = dtb_address_cells(fdt, root);
  int size_cells = dtb_size_cells(fdt, root);
  int length;
  int stride;
  int offset;

  shell_puts(context, "  ");
  dtinfo_name(context, dtb_node_name(fdt, node));
  shell_puts(context, " status=");
  dtinfo_named_string(context, fdt, node, "status");
  shell_putc(context, '\n');

  reg = dtb_property(fdt, node, "reg", &length);
  if (reg == NULL)
    {
      shell_puts(context, "    reg: not specified or invalid\n");
      return;
    }

  if (address_cells < 1 || address_cells > 2 ||
      size_cells < 1 || size_cells > 2)
    {
      shell_puts(context, "    reg: unsupported address/size cell count\n");
      return;
    }

  stride = (address_cells + size_cells) * 4;
  if (length == 0 || length % stride != 0)
    {
      shell_puts(context, "    reg: invalid length\n");
      return;
    }

  for (offset = 0; offset < length; offset += stride)
    {
      shell_puts(context, "    base=");
      dtinfo_hex(context, dtinfo_cells(reg + offset, address_cells),
                 address_cells * 8);
      shell_puts(context, " size=");
      dtinfo_hex(context, dtinfo_cells(reg + offset + address_cells * 4,
                                       size_cells), size_cells * 8);
      shell_putc(context, '\n');
    }
}

static int dtinfo_children(struct shell_context_s *context,
                           const void *fdt, int parent)
{
  int child;

  shell_puts(context, "Children:\n");
  for (child = dtb_first_child(fdt, parent); child >= 0;
       child = dtb_next_child(fdt, child))
    {
      shell_puts(context, "  ");
      dtinfo_name(context, dtb_node_name(fdt, child));
      shell_putc(context, '\n');
    }

  return child == DTB_ERR_NOTFOUND ? 0 : child;
}

static int dtinfo_emmc2(struct shell_context_s *context, const void *fdt)
{
  unsigned long long address;
  unsigned long long size;
  unsigned int irq;
  unsigned int flags;
  int node = dtb_next_compatible(fdt, -1, "brcm,bcm2711-emmc2");
  int ret;

  if (node == DTB_ERR_NOTFOUND)
    {
      return 0;
    }

  if (node < 0)
    {
      return node;
    }

  shell_puts(context, "eMMC2: ");
  ret = dtb_node_available_recursive(fdt, node);
  if (ret == 0)
    {
      shell_puts(context, "disabled\n");
      return 0;
    }

  if (ret < 0)
    {
      return ret;
    }

  ret = dtb_translate_reg(fdt, node, 0, &address, &size);
  if (ret < 0)
    {
      return ret;
    }

  ret = dtb_gicv2_interrupt(fdt, node, 0, &irq, &flags);
  if (ret < 0)
    {
      return ret;
    }

  shell_puts(context, "CPU address=");
  dtinfo_hex(context, address, 16);
  shell_puts(context, " size=");
  dtinfo_hex(context, size, 16);
  shell_puts(context, " GIC ID ");
  shell_put_uint(context, irq);
  shell_puts(context, " flags=");
  dtinfo_hex(context, flags, 8);
  shell_putc(context, '\n');
  return 0;
}

static int dtinfo_summary(struct shell_context_s *context, const void *fdt)
{
  unsigned int irq;
  unsigned int flags;
  int cpus;
  int node;
  int ret;
  int count = 0;

  shell_puts(context, "Device tree (describes supplied DTB, not detected hardware)\n");
  shell_puts(context, "Model: ");
  dtinfo_named_string(context, fdt, 0, "model");
  shell_puts(context, "\nCompatible: ");
  dtinfo_named_string(context, fdt, 0, "compatible");
  shell_puts(context, "\nCPUs:\n");

  cpus = dtb_path_offset(fdt, "/cpus");
  if (cpus >= 0)
    {
      for (node = dtb_first_child(fdt, cpus); node >= 0;
           node = dtb_next_child(fdt, node))
        {
          if (!dtinfo_type_is(fdt, node, "cpu"))
            {
              continue;
            }

          count++;
          shell_puts(context, "  ");
          dtinfo_name(context, dtb_node_name(fdt, node));
          shell_puts(context, " compatible=");
          dtinfo_named_string(context, fdt, node, "compatible");
          shell_puts(context, " status=");
          dtinfo_named_string(context, fdt, node, "status");
          shell_putc(context, '\n');
        }

      if (node != DTB_ERR_NOTFOUND)
        {
          return node;
        }
    }
  else if (cpus != DTB_ERR_NOTFOUND)
    {
      return cpus;
    }

  shell_puts(context, "CPU nodes: ");
  shell_put_uint(context, count);
  shell_puts(context, "\nMemory (root address space):\n");
  count = 0;
  for (node = dtb_first_child(fdt, 0); node >= 0;
       node = dtb_next_child(fdt, node))
    {
      if (dtinfo_type_is(fdt, node, "memory"))
        {
          count++;
          dtinfo_memory(context, fdt, node, 0);
        }
    }

  if (node != DTB_ERR_NOTFOUND)
    {
      return node;
    }

  if (count == 0)
    {
      shell_puts(context, "  (no memory nodes)\n");
    }

  node = dtb_next_compatible(fdt, -1, "arm,armv8-timer");
  if (node >= 0)
    {
      ret = dtb_gicv2_interrupt(fdt, node, 2, &irq, &flags);
      if (ret < 0)
        {
          shell_puts(context, "Timer virtual interrupt: ");
          return ret;
        }

      shell_puts(context, "Timer virtual interrupt: GIC ID ");
      shell_put_uint(context, irq);
      shell_puts(context, " flags=");
      dtinfo_hex(context, flags, 8);
      shell_putc(context, '\n');
    }
  else if (node != DTB_ERR_NOTFOUND)
    {
      return node;
    }

  ret = dtinfo_emmc2(context, fdt);
  if (ret < 0)
    {
      return ret;
    }

  shell_puts(context, "Use dtinfo /PATH to inspect a node; reg values are raw bus addresses.\n");
  return dtinfo_children(context, fdt, 0);
}

static void dtinfo_indent(struct shell_context_s *context, int depth)
{
  while (depth-- > 0)
    {
      shell_putc(context, '\t');
    }
}

static int dtinfo_dts_string(const unsigned char *value, int length)
{
  int zeroes = 0;
  int i;

  if (length == 0 || value[length - 1] != 0)
    {
      return 0;
    }

  for (i = 0; i < length; i++)
    {
      unsigned char ch = value[i];

      if (ch == 0)
        {
          zeroes++;
        }
      else if ((ch < 0x20 || ch > 0x7e) &&
               (ch < '\a' || ch > '\r'))
        {
          return 0;
        }
    }

  return zeroes <= length - zeroes;
}

static void dtinfo_dts_value(struct shell_context_s *context,
                             const unsigned char *value, int length)
{
  static const char hex[] = "0123456789abcdef";
  int i;

  if (length == 0)
    {
      shell_puts(context, ";\n");
      return;
    }

  shell_puts(context, " = ");
  if (dtinfo_dts_string(value, length))
    {
      shell_putc(context, '"');
      for (i = 0; i < length - 1; i++)
        {
          const char *escape = NULL;

          switch (value[i])
            {
              case '\0': escape = "\\0"; break;
              case '\a': escape = "\\a"; break;
              case '\b': escape = "\\b"; break;
              case '\t': escape = "\\t"; break;
              case '\n': escape = "\\n"; break;
              case '\v': escape = "\\v"; break;
              case '\f': escape = "\\f"; break;
              case '\r': escape = "\\r"; break;
              case '\\': escape = "\\\\"; break;
              case '"':  escape = "\\\""; break;
              default: break;
            }

          if (escape != NULL)
            {
              shell_puts(context, escape);
            }
          else
            {
              shell_putc(context, (char)value[i]);
            }
        }

      shell_putc(context, '"');
    }
  else if (length % 4 == 0)
    {
      shell_putc(context, '<');
      for (i = 0; i < length; i += 4)
        {
          uint64_t cell = dtinfo_cells(value + i, 1);
          uint64_t remaining = cell >> 8;
          unsigned int digits = 2;

          while (remaining != 0)
            {
              digits++;
              remaining >>= 4;
            }

          if (i != 0)
            {
              shell_putc(context, ' ');
            }

          dtinfo_hex(context, cell, digits);
        }

      shell_putc(context, '>');
    }
  else
    {
      shell_putc(context, '[');
      for (i = 0; i < length; i++)
        {
          if (i != 0)
            {
              shell_putc(context, ' ');
            }

          shell_putc(context, hex[value[i] >> 4]);
          shell_putc(context, hex[value[i] & 15]);
        }

      shell_putc(context, ']');
    }

  shell_puts(context, ";\n");
}

static int dtinfo_dts_node(struct shell_context_s *context, const void *fdt,
                           int node, int indent)
{
  const unsigned char *value;
  const char *name;
  int property;
  int length;
  int depth = 0;

  for (;;)
    {
      int next_depth = depth;
      int next;

      dtinfo_indent(context, indent + depth);
      name = dtb_node_name(fdt, node);
      if (name[0] == '\0')
        {
          shell_putc(context, '/');
        }
      else
        {
          dtinfo_name(context, name);
        }

      shell_puts(context, " {\n");
      for (property = dtb_first_property(fdt, node); property >= 0;
           property = dtb_next_property(fdt, property))
        {
          value = dtb_property_by_offset(fdt, property, &name, &length);
          if (value == NULL)
            {
              return length;
            }

          dtinfo_indent(context, indent + depth + 1);
          dtinfo_name(context, name);
          dtinfo_dts_value(context, value, length);
        }

      if (property != DTB_ERR_NOTFOUND)
        {
          return property;
        }

      next = dtb_next_node(fdt, node, &next_depth);
      if (next < 0)
        {
          return next;
        }

      while (depth >= 0 && depth >= next_depth)
        {
          dtinfo_indent(context, indent + depth);
          shell_puts(context, "};\n");
          depth--;
        }

      if (next_depth < 0)
        {
          return 0;
        }

      shell_putc(context, '\n');
      depth = next_depth;
      node = next;
    }
}

static int dtinfo_dts(struct shell_context_s *context, const void *fdt,
                      const char *path)
{
  int node = dtb_path_offset(fdt, path);
  int indent;

  if (node < 0)
    {
      return node;
    }

  indent = dtb_node_depth(fdt, node);
  if (indent < 0)
    {
      return indent;
    }

  if (node == 0)
    {
      int count = dtb_reservation_count(fdt);
      int i;

      if (count < 0)
        {
          return count;
        }

      shell_puts(context, "/dts-v1/;\n\n");
      for (i = 0; i < count; i++)
        {
          unsigned long long address;
          unsigned long long size;
          int ret = dtb_reservation(fdt, i, &address, &size);

          if (ret < 0)
            {
              return ret;
            }

          shell_puts(context, "/memreserve/\t");
          dtinfo_hex(context, address, 16);
          shell_putc(context, ' ');
          dtinfo_hex(context, size, 16);
          shell_puts(context, ";\n");
        }
    }

  return dtinfo_dts_node(context, fdt, node, indent);
}

int shell_cmd_dtinfo(int argc, char *argv[], struct shell_context_s *context)
{
  const void *fdt;
  int ret;

  if (argc > 2 || (argc == 2 && argv[1][0] != '/' &&
                   strcmp(argv[1], "--summary") != 0))
    {
      shell_puts(context, "Usage: dtinfo [--summary | ABSOLUTE-PATH]\n");
      return -1;
    }

  fdt = fdt_get();
  if (fdt == NULL)
    {
      shell_puts(context, "dtinfo: no DTB registered\n");
      return -1;
    }

  ret = dtb_check(fdt, fdt_get_size());
  if (ret == 0)
    {
      ret = argc == 2 && strcmp(argv[1], "--summary") == 0 ?
            dtinfo_summary(context, fdt) :
            dtinfo_dts(context, fdt, argc == 1 ? "/" : argv[1]);
    }

  if (ret < 0)
    {
      shell_puts(context, "dtinfo: ");
      shell_puts(context, dtb_error(ret));
      shell_putc(context, '\n');
      return -1;
    }

  return 0;
}
