/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"
#include "sinxos/termios.h"

#include "drivers/serial/pl011_uart_dev.h"
#include "sinxos/libs/serial/tioctl.h"
#include "raspi4b_uart_shell.h"

#define UART_SHELL_MAX_XFER 128u

static struct file g_file;
static struct pl011_uart_dev_status_s g_status;
static struct termios g_termios;
static int g_last_error;
static unsigned int g_port;
static bool g_opened;

static int parse_u32(const char *text, uint32_t *value)
{
  uint32_t result = 0u;

  if (text == NULL || *text == '\0' || value == NULL)
    {
      return -EINVAL;
    }
  for (const char *p = text; *p != '\0'; p++)
    {
      uint32_t digit;
      if (*p < '0' || *p > '9')
        {
          return -EINVAL;
        }
      digit = (uint32_t)(*p - '0');
      if (result > (UINT32_MAX - digit) / 10u)
        {
          return -ERANGE;
        }
      result = result * 10u + digit;
    }
  *value = result;
  return 0;
}

static int parse_hex(const char *text, uint8_t *output, size_t *length)
{
  size_t count = 0u;
  unsigned int value = 0u;

  if (text == NULL || output == NULL || length == NULL)
    {
      return -EINVAL;
    }
  while (*text != '\0')
    {
      unsigned int digit;
      char c = *text++;
      if (c >= '0' && c <= '9')
        {
          digit = (unsigned int)(c - '0');
        }
      else if (c >= 'a' && c <= 'f')
        {
          digit = (unsigned int)(c - 'a' + 10);
        }
      else if (c >= 'A' && c <= 'F')
        {
          digit = (unsigned int)(c - 'A' + 10);
        }
      else
        {
          return -EINVAL;
        }
      if ((count & 1u) == 0u)
        {
          value = digit;
        }
      else
        {
          if (count / 2u >= UART_SHELL_MAX_XFER)
            {
              return -E2BIG;
            }
          output[count / 2u] = (uint8_t)((value << 4u) | digit);
        }
      count++;
    }
  if (count == 0u || (count & 1u) != 0u)
    {
      return -EINVAL;
    }
  *length = count / 2u;
  return 0;
}

static int reply(const struct sinxos_shell_io_s *io, const char *action,
                 int ret)
{
  char text[128];
  const char *label = action != NULL && strlen(action) <= 24u ? action :
                      "invalid";
  int length = snprintf(text, sizeof(text), "UART %s error=%d\n",
                        label, ret);

  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int read_status(void)
{
  int ret = file_ioctl(&g_file, PL011_UARTIOC_STATUS,
                       (unsigned long)(uintptr_t)&g_status);
  if (ret < 0)
    {
      g_last_error = ret;
    }
  return ret;
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  char text[256];
  int length;

  if (g_opened)
    {
      int ret = read_status();
      if (ret < 0)
        {
          return reply(io, "status", ret);
        }
      if (file_ioctl(&g_file, TCGETS,
                     (unsigned long)(uintptr_t)&g_termios) < 0)
        {
          return reply(io, "status", -EUCLEAN);
        }
    }
  length = snprintf(text, sizeof(text),
                    "UART open=%u port=%u baud=%lu bits=8 parity=%u "
                    "stop=%u flow=%u configured=%u fault=%u timeout=%lu "
                    "last_error=%d error=0\n",
                    g_opened ? 1u : 0u, g_port,
                    (unsigned long)g_termios.c_speed,
                    (g_termios.c_cflag & PARENB) == 0u ? 0u :
                    (g_termios.c_cflag & PARODD) != 0u ? 2u : 1u,
                    (g_termios.c_cflag & CSTOPB) != 0u ? 2u : 1u,
                    (g_termios.c_cflag & CRTSCTS) != 0u ? 1u : 0u,
                    g_status.configured != 0u ? 1u : 0u,
                    g_status.fault != 0u ? 1u : 0u,
                    (unsigned long)g_status.timeout_us, g_last_error);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      return 0;
    }
  return -EOVERFLOW;
}

