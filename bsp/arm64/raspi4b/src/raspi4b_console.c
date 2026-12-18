/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_console.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#if defined(CONFIG_RASPI4B_QEMU_UART_IRQ_RX) || defined(CONFIG_RASPI4B_UART_IRQ_RX)
#  define RASPI4B_CONSOLE_IRQ_RX 1
#endif
#ifdef CONFIG_RASPI4B_UART_IRQ_RX
#  include "drivers/serial/pl011_rx.h"
#endif

#include <arch/chip/chip.h>

#include "sinxos/errno.h"
#include "sinxos/arch/arch.h"
#include "sinxos/fs/fs.h"
#include "sinxos/stdint.h"
#include "sinxos/stdio.h"
#ifdef RASPI4B_CONSOLE_IRQ_RX
#  include "sinxos/arch/irq.h"
#  include "sinxos/libs/semaphore.h"
#endif
#if defined(CONFIG_DEVICE_TREE) && defined(CONFIG_LIBC_FDT)
#  include "sinxos/libs/dtb.h"
#  include "sinxos/libs/fdt.h"
#endif

#include "raspi4b_console.h"

#if defined(CONFIG_RASPI4B_QEMU_UART_IRQ_RX) && \
    (!defined(CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP) || \
     !defined(CONFIG_DEVICE_TREE) || !defined(CONFIG_LIBC_FDT) || \
     defined(CONFIG_SMP) || defined(CONFIG_SUPPRESS_INTERRUPTS) || \
     defined(CONFIG_DEV_CONSOLE) || defined(CONFIG_STANDARD_SERIAL) || \
     CONFIG_UART1_BASE != 0xfe201000)
#  error "QEMU UART IRQ receive requires exclusive UART and single-core QEMU"
#endif

#if defined(CONFIG_RASPI4B_UART_IRQ_RX) && \
    (defined(CONFIG_RASPI4B_QEMU_UNVERIFIED_HEAP) || \
     !defined(CONFIG_DEVICE_TREE) || !defined(CONFIG_LIBC_FDT) || \
     !defined(CONFIG_PL011_RX) || defined(CONFIG_RASPI4B_QEMU_UART_IRQ_RX) || \
     defined(CONFIG_SMP) || defined(CONFIG_SUPPRESS_INTERRUPTS) || \
     defined(CONFIG_DEV_CONSOLE) || defined(CONFIG_STANDARD_SERIAL) || \
     CONFIG_UART1_BASE != 0xfe201000)
#  error "Hardware UART IRQ receive requires exclusive single-core PL011 and DTB"
#endif

#define PL011_DATA       0
#define PL011_FLAG       6
#define PL011_FLAG_RXFE  (1u << 4)
#define PL011_FLAG_TXFF  (1u << 5)
#ifdef RASPI4B_CONSOLE_IRQ_RX
#  define PL011_IMSC      14
#  define PL011_ICR       17
#  define PL011_RX_IRQ    (1u << 4)
#  define PL011_RT_IRQ    (1u << 6)
#  define PL011_RX_IRQS   (PL011_RX_IRQ | PL011_RT_IRQ)
#  define PL011_DATA_ERR  (0xfu << 8)
#  define PL011_MIN_SIZE  ((PL011_ICR + 1) * sizeof(unsigned int))
#  define RASPI4B_PL011_IRQ 153
#  define RASPI4B_RX_SIZE 256
#else
#  define PL011_MIN_SIZE ((PL011_FLAG + 1) * sizeof(unsigned int))
#endif
#define RASPI4B_PL011_NODE "/soc/serial@7e201000"

static volatile unsigned int *g_uart =
  (volatile unsigned int *)CONFIG_UART1_BASE;

#ifdef RASPI4B_CONSOLE_IRQ_RX
/* A single semaphore token represents a nonempty receive buffer. */

static sem_t g_rx_ready;
#endif
#ifdef CONFIG_RASPI4B_UART_IRQ_RX
static struct pl011_rx_s g_pl011_rx;
#endif
#ifdef CONFIG_RASPI4B_QEMU_UART_IRQ_RX
static volatile unsigned char g_rx_buffer[RASPI4B_RX_SIZE];
static volatile unsigned int g_rx_head;
static volatile unsigned int g_rx_tail;
static volatile int g_rx_error;
#endif

