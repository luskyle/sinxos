/****************************************************************************
 * drivers/serial/pl011_uart.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "pl011_uart.h"

#define UART_DR 0x00u
#define UART_ECR 0x04u
#define UART_FR 0x18u
#define UART_IBRD 0x24u
#define UART_FBRD 0x28u
#define UART_LCR_H 0x2cu
#define UART_CR 0x30u
#define UART_IFLS 0x34u
#define UART_IMSC 0x38u
#define UART_DMACR 0x48u

#define FR_CTS (1u << 0)
#define FR_BUSY (1u << 3)
#define FR_RXFE (1u << 4)
#define FR_TXFF (1u << 5)
#define FR_RXFF (1u << 6)
#define FR_TXFE (1u << 7)
#define FR_KNOWN_MASK 0x1ffu
#define FR_CLEAN_MASK (FR_BUSY | FR_RXFE | FR_TXFE | FR_RXFF | FR_TXFF)
#define FR_CLEAN_VALUE (FR_RXFE | FR_TXFE)
#define DR_ERROR 0x0f00u

#define LCR_BRK (1u << 0)
#define LCR_PEN (1u << 1)
#define LCR_EPS (1u << 2)
#define LCR_STP2 (1u << 3)
#define LCR_FEN (1u << 4)
#define LCR_SPS (1u << 7)
#define LCR_8N1_FIFO (3u << 5 | LCR_FEN)
#define LCR_KNOWN_MASK 0xffu
#define CR_UARTEN (1u << 0)
#define CR_TXE (1u << 8)
#define CR_RXE (1u << 9)
#define CR_RTS (1u << 11) /* Complement of nUART RTS: 1 asserts the line. */
#define CR_RTSEN (1u << 14)
#define CR_CTSEN (1u << 15)
#define CR_STOP_MASK (CR_UARTEN | CR_TXE | CR_RXE)
#define CR_KNOWN_MASK 0xff87u
#define IFLS_KNOWN_MASK 0x3fu

#define STOP_POLL_LIMIT 1024u

static bool valid(const struct pl011_uart_s *uart)
{
  return uart != NULL && uart->identity == uart && uart->ready;
}

static int reg_read(struct pl011_uart_s *uart, unsigned int offset,
                    uint32_t *value)
{
  int ret = uart->ops.read(uart->ops.context, offset, value);
  if (ret == 0)
    {
      uart->ops.barrier(uart->ops.context);
    }
  return ret > 0 ? -EIO : ret;
}

static int reg_write(struct pl011_uart_s *uart, unsigned int offset,
                     uint32_t value)
{
  int ret = uart->ops.write(uart->ops.context, offset, value);
  uart->ops.barrier(uart->ops.context);
  return ret > 0 ? -EIO : ret;
}

static int write_verify(struct pl011_uart_s *uart, unsigned int offset,
                        uint32_t value)
{
  int ret = reg_write(uart, offset, value);
  uint32_t observed;
  if (ret == 0)
    {
      ret = reg_read(uart, offset, &observed);
      if (ret == 0 && observed != value)
        {
          ret = -EIO;
        }
    }
  return ret;
}

static int read_frame(struct pl011_uart_s *uart, uint32_t *frame)
{
  int ret = reg_read(uart, UART_FR, frame);
  if (ret == 0 && (*frame & ~FR_KNOWN_MASK) != 0)
    {
      ret = -EIO;
    }
  return ret;
}

static bool frame_clean(uint32_t frame)
{
  return (frame & FR_CLEAN_MASK) == FR_CLEAN_VALUE;
}

static int wait_not_busy(struct pl011_uart_s *uart)
{
  for (unsigned int i = 0; i < STOP_POLL_LIMIT; i++)
    {
      uint32_t frame;
      int ret = read_frame(uart, &frame);
      if (ret < 0)
        {
          return ret;
        }
      if ((frame & FR_BUSY) == 0)
        {
          return 0;
        }
      uart->ops.relax(uart->ops.context);
    }
  return -ETIMEDOUT;
}

/* A FEN edge resets both FIFOs.  End with the caller's exact LCR so a stop
 * preserves its format and a restore leaves the original programmed value.
 */
