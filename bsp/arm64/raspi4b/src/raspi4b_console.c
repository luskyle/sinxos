/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_console.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"
#include "sinxos/stdint.h"
#include "sinxos/stdio.h"
#if defined(CONFIG_DEVICE_TREE) && defined(CONFIG_LIBC_FDT)
#  include "sinxos/libs/dtb.h"
#  include "sinxos/libs/fdt.h"
#endif

#include "raspi4b_console.h"

#define PL011_DATA       0
#define PL011_FLAG       6
#define PL011_FLAG_RXFE  (1u << 4)
#define PL011_FLAG_TXFF  (1u << 5)
#define PL011_MIN_SIZE   ((PL011_FLAG + 1) * sizeof(unsigned int))
#define RASPI4B_PL011_NODE "/soc/serial@7e201000"

static volatile unsigned int *g_uart =
  (volatile unsigned int *)CONFIG_UART1_BASE;

static void raspi4b_uart_putc(volatile unsigned int *uart, char ch)
{
  while ((uart[PL011_FLAG] & PL011_FLAG_TXFF) != 0)
    {
    }

  uart[PL011_DATA] = (unsigned int)(unsigned char)ch;
}

static void raspi4b_early_message(const char *text)
{
  volatile unsigned int *uart = (volatile unsigned int *)CONFIG_UART1_BASE;

  while (*text != '\0')
    {
      raspi4b_uart_putc(uart, *text++);
    }
}

#if defined(CONFIG_DEVICE_TREE) && defined(CONFIG_LIBC_FDT)
static void raspi4b_dtb_error(const char *message, int error)
{
  raspi4b_early_message(message);
  raspi4b_early_message(dtb_error(error));
  raspi4b_early_message("\r\n");
}

static int raspi4b_console_dtb(const void *fdt, uintptr_t *base)
{
  unsigned long long address;
  unsigned long long size;
  int node;
  int current;
  int match = -1;
  int ret;

  ret = dtb_check(fdt, fdt_get_size());
  if (ret < 0)
    {
      raspi4b_dtb_error("console: invalid DTB: ", ret);
      return -EINVAL;
    }

  node = dtb_path_offset(fdt, RASPI4B_PL011_NODE);
  if (node < 0)
    {
      raspi4b_early_message("console: PL011 node not found\r\n");
      return -ENODEV;
    }

  do
    {
      match = dtb_next_compatible(fdt, match, "arm,pl011");
    }
  while (match >= 0 && match != node);

  if (match < 0)
    {
      raspi4b_dtb_error("console: PL011 compatible mismatch or error: ",
                         match);
      return -ENODEV;
    }

  for (current = node; current >= 0; current = dtb_parent(fdt, current))
    {
      ret = dtb_node_available(fdt, current);
      if (ret <= 0)
        {
          raspi4b_early_message(ret == 0 ? "console: DTB node disabled\r\n" :
                                          "console: invalid DTB status\r\n");
          return -ENODEV;
        }

      if (current == 0)
        {
          break;
        }
    }

  if (current != 0)
    {
      raspi4b_early_message("console: invalid DTB parent\r\n");
      return -EINVAL;
    }

  ret = dtb_translate_reg(fdt, node, 0, &address, &size);
  if (ret < 0)
    {
      raspi4b_dtb_error("console: cannot translate DTB reg: ", ret);
      return -EINVAL;
    }

  if (size < PL011_MIN_SIZE || address % sizeof(unsigned int) != 0 ||
      address > UINTPTR_MAX || address < CONFIG_DEVICEIO_BASEADDR ||
      address - CONFIG_DEVICEIO_BASEADDR >= CONFIG_DEVICEIO_SIZE ||
      size > CONFIG_DEVICEIO_SIZE - (address - CONFIG_DEVICEIO_BASEADDR))
    {
      raspi4b_early_message("console: DTB reg outside mapped device region\r\n");
      return -ERANGE;
    }

  *base = (uintptr_t)address;
  return 0;
}
#endif

static ssize_t raspi4b_console_read(struct file *filep, char *buffer,
                                    size_t length)
{
  (void)filep;

  if (length == 0)
    {
      return 0;
    }

  while ((g_uart[PL011_FLAG] & PL011_FLAG_RXFE) != 0)
    {
    }

  buffer[0] = (char)(g_uart[PL011_DATA] & 0xffu);
  return 1;
}

static ssize_t raspi4b_console_write(struct file *filep, const char *buffer,
                                     size_t length)
{
  size_t i;

  (void)filep;
  for (i = 0; i < length; i++)
    {
      raspi4b_uart_putc(g_uart, buffer[i]);
    }

  return length;
}

static const struct file_operations g_console_ops =
{
  .read = raspi4b_console_read,
  .write = raspi4b_console_write,
};

int raspi4b_console_register(void)
{
  int ret;

#if defined(CONFIG_DEVICE_TREE) && defined(CONFIG_LIBC_FDT)
  const void *fdt = fdt_get();

  if (fdt != NULL)
    {
      uintptr_t base;
      char message[80];
      int length;

      ret = raspi4b_console_dtb(fdt, &base);
      if (ret < 0)
        {
          return ret;
        }

      g_uart = (volatile unsigned int *)base;
      length = snprintf(message, sizeof(message),
                        "console: PL011 DTB address 0x%lx\r\n",
                        (unsigned long)base);
      if (length > 0 && (size_t)length < sizeof(message))
        {
          raspi4b_early_message(message);
        }
    }
  else
    {
      raspi4b_early_message("console: no registered DTB; using configured UART\r\n");
    }
#else
  raspi4b_early_message("console: DTB discovery disabled; using configured UART\r\n");
#endif

  ret = register_driver("/dev/console", &g_console_ops, 0666, NULL);
  return ret;
}

void raspi4b_console_error(const char *message, int error)
{
  char text[128];
  int i;
  int length = snprintf(text, sizeof(text), "console: %s (%d)\r\n",
                        message, error);

  if (length < 0)
    {
      return;
    }

  for (i = 0; i < length && (size_t)i < sizeof(text) - 1; i++)
    {
      raspi4b_uart_putc((volatile unsigned int *)CONFIG_UART1_BASE, text[i]);
    }
}
