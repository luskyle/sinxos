/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/fs/fs.h"
#include "sinxos/fcntl.h"
#include "sinxos/libs/ioexpander/gpio.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "raspi4b_gpio_node.h"
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
#  include "raspi4b_gpio_irq.h"
#endif
#include "raspi4b_gpio_shell.h"

#define GPIO_SIGNAL_MAX 63u

static struct raspi4b_gpio_node_s g_node;
static struct file g_file;
static bool g_file_open;
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
static struct raspi4b_gpio_irq_s g_irq;
static bool g_irq_active;
#endif

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int reply(const struct sinxos_shell_io_s *io, const char *action,
                 int ret)
{
  char text[96];
  const char *label = action != NULL && strlen(action) <= 24u ?
                      action : "invalid";
  ret = normal(ret);
  int length = snprintf(text, sizeof(text), "GPIO %s error=%d\n",
                        label, ret);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret;
}

static int parse_u32(const char *text, uint32_t *value)
{
  uint32_t result = 0;
  if (text == NULL || *text == '\0' || value == NULL)
    {
      return -EINVAL;
    }
  for (const char *p = text; *p != '\0'; p++)
    {
      if (*p < '0' || *p > '9')
        {
          return -EINVAL;
        }
      uint32_t digit = (uint32_t)(*p - '0');
      if (result > (UINT32_MAX - digit) / 10u)
        {
          return -ERANGE;
        }
      result = result * 10u + digit;
    }
  *value = result;
  return 0;
}

static const char *type_name(enum gpio_pintype_e type)
{
  switch (type)
    {
      case GPIO_INPUT_PIN: return "float";
      case GPIO_INPUT_PIN_PULLUP: return "up";
      case GPIO_INPUT_PIN_PULLDOWN: return "down";
      case GPIO_OUTPUT_PIN: return "output";
      case GPIO_INTERRUPT_RISING_PIN: return "rising";
      case GPIO_INTERRUPT_FALLING_PIN: return "falling";
      case GPIO_INTERRUPT_BOTH_PIN: return "both";
      default: return "unsupported";
    }
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  bool irq_active = false;
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  irq_active = g_irq_active;
#endif
  if (g_node.identity == NULL)
    {
      char text[64];
      int length = snprintf(text, sizeof(text),
                            "GPIO session=0 irq=%u error=0\n",
                            irq_active ? 1u : 0u);
      if (length > 0 && (size_t)length < sizeof(text))
        {
          io->write(io->arg, text, (size_t)length);
        }
      return 0;
    }
  struct raspi4b_gpio_node_status_s status;
  int ret = normal(raspi4b_gpio_node_status(&g_node, &status));
  if (ret < 0)
    {
      return reply(io, "status", ret);
    }
  char text[192];
  int length = snprintf(
    text, sizeof(text),
    "GPIO pin=%u type=%s ready=%u registered=%u acquired=%u output=%u fault=%u irq=%u error=0\n",
    status.pin, type_name(status.type), status.ready ? 1u : 0u,
    status.registered ? 1u : 0u, status.acquired ? 1u : 0u,
    status.output_value ? 1u : 0u, status.fault ? 1u : 0u,
    irq_active ? 1u : 0u);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      return 0;
    }
  return length < 0 ? -EIO : -EOVERFLOW;
}