static void raspi4b_uart_putc(volatile unsigned int *uart, char ch)
{
  while ((uart[PL011_FLAG] & PL011_FLAG_TXFF) != 0)
    {
    }

  uart[PL011_DATA] = (unsigned int)(unsigned char)ch;
}

#if !defined(CONFIG_DEV_CONSOLE) && !defined(CONFIG_STANDARD_SERIAL)
void up_putc(int ch)
{
  if (ch == '\n')
    {
      raspi4b_uart_putc(g_uart, '\r');
    }

  raspi4b_uart_putc(g_uart, (char)ch);
}
#endif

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

  ret = dtb_node_available_recursive(fdt, node);
  if (ret <= 0)
    {
      raspi4b_early_message(ret == 0 ? "console: DTB node disabled\r\n" :
                                      "console: invalid DTB status or parent\r\n");
      return ret == 0 ? -ENODEV : -EINVAL;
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

#ifdef RASPI4B_CONSOLE_IRQ_RX
  {
    unsigned int irq;
    unsigned int flags;

    ret = dtb_gicv2_interrupt(fdt, node, 0, &irq, &flags);
    if (address != CONFIG_UART1_BASE || ret < 0 ||
        irq != RASPI4B_PL011_IRQ || flags != 4)
      {
        raspi4b_early_message("console: invalid PL011 interrupt in DTB\r\n");
        return -EINVAL;
      }
  }
#endif

  *base = (uintptr_t)address;
  return 0;
}
#endif

#ifdef CONFIG_RASPI4B_QEMU_UART_IRQ_RX
static int raspi4b_uart_rx_interrupt(int irq, void *context, void *arg)
{
  (void)irq;
  (void)context;
  (void)arg;

  /* RX is level-triggered and clears when the FIFO is drained. */

  g_uart[PL011_ICR] = PL011_RT_IRQ;
  while ((g_uart[PL011_FLAG] & PL011_FLAG_RXFE) == 0)
    {
      unsigned int value = g_uart[PL011_DATA];
      unsigned int next = (g_rx_head + 1) % RASPI4B_RX_SIZE;
      int was_empty = g_rx_head == g_rx_tail;
      int ret;

      if ((value & PL011_DATA_ERR) != 0 && g_rx_error == 0)
        {
          g_rx_error = -EIO;
        }

      if (next == g_rx_tail)
        {
          if (g_rx_error == 0)
            {
              g_rx_error = -EOVERFLOW;
            }

          continue;
        }

      g_rx_buffer[g_rx_head] = (unsigned char)value;
      g_rx_head = next;
      if (was_empty)
        {
          ret = nxsem_post(&g_rx_ready);
          if (ret < 0)
            {
              g_rx_error = ret;
              raspi4b_early_message("console: UART receive notification failed\r\n");
            }
        }
    }

  return 0;
}

#endif

#ifdef CONFIG_RASPI4B_UART_IRQ_RX
static int raspi4b_uart_rx_notify(void *arg)
{
  (void)arg;
  return nxsem_post(&g_rx_ready);
}

static int raspi4b_uart_rx_interrupt(int irq, void *context, void *arg)
{
  (void)irq;
  (void)context;
  (void)arg;
  (void)pl011_rx_interrupt(&g_pl011_rx);
  return 0;
}
#endif