static int clear_fifos(struct pl011_uart_s *uart, uint32_t lcr)
{
  int ret = write_verify(uart, UART_LCR_H, lcr | LCR_FEN);
  if (ret == 0)
    {
      ret = write_verify(uart, UART_LCR_H, lcr & ~LCR_FEN);
    }
  if (ret == 0 && (lcr & LCR_FEN) != 0)
    {
      ret = write_verify(uart, UART_LCR_H, lcr);
    }
  return ret;
}

static int verify_clean(struct pl011_uart_s *uart)
{
  uint32_t frame;
  int ret = read_frame(uart, &frame);
  return ret < 0 ? ret : frame_clean(frame) ? 0 : -EIO;
}

static int stop_and_clear(struct pl011_uart_s *uart, uint32_t lcr)
{
  int ret = write_verify(uart, UART_CR, 0);
  if (ret == 0)
    {
      ret = clear_fifos(uart, lcr);
    }
  if (ret == 0)
    {
      ret = wait_not_busy(uart);
    }
  if (ret == 0)
    {
      ret = verify_clean(uart);
    }
  return ret;
}

int pl011_uart_divisor(uint32_t uart_clock_hz, uint32_t baud_hz,
                       uint32_t *ibrd, uint32_t *fbrd,
                       uint32_t *actual_baud_hz)
{
  if (uart_clock_hz == 0 || baud_hz == 0 || ibrd == NULL || fbrd == NULL ||
      actual_baud_hz == NULL)
    {
      return -EINVAL;
    }
  uint64_t denominator = (uint64_t)baud_hz * 16u;
  uint64_t whole = uart_clock_hz / denominator;
  uint64_t remainder = uart_clock_hz % denominator;
  uint64_t fraction = (remainder * 64u + denominator / 2u) / denominator;
  if (fraction == 64u)
    {
      whole++;
      fraction = 0;
    }
  if (whole == 0 || whole > 0xffffu)
    {
      return -ERANGE;
    }
  uint64_t total = whole * 64u + fraction;
  uint64_t actual = ((uint64_t)uart_clock_hz * 4u) / total;
  if (actual == 0 || actual > UINT32_MAX)
    {
      return -ERANGE;
    }
  *ibrd = (uint32_t)whole;
  *fbrd = (uint32_t)fraction;
  *actual_baud_hz = (uint32_t)actual;
  return 0;
}

static int read_snapshot(struct pl011_uart_s *uart)
{
  uint32_t status = 0;
  uint32_t frame = 0;
  int ret = reg_read(uart, UART_IBRD, &uart->original_ibrd);
  if (ret == 0) ret = reg_read(uart, UART_FBRD, &uart->original_fbrd);
  if (ret == 0) ret = reg_read(uart, UART_LCR_H, &uart->original_lcr_h);
  if (ret == 0) ret = reg_read(uart, UART_CR, &uart->original_cr);
  if (ret == 0) ret = reg_read(uart, UART_IFLS, &uart->original_ifls);
  if (ret == 0) ret = reg_read(uart, UART_IMSC, &uart->original_imsc);
  if (ret == 0) ret = reg_read(uart, UART_DMACR, &uart->original_dmacr);
  if (ret == 0) ret = reg_read(uart, UART_ECR, &status);
  if (ret == 0) ret = read_frame(uart, &frame);
  if (ret < 0)
    {
      return ret;
    }
  if (uart->original_ibrd > 0xffffu || uart->original_fbrd > 0x3fu ||
      (uart->original_lcr_h & ~LCR_KNOWN_MASK) != 0 ||
      (uart->original_cr & ~CR_KNOWN_MASK) != 0 ||
      (uart->original_ifls & ~IFLS_KNOWN_MASK) != 0)
    {
      return -EIO;
    }
  if ((uart->original_cr & CR_STOP_MASK) != 0 ||
      (uart->original_lcr_h & LCR_BRK) != 0 ||
      uart->original_imsc != 0 || uart->original_dmacr != 0 ||
      status != 0 || !frame_clean(frame))
    {
      return -EBUSY;
    }
  return 0;
}