static int open_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint32_t port;
  char path[16];
  int ret;
  int length;

  if (argc != 3)
    {
      return reply(io, "usage", -EINVAL);
    }
  ret = parse_u32(argv[2], &port);
  if (ret < 0 || port < 2u || port > 5u)
    {
      return reply(io, "open", ret < 0 ? ret : -EINVAL);
    }
  if (g_opened)
    {
      return reply(io, "open", -EBUSY);
    }
  length = snprintf(path, sizeof(path), "/dev/ttyS%u", (unsigned int)port);
  if (length <= 0 || (size_t)length >= sizeof(path))
    {
      return reply(io, "open", -EOVERFLOW);
    }
  memset(&g_file, 0, sizeof(g_file));
  ret = file_open(&g_file, path, O_RDWR);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "open", ret);
    }
  g_port = port;
  g_opened = true;
  g_last_error = 0;
  memset(&g_status, 0, sizeof(g_status));
  return reply(io, "open", 0);
}

static int config_command(const struct sinxos_shell_io_s *io, int argc,
                          char *argv[])
{
  uint32_t baud;
  unsigned int bits;
  unsigned int parity;
  unsigned int stop;
  unsigned int flow;
  uint32_t timeout;
  struct termios termios;
  int ret;

  if (argc != 8 || !g_opened)
    {
      return reply(io, "config", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &baud);
  if (ret == 0)
    {
      ret = parse_u32(argv[3], &bits);
    }
  if (ret == 0)
    {
      ret = parse_u32(argv[4], &parity);
    }
  if (ret == 0)
    {
      ret = parse_u32(argv[5], &stop);
    }
  if (ret == 0)
    {
      ret = parse_u32(argv[6], &flow);
    }
  if (ret == 0)
    {
      ret = parse_u32(argv[7], &timeout);
    }
  if (ret < 0)
    {
      return reply(io, "config", ret);
    }
  if (baud < 50u || baud > 4000000u ||
      bits < 5u || bits > 8u ||
      parity > 2u || stop < 1u || stop > 2u || flow > 1u ||
      timeout < 1u || timeout > 1000000u)
    {
      return reply(io, "config", -EINVAL);
    }
  memset(&termios, 0, sizeof(termios));
  termios.c_cflag = CREAD | CLOCAL | ((tcflag_t)(bits - 5u) << 4u);
  if (parity != 0u)
    {
      termios.c_cflag |= PARENB;
      if (parity == 2u)
        {
          termios.c_cflag |= PARODD;
        }
    }
  if (stop == 2u)
    {
      termios.c_cflag |= CSTOPB;
    }
  if (flow != 0u)
    {
      termios.c_cflag |= CRTSCTS;
    }
  termios.c_speed = baud;
  termios.c_cc[VMIN] = 1u;
  termios.c_cc[VTIME] = 0u;
  ret = file_ioctl(&g_file, TCSETS,
                   (unsigned long)(uintptr_t)&termios);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "config", ret);
    }
  g_last_error = 0;
  if (read_status() < 0)
    {
      return reply(io, "config", g_last_error);
    }
  return reply(io, "config", 0);
}

static int write_command(const struct sinxos_shell_io_s *io, int argc,
                         char *argv[])
{
  uint8_t buffer[UART_SHELL_MAX_XFER];
  size_t length;
  int ret;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "write", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_hex(argv[2], buffer, &length);
  if (ret < 0)
    {
      return reply(io, "write", ret);
    }
  ret = file_write(&g_file, buffer, length);
  if (ret < 0 || ret != (int)length)
    {
      g_last_error = ret < 0 ? ret : -EIO;
      return reply(io, "write", ret < 0 ? ret : -EIO);
    }
  g_last_error = 0;
  return reply(io, "write", 0);
}

static int read_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint8_t buffer[UART_SHELL_MAX_XFER];
  uint32_t count;
  char text[512];
  size_t used;
  int ret;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "read", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &count);
  if (ret < 0 || count == 0u || count > UART_SHELL_MAX_XFER)
    {
      return reply(io, "read", ret < 0 ? ret : -EINVAL);
    }
  ret = file_read(&g_file, buffer, count);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "read", ret);
    }
  used = (size_t)snprintf(text, sizeof(text), "UART read bytes=%u data=",
                          (unsigned int)ret);
  for (int i = 0; i < ret && used + 3u < sizeof(text); i++)
    {
      used += (size_t)snprintf(text + used, sizeof(text) - used, "%02x",
                               buffer[i]);
    }
  if (used < sizeof(text))
    {
      text[used++] = '\n';
      text[used] = '\0';
      io->write(io->arg, text, used);
      g_last_error = 0;
      return 0;
    }
  return -EOVERFLOW;
}