#ifdef RASPI4B_CONSOLE_IRQ_RX
static void raspi4b_uart_rx_cleanup(void)
{
  int ret = irq_detach(RASPI4B_PL011_IRQ);

  if (ret < 0)
    {
      raspi4b_console_error("detach UART interrupt", ret);
    }

  ret = nxsem_destroy(&g_rx_ready);
  if (ret < 0)
    {
      raspi4b_console_error("destroy UART semaphore", ret);
    }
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

#ifdef CONFIG_RASPI4B_UART_IRQ_RX
  {
    irqstate_t flags;
    int ret = nxsem_wait(&g_rx_ready);

    if (ret < 0)
      {
        return ret;
      }

    flags = enter_critical_section();
    ret = pl011_rx_pop(&g_pl011_rx, (unsigned char *)buffer);
    if (pl011_rx_ready(&g_pl011_rx))
      {
        int posted = nxsem_post(&g_rx_ready);
        if (posted < 0)
          {
            ret = posted;
          }
      }

    leave_critical_section(flags);
    return ret;
  }
#elif defined(CONFIG_RASPI4B_QEMU_UART_IRQ_RX)
  {
    irqstate_t flags;
    int ret = nxsem_wait(&g_rx_ready);

    if (ret < 0)
      {
        return ret;
      }

    flags = enter_critical_section();
    if (g_rx_tail == g_rx_head)
      {
        leave_critical_section(flags);
        return -EIO;
      }

    buffer[0] = (char)g_rx_buffer[g_rx_tail];
    g_rx_tail = (g_rx_tail + 1) % RASPI4B_RX_SIZE;
    ret = g_rx_error;
    g_rx_error = 0;
    if (g_rx_tail != g_rx_head)
      {
        int post_ret = nxsem_post(&g_rx_ready);
        if (post_ret < 0)
          {
            ret = post_ret;
            raspi4b_early_message("console: UART receive notification failed\r\n");
          }
      }

    leave_critical_section(flags);
    return ret < 0 ? ret : 1;
  }
#else
  while ((g_uart[PL011_FLAG] & PL011_FLAG_RXFE) != 0)
    {
    }

  buffer[0] = (char)(g_uart[PL011_DATA] & 0xffu);
  return 1;
#endif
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
#ifdef CONFIG_RASPI4B_UART_IRQ_RX
      return -ENODEV;
#else
      raspi4b_early_message("console: no registered DTB; using configured UART\r\n");
#endif
    }
#else
  raspi4b_early_message("console: DTB discovery disabled; using configured UART\r\n");
#endif

#ifdef RASPI4B_CONSOLE_IRQ_RX
#  ifdef CONFIG_RASPI4B_QEMU_UART_IRQ_RX
  g_uart[PL011_IMSC] = 0;
  g_uart[PL011_ICR] = PL011_RT_IRQ;
#  endif
  ret = nxsem_init(&g_rx_ready, 0, 0);
  if (ret < 0)
    {
      return ret;
    }

#  ifdef CONFIG_PRIORITY_INHERITANCE
  ret = nxsem_set_protocol(&g_rx_ready, SEM_PRIO_NONE);
  if (ret < 0)
    {
      int destroy_ret = nxsem_destroy(&g_rx_ready);
      if (destroy_ret < 0)
        {
          raspi4b_console_error("destroy UART semaphore", destroy_ret);
        }

      return ret;
    }
#  endif
#  ifdef CONFIG_RASPI4B_UART_IRQ_RX
  ret = pl011_rx_prepare(&g_pl011_rx, (uintptr_t)g_uart,
                          raspi4b_uart_rx_notify, NULL);
  if (ret < 0)
    {
      (void)nxsem_destroy(&g_rx_ready);
      return ret;
    }
#  endif
  ret = irq_attach(RASPI4B_PL011_IRQ, raspi4b_uart_rx_interrupt, NULL);
  if (ret < 0)
    {
      int destroy_ret = nxsem_destroy(&g_rx_ready);
      if (destroy_ret < 0)
        {
          raspi4b_console_error("destroy UART semaphore", destroy_ret);
        }

      return ret;
    }
#endif
  ret = register_driver("/dev/console", &g_console_ops, 0666, NULL);
#ifdef RASPI4B_CONSOLE_IRQ_RX
  if (ret < 0)
    {
      raspi4b_uart_rx_cleanup();
      return ret;
    }

  up_enable_irq(RASPI4B_PL011_IRQ);
#  ifdef CONFIG_RASPI4B_UART_IRQ_RX
  ret = pl011_rx_enable(&g_pl011_rx);
  if (ret < 0)
    {
      up_disable_irq(RASPI4B_PL011_IRQ);
    }
#  else
  g_uart[PL011_IMSC] = PL011_RX_IRQS;
#  endif
#endif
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

#ifdef CONFIG_RASPI4B_UART_IRQ_RX
unsigned int raspi4b_console_rx_interrupts(void)
{
  return g_pl011_rx.interrupts;
}
#endif
