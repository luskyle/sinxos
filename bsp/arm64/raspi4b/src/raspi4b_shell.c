/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_shell.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/libs/shell.h"
#ifdef CONFIG_DEVICE_TREE
#  include "sinxos/libs/fdt.h"
#  include "sinxos/stdio.h"
#endif

#define PL011_DATA       0
#define PL011_FLAG       6
#define PL011_FLAG_RXFE  (1u << 4)
#define PL011_FLAG_TXFF  (1u << 5)

static volatile unsigned int *const g_uart =
  (volatile unsigned int *)CONFIG_UART1_BASE;

static void raspi4b_shell_putc(char ch)
{
  while ((g_uart[PL011_FLAG] & PL011_FLAG_TXFF) != 0)
    {
    }

  g_uart[PL011_DATA] = (unsigned int)(unsigned char)ch;
}

static int raspi4b_shell_read_char(void *arg, char *ch)
{
  (void)arg;

  while ((g_uart[PL011_FLAG] & PL011_FLAG_RXFE) != 0)
    {
    }

  *ch = (char)(g_uart[PL011_DATA] & 0xffu);
  return 0;
}

static void raspi4b_shell_write(void *arg, const char *data, size_t length)
{
  size_t i;

  (void)arg;

  for (i = 0; i < length; i++)
    {
      if (data[i] == '\n')
        {
          raspi4b_shell_putc('\r');
        }

      raspi4b_shell_putc(data[i]);
    }
}

int sinxos_shell_main(int argc, char *argv[])
{
  static const struct sinxos_shell_io_s io =
  {
    .arg       = NULL,
    .read_char = raspi4b_shell_read_char,
    .write     = raspi4b_shell_write,
    .prompt    = "sinxos-rpi4b> ",
  };
  static const char ready[] = "SinxOS Raspberry Pi 4B shell ready\n";

  (void)argc;
  (void)argv;

  raspi4b_shell_write(NULL, ready, sizeof(ready) - 1);
#ifdef CONFIG_DEVICE_TREE
  if (fdt_get() != NULL)
    {
      char fdt_status[80];
      int length = snprintf(fdt_status, sizeof(fdt_status),
                            "DTB: registered (%u bytes)\n",
                            fdt_get_size());
      if (length > 0)
        {
          raspi4b_shell_write(NULL, fdt_status, (size_t)length);
        }
    }
  else
    {
      char fdt_status[80];
      int length = snprintf(fdt_status, sizeof(fdt_status),
                            "DTB: unavailable\n");
      if (length > 0)
        {
          raspi4b_shell_write(NULL, fdt_status, (size_t)length);
        }
    }
#endif

  return sinxos_shell_run(&io);
}