int pl011_uart_initialize(struct pl011_uart_s *uart,
                          const struct pl011_uart_ops_s *ops,
                          uint32_t uart_clock_hz)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (uart == NULL || ops == NULL || !ops->read || !ops->write ||
      !ops->barrier || !ops->now_us || !ops->relax || uart_clock_hz == 0)
    {
      return -EINVAL;
    }
  if (uart->identity != NULL)
    {
      return -EBUSY;
    }
  struct pl011_uart_s candidate;
  memset(&candidate, 0, sizeof(candidate));
  candidate.ops = *ops;
  candidate.uart_clock_hz = uart_clock_hz;
  int ret = read_snapshot(&candidate);
  if (ret < 0)
    {
      return ret;
    }
  candidate.current_ibrd = candidate.original_ibrd;
  candidate.current_fbrd = candidate.original_fbrd;
  candidate.current_lcr_h = candidate.original_lcr_h;
  candidate.current_cr = candidate.original_cr;
  candidate.current_ifls = candidate.original_ifls;
  candidate.current_imsc = candidate.original_imsc;
  candidate.current_dmacr = candidate.original_dmacr;
  candidate.identity = uart;
  candidate.ready = true;
  *uart = candidate;
  return 0;
}

static int matches(struct pl011_uart_s *uart)
{
  uint32_t value;
  int ret = reg_read(uart, UART_IBRD, &value);
  if (ret == 0 && value != uart->current_ibrd) ret = -EUCLEAN;
  if (ret == 0) ret = reg_read(uart, UART_FBRD, &value);
  if (ret == 0 && value != uart->current_fbrd) ret = -EUCLEAN;
  if (ret == 0) ret = reg_read(uart, UART_LCR_H, &value);
  if (ret == 0 && value != uart->current_lcr_h) ret = -EUCLEAN;
  if (ret == 0) ret = reg_read(uart, UART_CR, &value);
  if (ret == 0 && value != uart->current_cr) ret = -EUCLEAN;
  if (ret == 0) ret = reg_read(uart, UART_IFLS, &value);
  if (ret == 0 && value != uart->current_ifls) ret = -EUCLEAN;
  if (ret == 0) ret = reg_read(uart, UART_IMSC, &value);
  if (ret == 0 && value != uart->current_imsc) ret = -EUCLEAN;
  if (ret == 0) ret = reg_read(uart, UART_DMACR, &value);
  return ret == 0 && value != uart->current_dmacr ? -EUCLEAN : ret;
}

static int restore_original(struct pl011_uart_s *uart)
{
  uint32_t status;
  int ret = stop_and_clear(uart, uart->original_lcr_h);
  if (ret == 0) ret = write_verify(uart, UART_IMSC, uart->original_imsc);
  if (ret == 0) ret = write_verify(uart, UART_DMACR, uart->original_dmacr);
  /* ECR writes are unverifiable directly; read RSR back through the same
   * offset so a failed or silently ignored clear cannot be mistaken for a
   * clean restore. */
  if (ret == 0) ret = reg_write(uart, UART_ECR, 0);
  if (ret == 0) ret = reg_read(uart, UART_ECR, &status);
  if (ret == 0 && status != 0) ret = -EIO;
  if (ret == 0) ret = write_verify(uart, UART_IBRD, uart->original_ibrd);
  if (ret == 0) ret = write_verify(uart, UART_FBRD, uart->original_fbrd);
  if (ret == 0) ret = write_verify(uart, UART_IFLS, uart->original_ifls);
  if (ret == 0) ret = write_verify(uart, UART_LCR_H, uart->original_lcr_h);
  if (ret == 0) ret = write_verify(uart, UART_CR, uart->original_cr);
  if (ret == 0) ret = verify_clean(uart);
  if (ret == 0)
    {
      uart->current_ibrd = uart->original_ibrd;
      uart->current_fbrd = uart->original_fbrd;
      uart->current_lcr_h = uart->original_lcr_h;
      uart->current_cr = uart->original_cr;
      uart->current_ifls = uart->original_ifls;
      uart->current_imsc = uart->original_imsc;
      uart->current_dmacr = uart->original_dmacr;
      uart->active = false;
    }
  return ret;
}

