/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "bsp/arm64/raspi4b/src/raspi4b_gpio_node.h"
#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
#  include "bsp/arm64/raspi4b/src/raspi4b_gpio_irq.h"
#endif
#include "bsp/arm64/raspi4b/src/raspi4b_gpio_shell.h"

static struct
{
  bool irq_active;
  int irq_init_error;
  int irq_close_error;
  int irq_recover_error;
  int node_init_error;
  bool node_init_retain;
  bool node_uses_irq;
  int node_close_error;
  int node_recover_error;
  int status_error;
  unsigned int irq_init_calls;
  unsigned int irq_close_calls;
  unsigned int irq_recover_calls;
  unsigned int node_init_calls;
  unsigned int node_close_calls;
  unsigned int node_recover_calls;
  unsigned int status_calls;
  unsigned int last_pin;
  enum gpio_pintype_e last_type;
  bool last_output_value;
  bool last_latch_known;
  bool last_latch_value;
  struct raspi4b_gpio_node_status_s status;
} g_model;

static char g_output[512];
static size_t g_output_length;
static bool g_file_open;
static bool g_ioctl_value = false;
static int g_file_open_error;
static int g_file_close_error;
static int g_gpio_read_error;
static int g_gpio_write_error;
static int g_signal_error;
static int g_unsignal_error;
static enum gpio_pintype_e g_file_pin_type;
static unsigned int g_file_opens, g_file_closes, g_gpio_reads, g_gpio_writes;
static unsigned int g_signal_calls, g_unsignal_calls;

static void write_output(void *argument, const char *data, size_t length)
{
  assert(argument == g_output);
  assert(g_output_length + length < sizeof(g_output));
  memcpy(g_output + g_output_length, data, length);
  g_output_length += length;
  g_output[g_output_length] = '\0';
}

int file_open(struct file *file, const char *path, int flags, ...)
{
  assert(file != NULL);
  assert(!strncmp(path, "/dev/gpio", 9u));
  assert(flags == O_RDONLY || flags == O_RDWR);
  g_file_opens++;
  if (g_file_open_error < 0)
    {
      return g_file_open_error;
    }
  g_file_open = true;
  file->opened = true;
  g_file_pin_type = g_model.last_type;
  return 0;
}

int file_close(struct file *file)
{
  assert(file != NULL && file->opened);
  g_file_closes++;
  if (g_file_close_error < 0)
    {
      return g_file_close_error;
    }
  g_file_open = false;
  file->opened = false;
  return 0;
}

int file_ioctl(struct file *file, int command, unsigned long argument)
{
  assert(file != NULL && file->opened);
  if (command == GPIOC_READ)
    {
      assert(argument != 0u);
      g_gpio_reads++;
      if (g_gpio_read_error < 0)
        {
          return g_gpio_read_error;
        }
      *(bool *)(uintptr_t)argument = g_ioctl_value;
      return 0;
    }
  if (command == GPIOC_WRITE)
    {
      assert(argument <= 1u);
      if (g_file_pin_type != GPIO_OUTPUT_PIN)
        {
          return -EPERM;
        }
      g_gpio_writes++;
      if (g_gpio_write_error < 0)
        {
          return g_gpio_write_error;
        }
      g_ioctl_value = argument != 0u;
      return 0;
    }
  if (command == GPIOC_REGISTER)
    {
      assert(argument >= 1u && argument <= 63u);
      g_signal_calls++;
      return g_signal_error;
    }
  if (command == GPIOC_UNREGISTER)
    {
      assert(argument == 0u);
      g_unsignal_calls++;
      return g_unsignal_error;
    }
  return -EINVAL;
}

#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
int raspi4b_gpio_irq_initialize_board(struct raspi4b_gpio_irq_s *owner)
{
  assert(owner != NULL);
  g_model.irq_init_calls++;
  if (g_model.irq_init_error < 0)
    {
      return g_model.irq_init_error;
    }
  if (g_model.irq_active)
    {
      return -EBUSY;
    }
  owner->identity = owner;
  owner->ready = true;
  g_model.irq_active = true;
  return 0;
}

