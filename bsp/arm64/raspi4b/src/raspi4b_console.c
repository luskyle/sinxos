/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_console.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/fs/fs.h"
#include "sinxos/stdio.h"

#include "raspi4b_console.h"

#define PL011_DATA       0
#define PL011_FLAG       6
#define PL011_FLAG_RXFE  (1u << 4)
#define PL011_FLAG_TXFF  (1u << 5)

static volatile unsigned int *const g_uart =
  (volatile unsigned int *)CONFIG_UART1_BASE;

static void raspi4b_uart_putc(char ch)
{
  while ((g_uart[PL011_FLAG] & PL011_FLAG_TXFF) != 0)
    {
    }

  g_uart[PL011_DATA] = (unsigned int)(unsigned char)ch;
}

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
      raspi4b_uart_putc(buffer[i]);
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
  return register_driver("/dev/console", &g_console_ops, 0666, NULL);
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
      raspi4b_uart_putc(text[i]);
    }
}