int pl011_uart_configure_format(
  struct pl011_uart_s *uart, uint32_t baud_hz, bool flow_control,
  const struct pl011_uart_format_s *format)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart)) return -ENODEV;
  if (uart->fault) return -EUCLEAN;
  if (uart->active) return -EBUSY;
  if (baud_hz == 0 || format == NULL || format->data_bits < 5u ||
      format->data_bits > 8u || (!format->parity &&
      (format->odd || format->stick)))
    {
      return -EINVAL;
    }
  int ret = matches(uart);
  if (ret < 0)
    {
      uart->fault = true;
      return ret;
    }
  uint32_t ibrd, fbrd, actual;
  ret = pl011_uart_divisor(uart->uart_clock_hz, baud_hz, &ibrd, &fbrd,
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
  uint32_t cr = CR_UARTEN | CR_TXE | CR_RXE |
                (flow_control ? CR_RTSEN | CR_CTSEN : 0);
  uint32_t lcr = LCR_FEN | ((uint32_t)(format->data_bits - 5u) << 5);
  if (format->parity)
    {
      lcr |= LCR_PEN;
      if (!format->odd)
        {
          lcr |= LCR_EPS;
        }
      if (format->stick)
        {
          lcr |= LCR_SPS;
        }
    }
  if (format->two_stop)
    {
      lcr |= LCR_STP2;
    }
  uart->fault = true;
  ret = write_verify(uart, UART_IBRD, ibrd);
  if (ret == 0) ret = write_verify(uart, UART_FBRD, fbrd);
  if (ret == 0) ret = write_verify(uart, UART_LCR_H, lcr);
  if (ret == 0) ret = write_verify(uart, UART_CR, cr);
  if (ret == 0)
    {
      uart->current_ibrd = ibrd;
      uart->current_fbrd = fbrd;
      uart->current_lcr_h = lcr;
      uart->current_cr = cr;
      uart->ibrd_reg = ibrd;
      uart->fbrd_reg = fbrd;
      uart->baud_hz = baud_hz;
      uart->actual_baud_hz = actual;
      uart->flow_control = flow_control;
      uart->active = true;
      uart->fault = false;
      return 0;
    }
  int cleanup = restore_original(uart);
  uart->fault = true;
  return cleanup < 0 ? -EUCLEAN : ret;
}

int pl011_uart_configure(struct pl011_uart_s *uart, uint32_t baud_hz,
                         bool flow_control)
{
  static const struct pl011_uart_format_s format8n1 =
    { 8u, false, false, false, false };
  return pl011_uart_configure_format(uart, baud_hz, flow_control,
                                     &format8n1);
}

static uint64_t now_us(struct pl011_uart_s *uart)
{
  return uart->ops.now_us(uart->ops.context);
}

static bool expired(struct pl011_uart_s *uart, uint64_t start,
                    unsigned int timeout_us)
{
  uint64_t current = now_us(uart);
  return current < start || current - start >= timeout_us;
}

static int wait_ready(struct pl011_uart_s *uart, bool tx,
                      uint64_t start, unsigned int timeout_us,
                      unsigned int limit, unsigned int *operations)
{
  for (;;)
    {
      uint32_t frame;
      int ret = read_frame(uart, &frame);
      if (ret < 0) return ret;
      if (expired(uart, start, timeout_us)) return -ETIMEDOUT;
      bool ready = tx ? ((frame & FR_TXFF) == 0 &&
                         (!uart->flow_control || (frame & FR_CTS) != 0)) :
                        (frame & FR_RXFE) == 0;
      if (ready) return 0;
      if (++(*operations) >= limit) return -ETIMEDOUT;
      uart->ops.relax(uart->ops.context);
    }
}

static int wait_flush(struct pl011_uart_s *uart, uint64_t start,
                      unsigned int timeout_us, unsigned int limit,
                      unsigned int *operations)
{
  for (;;)
    {
      uint32_t frame;
      int ret = read_frame(uart, &frame);
      if (ret < 0) return ret;
      if (expired(uart, start, timeout_us)) return -ETIMEDOUT;
      if ((frame & (FR_TXFE | FR_BUSY)) == FR_TXFE) return 0;
      if (++(*operations) >= limit) return -ETIMEDOUT;
      uart->ops.relax(uart->ops.context);
    }
}

static int transfer_failure(struct pl011_uart_s *uart, int error)
{
  uart->fault = true;
  uint32_t lcr = uart->current_lcr_h & ~LCR_BRK;
  if (stop_and_clear(uart, lcr) < 0)
    {
      return -EUCLEAN;
    }
  uart->current_lcr_h = lcr;
  uart->current_cr = 0;
  uart->active = false;
  return error;
}