static int open_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint32_t pin;
  bool output_value = false;
  bool interrupt = false;
  enum gpio_pintype_e type;
  if (argc < 4 || argc > 5)
    {
      return reply(io, "usage", -EINVAL);
    }
  int ret = parse_u32(argv[2], &pin);
  if (ret < 0)
    {
      return reply(io, "usage", ret);
    }
  if (strcmp(argv[3], "float") == 0) type = GPIO_INPUT_PIN;
  else if (strcmp(argv[3], "up") == 0) type = GPIO_INPUT_PIN_PULLUP;
  else if (strcmp(argv[3], "down") == 0) type = GPIO_INPUT_PIN_PULLDOWN;
  else if (strcmp(argv[3], "output-low") == 0)
    { type = GPIO_OUTPUT_PIN; output_value = false; }
  else if (strcmp(argv[3], "output-high") == 0)
    { type = GPIO_OUTPUT_PIN; output_value = true; }
  else if (strcmp(argv[3], "rising") == 0)
    { type = GPIO_INTERRUPT_RISING_PIN; interrupt = true; }
  else if (strcmp(argv[3], "falling") == 0)
    { type = GPIO_INTERRUPT_FALLING_PIN; interrupt = true; }
  else if (strcmp(argv[3], "both") == 0)
    { type = GPIO_INTERRUPT_BOTH_PIN; interrupt = true; }
  else return reply(io, "usage", -EINVAL);

  if (pin < 2u || pin > 27u)
    {
      return reply(io, "usage", -EINVAL);
    }
  bool latch_known = false;
  bool latch_value = false;
  if (argc == 5)
    {
      if (strcmp(argv[4], "latch-low") == 0) latch_value = false;
      else if (strcmp(argv[4], "latch-high") == 0) latch_value = true;
      else return reply(io, "usage", -EINVAL);
      latch_known = true;
    }
  if (type == GPIO_OUTPUT_PIN && !latch_known)
    {
      return reply(io, "usage", -EINVAL);
    }
  bool active = g_node.identity != NULL;
  active |= g_file_open;
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  active |= g_irq_active;
#endif
  if (active)
    {
      return reply(io, "open", -EBUSY);
    }

  if (interrupt)
    {
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
      ret = normal(raspi4b_gpio_irq_initialize_board(&g_irq));
      if (ret == 0)
        {
          g_irq_active = true;
          ret = normal(raspi4b_gpio_node_initialize_irq(
                         &g_node, &g_irq, (unsigned int)pin, type,
                         false, latch_known, latch_value));
          if (ret < 0 && g_node.identity == NULL)
            {
              int cleanup = normal(raspi4b_gpio_irq_close(&g_irq));
              if (cleanup == 0)
                {
                  g_irq_active = false;
                }
              else
                {
                  ret = -EUCLEAN;
                }
            }
        }
#else
      ret = -ENOTSUP;
#endif
    }
  else
    {
      ret = normal(raspi4b_gpio_node_initialize(
                     &g_node, (unsigned int)pin, type, output_value,
                     latch_known, latch_value));
    }
  if (ret == 0)
    {
      char path[16];
      int length = snprintf(path, sizeof(path), "/dev/gpio%u",
                            (unsigned int)pin);
      if (length <= 0 || (size_t)length >= sizeof(path))
        {
          ret = -EOVERFLOW;
        }
      else
        {
          ret = normal(file_open(&g_file, path,
                                 type == GPIO_OUTPUT_PIN ? O_RDWR : O_RDONLY));
          if (ret == 0)
            {
              g_file_open = true;
            }
          else
            {
              int cleanup = normal(raspi4b_gpio_node_close(&g_node));
              if (cleanup < 0)
                {
                  ret = -EUCLEAN;
                }
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
              if (g_irq_active)
                {
                  cleanup = normal(raspi4b_gpio_irq_close(&g_irq));
                  if (cleanup < 0)
                    {
                      ret = -EUCLEAN;
                    }
                  else
                    {
                      g_irq_active = false;
                    }
                }
#endif
            }
        }
    }
  return reply(io, "open", ret);
}

static int close_command(const struct sinxos_shell_io_s *io)
{
  bool node_active = g_node.identity != NULL;
  bool irq_active = false;
  int ret;
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  irq_active = g_irq_active;
#endif
  if (!node_active && !irq_active && !g_file_open)
    {
      return reply(io, "close", -ENODEV);
    }
  if (g_file_open)
    {
      ret = normal(file_close(&g_file));
      if (ret < 0)
        {
          return reply(io, "close", ret);
        }
      g_file_open = false;
    }
  if (node_active)
    {
      ret = normal(raspi4b_gpio_node_close(&g_node));
      if (ret < 0)
        {
          return reply(io, "close", ret);
        }
    }
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  if (g_irq_active)
    {
      ret = normal(raspi4b_gpio_irq_close(&g_irq));
      if (ret < 0)
        {
          return reply(io, "close", ret);
        }
      g_irq_active = false;
    }
#endif
  return reply(io, "close", 0);
}