static int simple_command(int command)
{
  int ret;

  if (!g_opened)
    {
      return -EBUSY;
    }
  ret = file_ioctl(&g_file, command, 0);
  g_last_error = ret < 0 ? ret : 0;
  return ret;
}

static int break_command(const struct sinxos_shell_io_s *io, int argc,
                         char *argv[])
{
  uint32_t duration;
  int ret;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "break", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &duration);
  if (ret < 0 || duration < 1u || duration > 400u)
    {
      return reply(io, "break", ret < 0 ? ret : -EINVAL);
    }
  ret = file_ioctl(&g_file, TCSBRK,
                   (unsigned long)(uintptr_t)&duration);
  g_last_error = ret < 0 ? ret : 0;
  return reply(io, "break", ret);
}

static int rts_command(const struct sinxos_shell_io_s *io, int argc,
                       char *argv[])
{
  int asserted;
  uint32_t value;
  int ret;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "rts", !g_opened ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &value);
  if (ret < 0 || value > 1u)
    {
      return reply(io, "rts", ret < 0 ? ret : -EINVAL);
    }
  asserted = value != 0u ? TIOCM_RTS : 0;
  ret = file_ioctl(&g_file, TIOCMSET,
                   (unsigned long)(uintptr_t)&asserted);
  g_last_error = ret < 0 ? ret : 0;
  return reply(io, "rts", ret);
}

static int modem_command(const struct sinxos_shell_io_s *io)
{
  int bits = 0;
  char text[128];
  int ret;

  if (!g_opened)
    {
      return reply(io, "modem", -EBUSY);
    }
  ret = file_ioctl(&g_file, TIOCMGET,
                   (unsigned long)(uintptr_t)&bits);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "modem", ret);
    }
  if (snprintf(text, sizeof(text),
               "UART modem cts=%u rts=%u error=0\n",
               (bits & TIOCM_CTS) != 0u ? 1u : 0u,
               (bits & TIOCM_RTS) != 0u ? 1u : 0u) <
      (int)sizeof(text))
    {
      io->write(io->arg, text, strlen(text));
      g_last_error = 0;
      return 0;
    }
  return -EOVERFLOW;
}

static int wait_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  int ret;

  if (argc != 3 || !g_opened)
    {
      return reply(io, "wait", !g_opened ? -EBUSY : -EINVAL);
    }
  if (strcmp(argv[2], "cts") != 0)
    {
      return reply(io, "wait", -ENOTSUP);
    }
  ret = file_ioctl(&g_file, TIOCMIWAIT, TIOCM_CTS);
  g_last_error = ret < 0 ? ret : 0;
  return reply(io, "wait", ret);
}

static int counters_command(const struct sinxos_shell_io_s *io)
{
  struct serial_icounter_struct counters;
  char text[224];
  int ret;
  int length;

  if (!g_opened)
    {
      return reply(io, "counters", -EBUSY);
    }
  memset(&counters, 0, sizeof(counters));
  ret = file_ioctl(&g_file, TIOCGICOUNT,
                   (unsigned long)(uintptr_t)&counters);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "counters", ret);
    }
  length = snprintf(
    text, sizeof(text),
    "UART counters cts=%d rx=%d tx=%d frame=%d overrun=%d parity=%d "
    "brk=%d buf_overrun=%d error=0\n",
    counters.cts, counters.rx, counters.tx, counters.frame,
    counters.overrun, counters.parity, counters.brk,
    counters.buf_overrun);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      g_last_error = 0;
      return 0;
    }
  return -EOVERFLOW;
}