int pl011_uart_tx_ready(struct pl011_uart_s *uart)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart)) return -ENODEV;
  if (uart->fault) return -EUCLEAN;
  if (!uart->active) return -EINVAL;
  if ((uart->current_lcr_h & LCR_BRK) != 0) return 0;
  int ret = matches(uart);
  uint32_t frame = 0;
  if (ret == 0)
    {
      ret = read_frame(uart, &frame);
    }
  if (ret < 0)
    {
      return transfer_failure(uart, ret);
    }
  return (frame & FR_TXFF) == 0 &&
         (!uart->flow_control || (frame & FR_CTS) != 0) ? 1 : 0;
}

int pl011_uart_write_byte(struct pl011_uart_s *uart, uint8_t byte)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart)) return -ENODEV;
  if (uart->fault) return -EUCLEAN;
  if (!uart->active) return -EINVAL;
  if ((uart->current_lcr_h & LCR_BRK) != 0) return -EAGAIN;
  int ret = matches(uart);
  uint32_t frame = 0;
  if (ret == 0)
    {
      ret = read_frame(uart, &frame);
    }
  if (ret == 0 &&
      ((frame & FR_TXFF) != 0 ||
       (uart->flow_control && (frame & FR_CTS) == 0)))
    {
      return -EAGAIN;
    }
  if (ret == 0)
    {
      ret = reg_write(uart, UART_DR, byte);
    }
  return ret < 0 ? transfer_failure(uart, ret) : 0;
}

int pl011_uart_write(struct pl011_uart_s *uart, const uint8_t *bytes,
                     size_t count, unsigned int timeout_us)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart)) return -ENODEV;
  if (uart->fault) return -EUCLEAN;
  if (!uart->active || bytes == NULL || count == 0 || timeout_us == 0 ||
      timeout_us > 1000000u)
    return -EINVAL;
  if ((uart->current_lcr_h & LCR_BRK) != 0) return -EBUSY;
  uint64_t start = now_us(uart);
  unsigned int operations = 0;
  unsigned int limit = timeout_us * 2u + 1024u;
  for (size_t i = 0; i < count; i++)
    {
      int ret = wait_ready(uart, true, start, timeout_us, limit,
                           &operations);
      if (ret == 0) ret = reg_write(uart, UART_DR, bytes[i]);
      if (ret < 0) return transfer_failure(uart, ret);
    }
  int ret = wait_flush(uart, start, timeout_us, limit, &operations);
  return ret < 0 ? transfer_failure(uart, ret) : 0;
}

int pl011_uart_read(struct pl011_uart_s *uart, uint8_t *bytes,
                    size_t count, unsigned int timeout_us)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart)) return -ENODEV;
  if (uart->fault) return -EUCLEAN;
  if (!uart->active || bytes == NULL || count == 0 || timeout_us == 0 ||
      timeout_us > 1000000u)
    return -EINVAL;
  uint64_t start = now_us(uart);
  unsigned int operations = 0;
  unsigned int limit = timeout_us * 2u + 1024u;
  for (size_t i = 0; i < count; i++)
    {
      int ret = wait_ready(uart, false, start, timeout_us, limit,
                           &operations);
      uint32_t value = 0;
      if (ret == 0) ret = reg_read(uart, UART_DR, &value);
      if (ret == 0 && (value & DR_ERROR) != 0)
        {
          (void)reg_write(uart, UART_ECR, 0);
          ret = -EIO;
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

int pl011_uart_flush(struct pl011_uart_s *uart, unsigned int timeout_us)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart)) return -ENODEV;
  if (uart->fault) return -EUCLEAN;
  if (!uart->active || timeout_us == 0 || timeout_us > 1000000u)
    return -EINVAL;
  if ((uart->current_lcr_h & LCR_BRK) != 0) return -EBUSY;
  uint64_t start = now_us(uart);
  unsigned int operations = 0;
  unsigned int limit = timeout_us * 2u + 1024u;
  int ret = wait_flush(uart, start, timeout_us, limit, &operations);
  return ret < 0 ? transfer_failure(uart, ret) : 0;
}

