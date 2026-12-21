/****************************************************************************
 * drivers/serial/bcm2835_aux_uart.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "bcm2835_aux_uart.h"

#define IO 0x00u
#define IER 0x04u
#define LCR 0x0cu
#define MCR 0x10u
#define LSR 0x14u
#define MSR 0x18u
#define CNTL 0x20u
#define BAUD 0x28u

#define LSR_DR 0x01u
#define LSR_ERR 0x1eu
#define LSR_THRE 0x20u
#define LSR_TEMT 0x40u
#define MSR_CTS 0x10u
#define CNTL_RX 0x01u
#define CNTL_TX 0x02u
#define CNTL_RTS 0x04u
#define CNTL_CTS 0x08u
#define LCR_8N1 0x03u

static bool valid(const struct bcm2835_aux_uart_s *uart)
{
  return uart != NULL && uart->identity == uart && uart->ready;
}

static uint64_t now_us(struct bcm2835_aux_uart_s *uart)
{
  return uart->ops.now_us(uart->ops.context);
}

static int reg_read(struct bcm2835_aux_uart_s *uart, unsigned int offset,
                    uint32_t *value)
{
  int ret = uart->ops.read(uart->ops.context, offset, value);
  if (ret == 0)
    {
      uart->ops.barrier(uart->ops.context);
    }
  return ret > 0 ? -EIO : ret;
}

static int reg_write(struct bcm2835_aux_uart_s *uart, unsigned int offset,
                     uint32_t value)
{
  int ret = uart->ops.write(uart->ops.context, offset, value);
  uart->ops.barrier(uart->ops.context);
  return ret > 0 ? -EIO : ret;
}

static int write_verify(struct bcm2835_aux_uart_s *uart,
                        unsigned int offset, uint32_t value)
{
  uint32_t observed;
  int ret = reg_write(uart, offset, value);
  if (ret == 0)
    {
      ret = reg_read(uart, offset, &observed);
    }
  return ret < 0 ? ret : observed == value ? 0 : -EIO;
}

int bcm2835_aux_uart_divisor(uint32_t aux_clock_hz, uint32_t baud_hz,
                             uint32_t *divisor_reg,
                             uint32_t *actual_baud_hz)
{
  if (!aux_clock_hz || !baud_hz || !divisor_reg || !actual_baud_hz)
    {
      return -EINVAL;
    }
  uint64_t denominator = (uint64_t)baud_hz * 8u;
  uint64_t divisor = ((uint64_t)aux_clock_hz + denominator / 2u) /
                     denominator;
  if (divisor == 0 || divisor > 65536u)
    {
      return -ERANGE;
    }
  *divisor_reg = (uint32_t)divisor - 1u;
  *actual_baud_hz = (uint32_t)(aux_clock_hz / (8u * divisor));
  return 0;
}

int bcm2835_aux_uart_initialize(struct bcm2835_aux_uart_s *uart,
                                const struct bcm2835_aux_uart_ops_s *ops,
                                uint32_t aux_clock_hz)
{
  if (uart == NULL || ops == NULL || !ops->read || !ops->write ||
      !ops->barrier || !ops->now_us || !ops->relax || !aux_clock_hz)
    {
      return -EINVAL;
    }
  if (uart->identity != NULL)
    {
      return -EBUSY;
    }

  struct bcm2835_aux_uart_s result;
  memset(&result, 0, sizeof(result));
  result.ops = *ops;
  result.aux_clock_hz = aux_clock_hz;
  int ret = reg_read(&result, IER, &result.original_ier);
  if (ret == 0)
    {
      ret = reg_read(&result, MCR, &result.original_mcr);
    }
  if (ret == 0)
    {
      ret = reg_read(&result, LCR, &result.original_lcr);
    }
  if (ret == 0)
    {
      ret = reg_read(&result, CNTL, &result.original_cntl);
    }
  if (ret == 0)
    {
      ret = reg_read(&result, BAUD, &result.original_baud);
    }
  if (ret < 0)
    {
      return ret;
    }
  result.current_ier = result.original_ier;
  result.current_mcr = result.original_mcr;
  result.current_lcr = result.original_lcr;
  result.current_cntl = result.original_cntl;
  result.current_baud = result.original_baud;
  result.identity = uart;
  result.ready = true;
  *uart = result;
  return 0;
}

static int matches(struct bcm2835_aux_uart_s *uart)
{
  uint32_t value;
  int ret = reg_read(uart, IER, &value);
  if (ret == 0 && value != uart->current_ier)
    {
      return -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = reg_read(uart, MCR, &value);
    }
  if (ret == 0 && value != uart->current_mcr)
    {
      return -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = reg_read(uart, LCR, &value);
    }
  if (ret == 0 && value != uart->current_lcr)
    {
      return -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = reg_read(uart, CNTL, &value);
    }
  if (ret == 0 && value != uart->current_cntl)
    {
      return -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = reg_read(uart, BAUD, &value);
    }
  return ret == 0 && value != uart->current_baud ? -EUCLEAN : ret;
}

static int restore_original(struct bcm2835_aux_uart_s *uart)
{
  int ret = write_verify(uart, IER, 0);
  if (ret == 0)
    {
      ret = write_verify(uart, CNTL, 0);
    }
  if (ret == 0)
    {
      ret = write_verify(uart, LCR, uart->original_lcr);
    }
  if (ret == 0)
    {
      ret = write_verify(uart, BAUD, uart->original_baud);
    }
  if (ret == 0)
    {
      ret = write_verify(uart, MCR, uart->original_mcr);
    }
  if (ret == 0)
    {
      ret = write_verify(uart, IER, uart->original_ier);
    }
  if (ret == 0)
    {
      ret = write_verify(uart, CNTL, uart->original_cntl);
    }
  if (ret == 0)
    {
      uart->current_ier = uart->original_ier;
      uart->current_mcr = uart->original_mcr;
      uart->current_lcr = uart->original_lcr;
      uart->current_cntl = uart->original_cntl;
      uart->current_baud = uart->original_baud;
      uart->active = false;
      uart->fault = false;
    }
  return ret;
}

int bcm2835_aux_uart_configure(struct bcm2835_aux_uart_s *uart,
                               uint32_t baud_hz, bool flow_control)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(uart))
    {
      return -ENODEV;
    }
  if (uart->fault)
    {
      return -EUCLEAN;
    }
  if (uart->active)
    {
      return -EBUSY;
    }
  int ret = matches(uart);
  if (ret < 0)
    {
      uart->fault = true;
      return ret;
    }

  uint32_t divisor;
  uint32_t actual;
  ret = bcm2835_aux_uart_divisor(uart->aux_clock_hz, baud_hz, &divisor,
                                 &actual);
  if (ret < 0)
    {
      return ret;
    }
  uint32_t delta = actual > baud_hz ? actual - baud_hz : baud_hz - actual;
  if ((uint64_t)delta * 100u > (uint64_t)baud_hz * 2u)
    {
      return -ERANGE;
    }

  uart->fault = true;
  ret = write_verify(uart, IER, 0);
  if (ret == 0)
    {
      ret = write_verify(uart, CNTL, 0);
    }
  if (ret == 0)
    {
      ret = write_verify(uart, LCR, LCR_8N1);
    }
  if (ret == 0)
    {
      ret = write_verify(uart, BAUD, divisor);
    }
  if (ret == 0)
    {
      ret = write_verify(uart, MCR, 0);
    }
  uint32_t cntl = CNTL_RX | CNTL_TX |
                  (flow_control ? CNTL_RTS | CNTL_CTS : 0);
  if (ret == 0)
    {
      ret = write_verify(uart, CNTL, cntl);
    }
  if (ret == 0)
    {
      uart->current_ier = 0;
      uart->current_mcr = 0;
      uart->current_lcr = LCR_8N1;
      uart->current_baud = divisor;
      uart->current_cntl = cntl;
      uart->baud_hz = baud_hz;
      uart->actual_baud_hz = actual;
      uart->divisor_reg = divisor;
      uart->flow_control = flow_control;
      uart->active = true;
      uart->fault = false;
      return 0;
    }

  int cleanup = restore_original(uart);
  uart->fault = true;
  return cleanup < 0 ? -EUCLEAN : ret;
}

static int wait_line(struct bcm2835_aux_uart_s *uart, uint32_t mask,
                     uint64_t start, unsigned int timeout_us,
                     unsigned int limit, unsigned int *operations,
                     bool receive, bool check_cts)
{
  for (unsigned int i = 0; i < limit; i++)
    {
      uint32_t value;
      int ret = reg_read(uart, LSR, &value);
      if (ret < 0)
        {
          return ret;
        }
      if (receive && (value & LSR_ERR) != 0)
        {
          return -EIO;
        }
      if ((value & mask) == mask)
        {
          if (!check_cts || !uart->flow_control)
            {
              return 0;
            }
          uint32_t modem;
          ret = reg_read(uart, MSR, &modem);
          if (ret < 0)
            {
              return ret;
            }
          if ((modem & MSR_CTS) != 0)
            {
              return 0;
            }
        }
      uint64_t current = now_us(uart);
      (*operations)++;
      if (current < start || current - start >= timeout_us ||
          *operations >= limit)
        {
          return -ETIMEDOUT;
        }
      uart->ops.relax(uart->ops.context);
    }
  return -ETIMEDOUT;
}

static int transfer_failure(struct bcm2835_aux_uart_s *uart, int error)
{
  uart->fault = true;
  return write_verify(uart, CNTL, 0) < 0 ? -EUCLEAN : error;
}

int bcm2835_aux_uart_write(struct bcm2835_aux_uart_s *uart,
                           const uint8_t *bytes, size_t count,
                           unsigned int timeout_us)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(uart))
    {
      return -ENODEV;
    }
  if (uart->fault)
    {
      return -EUCLEAN;
    }
  if (!uart->active || bytes == NULL || count == 0 || timeout_us == 0 ||
      timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  uint64_t start = now_us(uart);
  unsigned int operations = 0;
  unsigned int limit = timeout_us * 2u + 1024u;
  for (size_t i = 0; i < count; i++)
    {
      int ret = wait_line(uart, LSR_THRE, start, timeout_us, limit,
                          &operations, false, true);
      if (ret == 0)
        {
          ret = reg_write(uart, IO, bytes[i]);
        }
      if (ret < 0)
        {
          return transfer_failure(uart, ret);
        }
    }
  int ret = wait_line(uart, LSR_TEMT, start, timeout_us, limit, &operations,
                      false, true);
  return ret < 0 ? transfer_failure(uart, ret) : 0;
}

int bcm2835_aux_uart_read(struct bcm2835_aux_uart_s *uart, uint8_t *bytes,
                          size_t count, unsigned int timeout_us)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(uart))
    {
      return -ENODEV;
    }
  if (uart->fault)
    {
      return -EUCLEAN;
    }
  if (!uart->active || bytes == NULL || count == 0 || timeout_us == 0 ||
      timeout_us > 1000000u)
    {
      return -EINVAL;
    }
  uint64_t start = now_us(uart);
  unsigned int operations = 0;
  unsigned int limit = timeout_us * 2u + 1024u;
  for (size_t i = 0; i < count; i++)
    {
      int ret = wait_line(uart, LSR_DR, start, timeout_us, limit,
                          &operations, true, false);
      uint32_t value;
      if (ret == 0)
        {
          ret = reg_read(uart, IO, &value);
        }
      if (ret < 0)
        {
          memset(bytes, 0, count);
          return transfer_failure(uart, ret);
        }
      bytes[i] = (uint8_t)value;
    }
  return 0;
}

int bcm2835_aux_uart_stop(struct bcm2835_aux_uart_s *uart)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(uart))
    {
      return -ENODEV;
    }
  if (uart->fault)
    {
      return -EUCLEAN;
    }
  if (!uart->active)
    {
      return 0;
    }
  int ret = matches(uart);
  if (ret < 0)
    {
      uart->fault = true;
      return ret;
    }
  ret = write_verify(uart, CNTL, 0);
  if (ret < 0)
    {
      uart->fault = true;
      return -EUCLEAN;
    }
  uart->current_cntl = 0;
  uart->active = false;
  return 0;
}

int bcm2835_aux_uart_recover(struct bcm2835_aux_uart_s *uart)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(uart))
    {
      return -ENODEV;
    }
  int ret = write_verify(uart, CNTL, 0);
  if (ret == 0)
    {
      ret = write_verify(uart, IER, 0);
    }
  if (ret == 0)
    {
      ret = write_verify(uart, LCR, uart->original_lcr);
    }
  if (ret == 0)
    {
      ret = write_verify(uart, BAUD, uart->original_baud);
    }
  if (ret == 0)
    {
      ret = write_verify(uart, MCR, uart->original_mcr);
    }
  if (ret < 0)
    {
      uart->fault = true;
      return -EUCLEAN;
    }
  uart->current_ier = 0;
  uart->current_mcr = uart->original_mcr;
  uart->current_lcr = uart->original_lcr;
  uart->current_baud = uart->original_baud;
  uart->current_cntl = 0;
  uart->active = false;
  uart->fault = false;
  return 0;
}

int bcm2835_aux_uart_restore(struct bcm2835_aux_uart_s *uart)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(uart))
    {
      return -ENODEV;
    }
  if (uart->fault)
    {
      return -EUCLEAN;
    }
  if (uart->active)
    {
      int ret = bcm2835_aux_uart_stop(uart);
      if (ret < 0)
        {
          return ret;
        }
    }
  int ret = matches(uart);
  if (ret < 0)
    {
      uart->fault = true;
      return -EUCLEAN;
    }
  ret = restore_original(uart);
  if (ret < 0)
    {
      uart->fault = true;
      return -EUCLEAN;
    }
  return 0;
}

int bcm2835_aux_uart_uninitialize(struct bcm2835_aux_uart_s *uart)
{
  if (!valid(uart))
    {
      return -ENODEV;
    }
  if (uart->active || uart->fault)
    {
      return uart->fault ? -EUCLEAN : -EBUSY;
    }
  int ret = matches(uart);
  if (ret < 0 || uart->current_ier != uart->original_ier ||
      uart->current_mcr != uart->original_mcr ||
      uart->current_lcr != uart->original_lcr ||
      uart->current_cntl != uart->original_cntl ||
      uart->current_baud != uart->original_baud)
    {
      return -EUCLEAN;
    }
  memset(uart, 0, sizeof(*uart));
  return 0;
}