int raspi4b_gpio_irq_close(struct raspi4b_gpio_irq_s *owner)
{
  assert(owner != NULL && owner->identity == owner);
  g_model.irq_close_calls++;
  if (g_model.irq_close_error < 0)
    {
      return g_model.irq_close_error;
    }
  if (!g_model.irq_active)
    {
      return -ENODEV;
    }
  memset(owner, 0, sizeof(*owner));
  g_model.irq_active = false;
  return 0;
}

int raspi4b_gpio_irq_recover_close(struct raspi4b_gpio_irq_s *owner)
{
  assert(owner != NULL);
  g_model.irq_recover_calls++;
  if (g_model.irq_recover_error < 0)
    {
      return g_model.irq_recover_error;
    }
  if (!g_model.irq_active)
    {
      return -ENODEV;
    }
  memset(owner, 0, sizeof(*owner));
  g_model.irq_active = false;
  return 0;
}
#endif

static int common_node_initialize(struct raspi4b_gpio_node_s *node,
                                  unsigned int pin, enum gpio_pintype_e type,
                                  bool output_value, bool latch_known,
                                  bool latch_value)
{
  assert(node != NULL);
  g_model.node_init_calls++;
  g_model.last_pin = pin;
  g_model.last_type = type;
  g_model.last_output_value = output_value;
  g_model.last_latch_known = latch_known;
  g_model.last_latch_value = latch_value;
  if (g_model.node_init_error < 0)
    {
      if (g_model.node_init_retain)
        {
          memset(node, 0, sizeof(*node));
          node->identity = node;
          node->ready = true;
          node->pin = pin;
          node->gpio.gp_pintype = (uint8_t)type;
          node->fault = true;
          g_model.status = (struct raspi4b_gpio_node_status_s)
            { pin, type, g_model.node_init_error, true, false, false,
              output_value, true };
        }
      return g_model.node_init_error;
    }
  memset(node, 0, sizeof(*node));
  node->identity = node;
  node->ready = true;
  node->pin = pin;
  node->gpio.gp_pintype = (uint8_t)type;
  node->acquired = true;
  node->registered = true;
  g_model.status = (struct raspi4b_gpio_node_status_s)
    { pin, type, 0, true, true, true, output_value, false };
  return 0;
}

int raspi4b_gpio_node_initialize(
  struct raspi4b_gpio_node_s *node, unsigned int pin,
  enum gpio_pintype_e type, bool output_value,
  bool original_latch_known, bool original_latch_value)
{
  g_model.node_uses_irq = false;
  return common_node_initialize(node, pin, type, output_value,
                                original_latch_known, original_latch_value);
}

int raspi4b_gpio_node_initialize_irq(
  struct raspi4b_gpio_node_s *node, struct raspi4b_gpio_irq_s *irq,
  unsigned int pin, enum gpio_pintype_e type, bool output_value,
  bool original_latch_known, bool original_latch_value)
{
  assert(irq != NULL);
  g_model.node_uses_irq = true;
  return common_node_initialize(node, pin, type, output_value,
                                original_latch_known, original_latch_value);
}

int raspi4b_gpio_node_close(struct raspi4b_gpio_node_s *node)
{
  assert(node != NULL && node->identity == node);
  g_model.node_close_calls++;
  if (g_model.node_close_error < 0)
    {
      return g_model.node_close_error;
    }
  memset(node, 0, sizeof(*node));
  memset(&g_model.status, 0, sizeof(g_model.status));
  return 0;
}

int raspi4b_gpio_node_recover_close(struct raspi4b_gpio_node_s *node)
{
  assert(node != NULL);
  g_model.node_recover_calls++;
  if (g_model.node_recover_error < 0)
    {
      return g_model.node_recover_error;
    }
  if (node->identity != node)
    {
      return -ENODEV;
    }
  memset(node, 0, sizeof(*node));
  memset(&g_model.status, 0, sizeof(g_model.status));
  return 0;
}