static int recover_command(const struct sinxos_shell_io_s *io)
{
  bool node_active = g_node.identity != NULL;
  bool irq_active = false;
  int ret;
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  irq_active = g_irq_active;
#endif
  if (!node_active && !irq_active && !g_file_open)
    {
      return reply(io, "recover", -ENODEV);
    }
  if (g_file_open)
    {
      ret = normal(file_close(&g_file));
      if (ret < 0)
        {
          return reply(io, "recover", ret);
        }
      g_file_open = false;
    }
  if (node_active)
    {
      ret = normal(raspi4b_gpio_node_recover_close(&g_node));
      if (ret < 0)
        {
          return reply(io, "recover", ret);
        }
    }
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  if (g_irq_active)
    {
      ret = normal(raspi4b_gpio_irq_recover_close(&g_irq));
      if (ret < 0)
        {
          return reply(io, "recover", ret);
        }
      g_irq_active = false;
    }
#endif
  return reply(io, "recover", 0);
}

static int read_command(const struct sinxos_shell_io_s *io)
{
  bool value = false;
  char text[64];
  int ret;
  int length;

  if (!g_file_open)
    {
      return reply(io, "read", -EBUSY);
    }
  ret = normal(file_ioctl(&g_file, GPIOC_READ,
                         (unsigned long)(uintptr_t)&value));
  if (ret < 0)
    {
      return reply(io, "read", ret);
    }
  length = snprintf(text, sizeof(text), "GPIO read value=%u error=0\n",
                    value ? 1u : 0u);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      return 0;
    }
  return -EOVERFLOW;
}

static int write_command(const struct sinxos_shell_io_s *io, int argc,
                         char *argv[])
{
  uint32_t value;
  int ret;

  if (argc != 3 || !g_file_open)
    {
      return reply(io, "write", !g_file_open ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &value);
  if (ret < 0 || value > 1u)
    {
      return reply(io, "write", ret < 0 ? ret : -EINVAL);
    }
  ret = normal(file_ioctl(&g_file, GPIOC_WRITE, value));
  return reply(io, "write", ret);
}

static int signal_command(const struct sinxos_shell_io_s *io, int argc,
                          char *argv[])
{
  uint32_t signal;
  int ret;

  if (argc != 3 || !g_file_open)
    {
      return reply(io, "signal", !g_file_open ? -EBUSY : -EINVAL);
    }
  ret = parse_u32(argv[2], &signal);
  if (ret < 0 || signal == 0u || signal > GPIO_SIGNAL_MAX)
    {
      return reply(io, "signal", ret < 0 ? ret : -EINVAL);
    }
  ret = normal(file_ioctl(&g_file, GPIOC_REGISTER, signal));
  return reply(io, "signal", ret);
}

static int unsignal_command(const struct sinxos_shell_io_s *io, int argc)
{
  int ret;

  if (argc != 2 || !g_file_open)
    {
      return reply(io, "unsignal", !g_file_open ? -EBUSY : -EINVAL);
    }
  ret = normal(file_ioctl(&g_file, GPIOC_UNREGISTER, 0));
  return reply(io, "unsignal", ret);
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
  if (argc == 2 && strcmp(argv[1], "close") == 0)
    {
      return close_command(io);
    }
  if (argc == 2 && strcmp(argv[1], "recover") == 0)
    {
      return recover_command(io);
    }
  if (strcmp(argv[1], "open") == 0)
    {
      return open_command(io, argc, argv);
    }
  if (argc == 2 && strcmp(argv[1], "read") == 0)
    {
      return read_command(io);
    }
  if (strcmp(argv[1], "write") == 0)
    {
      return write_command(io, argc, argv);
    }
  if (strcmp(argv[1], "signal") == 0)
    {
      return signal_command(io, argc, argv);
    }
  if (strcmp(argv[1], "unsignal") == 0)
    {
      return unsignal_command(io, argc);
    }
  return reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_gpio_command =
{
  "gpio",
  "Explicit Raspberry Pi 4B GPIO pin and edge IRQ session",
  "gpio status|close|recover|open PIN float|up|down|output-low|output-high|rising|falling|both [latch-low|latch-high]|read|write 0|1|signal SIG|unsignal",
  "Select one GPIO2..27 explicitly. Output modes require an original hidden-latch assertion. After open, read uses GPIOC_READ, write 0|1 uses GPIOC_WRITE, and signal/unsignal use GPIOC_REGISTER/GPIOC_UNREGISTER through /dev/gpioN; edge modes require the compiled IRQ route. close restores the pin and recover retries after failure. No pin is selected at boot.",
  command
};