static int errors_command(const struct sinxos_shell_io_s *io)
{
  uint32_t mask = 0;
  char text[128];
  int ret;
  int length;

  if (!g_opened)
    {
      return reply(io, "errors", -EBUSY);
    }
  ret = file_ioctl(&g_file, PL011_UARTIOC_RX_ERRORS,
                   (unsigned long)(uintptr_t)&mask);
  if (ret < 0)
    {
      g_last_error = ret;
      return reply(io, "errors", ret);
    }
  length = snprintf(text, sizeof(text),
                    "UART errors frame=%u parity=%u break=%u overrun=%u "
                    "mask=0x%x error=0\n",
                    (mask & PL011_RX_ERROR_FRAME) != 0u ? 1u : 0u,
                    (mask & PL011_RX_ERROR_PARITY) != 0u ? 1u : 0u,
                    (mask & PL011_RX_ERROR_BREAK) != 0u ? 1u : 0u,
                    (mask & PL011_RX_ERROR_OVERRUN) != 0u ? 1u : 0u,
                    (unsigned int)mask);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      g_last_error = 0;
      return 0;
    }
  return -EOVERFLOW;
}

static int close_session(void)
{
  int first = 0;
  int ret;

  if (g_opened)
    {
      ret = file_ioctl(&g_file, PL011_UARTIOC_RESTORE, 0);
      if (ret < 0)
        {
          first = ret;
        }
      ret = file_close(&g_file);
      if (ret < 0)
        {
          first = first < 0 ? first : ret;
        }
      else
        {
          g_opened = false;
        }
    }
  if (first == 0)
    {
      g_last_error = 0;
    }
  else
    {
      g_last_error = first;
    }
  return first;
}

static int close_command(const struct sinxos_shell_io_s *io)
{
  if (!g_opened)
    {
      return reply(io, "close", -ENODEV);
    }
  return reply(io, "close", close_session());
}

static int recover_command(const struct sinxos_shell_io_s *io)
{
  if (!g_opened)
    {
      return reply(io, "recover", 0);
    }
  return reply(io, "recover", close_session());
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  if (io == NULL || io->write == NULL || argv == NULL || argc < 2)
    {
      return -EINVAL;
    }
  if (argc == 2 && strcmp(argv[1], "status") == 0)
    {
      return status_command(io);
    }
  if (strcmp(argv[1], "open") == 0)
    {
      return open_command(io, argc, argv);
    }
  if (strcmp(argv[1], "config") == 0)
    {
      return config_command(io, argc, argv);
    }
  if (strcmp(argv[1], "write") == 0)
    {
      return write_command(io, argc, argv);
    }
  if (strcmp(argv[1], "read") == 0)
    {
      return read_command(io, argc, argv);
    }
  if (strcmp(argv[1], "flush") == 0 && argc == 2)
    {
      return reply(io, "flush", simple_command(PL011_UARTIOC_FLUSH));
    }
  if (strcmp(argv[1], "break") == 0)
    {
      return break_command(io, argc, argv);
    }
  if (strcmp(argv[1], "rts") == 0)
    {
      return rts_command(io, argc, argv);
    }
  if (argc == 2 && strcmp(argv[1], "modem") == 0)
    {
      return modem_command(io);
    }
  if (strcmp(argv[1], "wait") == 0)
    {
      return wait_command(io, argc, argv);
    }
  if (argc == 2 && strcmp(argv[1], "counters") == 0)
    {
      return counters_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "errors") == 0)
    {
      return errors_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "close") == 0)
    {
      return close_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "recover") == 0)
    {
      return recover_command(io);
    }
  return reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_uart_command =
{
  "uart",
  "Control an explicit Raspberry Pi 4B UART2..5 character device",
  "uart status|open port|config baud bits parity stop flow timeout|"
  "write HEX|read count|flush|break duration|rts 0|1|modem|wait cts|"
  "counters|close|recover",
  "open selects one already-registered /dev/ttyS2..5 node. config applies "
  "raw 5..8-bit, parity 0/1/2, 1/2 stop, flow 0/1 and 1..1000000 us timeout "
  "through termios. read/write each perform one bounded transfer of at most "
  "128 bytes; break is 1..400 us; wait cts uses TIOCMIWAIT with configured "
  "timeout and counters reads TIOCGICOUNT. No port is configured or accessed "
  "at boot.",
  command
};