int raspi4b_gpio_node_status(
  const struct raspi4b_gpio_node_s *node,
  struct raspi4b_gpio_node_status_s *status)
{
  assert(node != NULL && node->identity == node && status != NULL);
  g_model.status_calls++;
  if (g_model.status_error < 0)
    {
      return g_model.status_error;
    }
  *status = g_model.status;
  return 0;
}

static int run(char *line)
{
  char *argv[8];
  int argc = 0;
  char *cursor = line;
  while (*cursor != '\0')
    {
      while (*cursor == ' ')
        {
          cursor++;
        }
      if (*cursor == '\0')
        {
          break;
        }
      assert(argc < 8);
      argv[argc++] = cursor;
      while (*cursor != '\0' && *cursor != ' ')
        {
          cursor++;
        }
      if (*cursor == ' ')
        {
          *cursor++ = '\0';
        }
    }
  struct sinxos_shell_io_s io = { .arg = g_output, .write = write_output };
  g_output_length = 0;
  g_output[0] = '\0';
  return g_raspi4b_gpio_command.handler(&io, argc, argv);
}

int main(void)
{
  memset(&g_model, 0, sizeof(g_model));
  assert(strcmp(g_raspi4b_gpio_command.name, "gpio") == 0);
  assert(g_raspi4b_gpio_command.handler(NULL, 1, NULL) == -EINVAL);

  char line[96];
  strcpy(line, "gpio status");
  assert(run(line) == 0 &&
         strcmp(g_output, "GPIO session=0 irq=0 error=0\n") == 0);
  strcpy(line, "gpio close");
  assert(run(line) == -ENODEV &&
         strcmp(g_output, "GPIO close error=-19\n") == 0);
  strcpy(line, "gpio recover");
  assert(run(line) == -ENODEV &&
         strcmp(g_output, "GPIO recover error=-19\n") == 0);

  const char *bad[] =
    {
      "gpio open", "gpio open 17", "gpio open 1 float",
      "gpio open 28 float", "gpio open 17 bad",
      "gpio open 17 output-high", "gpio open 17 float latch-maybe",
      "gpio unknown", "gpio read extra"
    };
  for (unsigned int i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
    {
      strcpy(line, bad[i]);
      assert(run(line) == -EINVAL);
    }
  assert(g_model.node_init_calls == 0 && g_model.irq_init_calls == 0);
  strcpy(line, "gpio read");
  assert(run(line) == -EBUSY);
  strcpy(line, "gpio write 1");
  assert(run(line) == -EBUSY);

  strcpy(line, "gpio open 17 float");
  assert(run(line) == 0 && strcmp(g_output, "GPIO open error=0\n") == 0);
  assert(g_file_open && g_file_opens == 1u);
  g_ioctl_value = true;
  strcpy(line, "gpio read");
  assert(run(line) == 0 &&
         strcmp(g_output, "GPIO read value=1 error=0\n") == 0 &&
         g_gpio_reads == 1u);
  g_gpio_read_error = -EIO;
  strcpy(line, "gpio read");
  assert(run(line) == -EIO && g_gpio_reads == 2u);
  g_gpio_read_error = 0;
  strcpy(line, "gpio write 1");
  assert(run(line) == -EPERM && g_gpio_writes == 0u);
  assert(g_model.node_init_calls == 1 && g_model.last_pin == 17u &&
         g_model.last_type == GPIO_INPUT_PIN &&
         !g_model.last_output_value && !g_model.last_latch_known &&
         !g_model.last_latch_value);
  strcpy(line, "gpio status");
  assert(run(line) == 0 && strcmp(
    g_output,
    "GPIO pin=17 type=float ready=1 registered=1 acquired=1 output=0 fault=0 irq=0 error=0\n") == 0);
  strcpy(line, "gpio open 18 up");
  assert(run(line) == -EBUSY &&
         strcmp(g_output, "GPIO open error=-16\n") == 0);
  strcpy(line, "gpio close");
  assert(run(line) == 0 && strcmp(g_output, "GPIO close error=0\n") == 0);
  assert(g_model.node_close_calls == 1 && !g_file_open && g_file_closes == 1u);

  strcpy(line, "gpio open 27 up latch-high");
  assert(run(line) == 0 && g_model.last_type == GPIO_INPUT_PIN_PULLUP &&
         g_model.last_latch_known && g_model.last_latch_value);
  strcpy(line, "gpio close");
  assert(run(line) == 0);
  strcpy(line, "gpio open 2 output-high latch-low");
  assert(run(line) == 0 && g_model.last_type == GPIO_OUTPUT_PIN &&
         g_model.last_output_value && g_model.last_latch_known &&
         !g_model.last_latch_value);
  g_ioctl_value = false;
  strcpy(line, "gpio write 1");
  assert(run(line) == 0 && g_gpio_writes == 1u && g_ioctl_value);
  strcpy(line, "gpio read");
  assert(run(line) == 0 && g_gpio_reads == 3u &&
         strcmp(g_output, "GPIO read value=1 error=0\n") == 0);
  strcpy(line, "gpio write 0");
  assert(run(line) == 0 && g_gpio_writes == 2u && !g_ioctl_value);
  strcpy(line, "gpio write");
  assert(run(line) == -EINVAL);
  strcpy(line, "gpio write 2");
  assert(run(line) == -EINVAL);
  strcpy(line, "gpio write x");
  assert(run(line) == -EINVAL);
  assert(g_gpio_writes == 2u);
  g_gpio_write_error = -EIO;
  strcpy(line, "gpio write 1");
  assert(run(line) == -EIO && g_gpio_writes == 3u && !g_ioctl_value);
  g_gpio_write_error = 0;
  strcpy(line, "gpio status");
  assert(run(line) == 0 && strstr(g_output, "type=output") != NULL &&
         strstr(g_output, "output=1") != NULL);
  strcpy(line, "gpio close");
  assert(run(line) == 0);

  strcpy(line, "gpio open 3 output-low latch-high");
  assert(run(line) == 0 && !g_model.last_output_value &&
         g_model.last_latch_value);
  strcpy(line, "gpio close");
  assert(run(line) == 0);

#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  strcpy(line, "gpio open 4 rising latch-low");
  assert(run(line) == 0 && g_model.irq_init_calls == 1 &&
         g_model.node_uses_irq && g_model.irq_active &&
         g_model.last_type == GPIO_INTERRUPT_RISING_PIN);
  strcpy(line, "gpio status");
  assert(run(line) == 0 && strstr(g_output, "type=rising") != NULL &&
         strstr(g_output, "irq=1") != NULL);
  g_model.status_error = -EIO;
  strcpy(line, "gpio status");
  assert(run(line) == -EIO &&
         strcmp(g_output, "GPIO status error=-5\n") == 0);
  g_model.status_error = 0;

  g_model.node_close_error = -EIO;
  strcpy(line, "gpio close");
  assert(run(line) == -EIO && g_model.irq_active &&
         g_model.status.registered);
  g_model.node_close_error = 0;
  g_model.irq_close_error = -EIO;
  strcpy(line, "gpio close");
  assert(run(line) == -EIO && g_model.irq_active &&
         !g_model.status.registered);
  strcpy(line, "gpio status");
  assert(run(line) == 0 &&
         strcmp(g_output, "GPIO session=0 irq=1 error=0\n") == 0);
  g_model.irq_close_error = 0;
  strcpy(line, "gpio close");
  assert(run(line) == 0 && !g_model.irq_active);

  g_model.irq_init_error = -EIO;
  strcpy(line, "gpio open 5 falling");
  assert(run(line) == -EIO && !g_model.irq_active &&
         g_model.node_init_calls == 5);
  g_model.irq_init_error = 0;
  g_model.node_init_error = -EINVAL;
  strcpy(line, "gpio open 5 falling");
  assert(run(line) == -EINVAL && !g_model.irq_active &&
         g_model.node_init_calls == 6);
  g_model.irq_close_error = -EIO;
  strcpy(line, "gpio open 5 falling");
  assert(run(line) == -EUCLEAN && g_model.irq_active &&
         g_model.node_init_calls == 7);
  g_model.irq_close_error = 0;
  strcpy(line, "gpio recover");
  assert(run(line) == 0 && !g_model.irq_active &&
         g_model.irq_recover_calls == 1);
  g_model.node_init_error = -EUCLEAN;
  g_model.node_init_retain = true;
  strcpy(line, "gpio open 5 both latch-high");
  assert(run(line) == -EUCLEAN && g_model.irq_active &&
         g_model.status.pin == 5u && g_model.node_init_calls == 8);
  g_model.node_init_error = 0;
  g_model.node_init_retain = false;
  strcpy(line, "gpio recover");
  assert(run(line) == 0 && !g_model.irq_active);
  assert(g_model.node_recover_calls == 1 &&
         g_model.irq_recover_calls == 2);

  strcpy(line, "gpio open 6 falling");
  assert(run(line) == 0 && g_model.last_type == GPIO_INTERRUPT_FALLING_PIN);
  g_model.node_recover_error = -EIO;
  strcpy(line, "gpio recover");
  assert(run(line) == -EIO && g_model.irq_active &&
         g_model.status.registered);
  g_model.node_recover_error = 0;
  g_model.irq_recover_error = -EIO;
  strcpy(line, "gpio recover");
  assert(run(line) == -EIO && g_model.irq_active &&
         !g_model.status.registered);
  g_model.irq_recover_error = 0;
  strcpy(line, "gpio recover");
  assert(run(line) == 0 && !g_model.irq_active);

  strcpy(line, "gpio open 7 both");
  assert(run(line) == 0 && g_model.last_type == GPIO_INTERRUPT_BOTH_PIN);
  strcpy(line, "gpio close");
  assert(run(line) == 0 && !g_model.irq_active);
#else
  strcpy(line, "gpio open 4 rising");
  assert(run(line) == -ENOTSUP && !g_model.node_uses_irq &&
         g_model.irq_init_calls == 0);
#endif

  g_file_close_error = -EIO;
  strcpy(line, "gpio open 8 up");
  assert(run(line) == 0 && g_file_open);
  strcpy(line, "gpio close");
  assert(run(line) == -EIO && g_file_open && g_model.status.registered);
  g_file_close_error = 0;
  strcpy(line, "gpio close");
  assert(run(line) == 0 && !g_file_open);

  strcpy(line, "gpio open 9 up");
  assert(run(line) == 0 && g_file_open);
  g_model.node_recover_error = -EIO;
  strcpy(line, "gpio recover");
  assert(run(line) == -EIO && !g_file_open && g_model.status.registered);
  g_model.node_recover_error = 0;
  strcpy(line, "gpio recover");
  assert(run(line) == 0 && !g_file_open);

  g_file_open_error = -EIO;
  g_model.node_close_calls = 0u;
  strcpy(line, "gpio open 10 up");
  assert(run(line) == -EIO && !g_file_open);
  assert(g_model.node_close_calls == 1u);
  g_file_open_error = 0;

#ifdef CONFIG_RASPI4B_GPIO_NODE_IRQ
  strcpy(line, "gpio open 11 rising");
  assert(run(line) == 0 && g_file_open);
  strcpy(line, "gpio signal 0");
  assert(run(line) == -EINVAL);
  strcpy(line, "gpio signal 64");
  assert(run(line) == -EINVAL);
  strcpy(line, "gpio signal 12");
  assert(run(line) == 0 && g_signal_calls == 1u);
  g_signal_error = -EIO;
  strcpy(line, "gpio signal 13");
  assert(run(line) == -EIO && g_signal_calls == 2u);
  g_signal_error = 0;
  g_unsignal_error = -EIO;
  strcpy(line, "gpio unsignal");
  assert(run(line) == -EIO && g_unsignal_calls == 1u);
  g_unsignal_error = 0;
  strcpy(line, "gpio unsignal");
  assert(run(line) == 0 && g_unsignal_calls == 2u);
  strcpy(line, "gpio close");
  assert(run(line) == 0);
#else
  strcpy(line, "gpio open 11 rising");
  assert(run(line) == -ENOTSUP && !g_file_open);
#endif

  puts("GPIO shell command tests passed.");
  return 0;
}