int pl011_uart_set_break(struct pl011_uart_s *uart, bool enable)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart)) return -ENODEV;
  if (uart->fault) return -EUCLEAN;
  if (!uart->active) return -EINVAL;
  int ret = matches(uart);
  if (ret < 0)
    {
      uart->fault = true;
      return ret;
    }
  uint32_t lcr = enable ? uart->current_lcr_h | LCR_BRK :
                         uart->current_lcr_h & ~LCR_BRK;
  if (lcr != uart->current_lcr_h)
    {
      ret = write_verify(uart, UART_LCR_H, lcr);
      if (ret < 0)
        {
          return transfer_failure(uart, ret);
        }
      uart->current_lcr_h = lcr;
    }
  return 0;
}

int pl011_uart_modem_status(struct pl011_uart_s *uart,
                            struct pl011_uart_modem_s *modem)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart) || modem == NULL) return !valid(uart) ? -ENODEV : -EINVAL;
  if (uart->fault) return -EUCLEAN;
  if (!uart->active) return -EINVAL;
  int ret = matches(uart);
  uint32_t frame = 0;
  if (ret == 0) ret = read_frame(uart, &frame);
  if (ret < 0) return transfer_failure(uart, ret);
  modem->cts = (frame & FR_CTS) != 0;
  modem->rts_known = !uart->flow_control;
  modem->rts = modem->rts_known && (uart->current_cr & CR_RTS) != 0;
  return 0;
}

int pl011_uart_set_rts(struct pl011_uart_s *uart, bool asserted)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart)) return -ENODEV;
  if (uart->fault) return -EUCLEAN;
  if (!uart->active) return -EINVAL;
  if (uart->flow_control) return -EBUSY;
  int ret = matches(uart);
  uint32_t cr = asserted ? uart->current_cr | CR_RTS :
                           uart->current_cr & ~CR_RTS;
  if (ret == 0 && cr != uart->current_cr)
    {
      ret = write_verify(uart, UART_CR, cr);
      if (ret < 0) return transfer_failure(uart, ret);
      uart->current_cr = cr;
    }
  else if (ret < 0)
    {
      uart->fault = true;
    }
  return ret;
}

int pl011_uart_stop(struct pl011_uart_s *uart)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart)) return -ENODEV;
  if (uart->fault) return -EUCLEAN;
  if (!uart->active) return 0;
  int ret = matches(uart);
  if (ret < 0)
    {
      uart->fault = true;
      return ret;
    }
  uint32_t lcr = uart->current_lcr_h & ~LCR_BRK;
  ret = stop_and_clear(uart, lcr);
  if (ret < 0)
    {
      uart->fault = true;
      return -EUCLEAN;
    }
  uart->current_lcr_h = lcr;
  uart->current_cr = 0;
  uart->active = false;
  return 0;
}

int pl011_uart_recover(struct pl011_uart_s *uart)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart)) return -ENODEV;
  int ret = restore_original(uart);
  if (ret < 0)
    {
      uart->fault = true;
      return -EUCLEAN;
    }
  uart->active = false;
  uart->fault = false;
  return 0;
}

int pl011_uart_restore(struct pl011_uart_s *uart)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart)) return -ENODEV;
  if (uart->fault) return -EUCLEAN;
  if (uart->active)
    {
      int ret = pl011_uart_stop(uart);
      if (ret < 0) return ret;
    }
  int ret = matches(uart);
  if (ret < 0 || restore_original(uart) < 0)
    {
      uart->fault = true;
      return -EUCLEAN;
    }
  return 0;
}

int pl011_uart_uninitialize(struct pl011_uart_s *uart)
{
  if (up_interrupt_context()) return -EPERM;
  if (!valid(uart)) return -ENODEV;
  if (uart->active || uart->fault) return uart->fault ? -EUCLEAN : -EBUSY;
  int ret = matches(uart);
  if (ret < 0)
    {
      uart->fault = true;
      return -EUCLEAN;
    }
  if (uart->current_ibrd != uart->original_ibrd ||
      uart->current_fbrd != uart->original_fbrd ||
      uart->current_lcr_h != uart->original_lcr_h ||
      uart->current_cr != uart->original_cr ||
      uart->current_ifls != uart->original_ifls ||
      uart->current_imsc != uart->original_imsc ||
      uart->current_dmacr != uart->original_dmacr)
    return -EUCLEAN;
  if (verify_clean(uart) < 0)
    {
      uart->fault = true;
      return -EUCLEAN;
    }
  memset(uart, 0, sizeof(*uart));
  return 0;
}
