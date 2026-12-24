/* SPDX-License-Identifier: Apache-2.0 */

#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "pl011_rx.h"

#define UART_DR       0x00u
#define UART_ECR      0x04u
#define UART_FR       0x18u
#define UART_IMSC     0x38u
#define UART_ICR      0x44u
#define UART_RXFE     (1u << 4)
#define UART_RXIM     (1u << 4)
#define UART_TXIM     (1u << 5)
#define UART_CTSMIM   (1u << 1)
#define UART_RTIM     (1u << 6)
#define UART_RX_IRQS  (UART_RXIM | UART_RTIM)
#define UART_DR_FE    (1u << 8)
#define UART_DR_PE    (1u << 9)
#define UART_DR_BE    (1u << 10)
#define UART_DR_OE    (1u << 11)
#define UART_DR_ERROR (UART_DR_FE | UART_DR_PE | UART_DR_BE | UART_DR_OE)
#define UART_IRQ_BUDGET 256u

static int pl011_rx_mask(struct pl011_rx_s *rx, int enable)
{
  uint32_t mask;

  if (rx == NULL || rx->base == 0)
    {
      return -EINVAL;
    }

  mask = getreg32(rx->base + UART_IMSC);
  mask = enable ? mask | UART_RX_IRQS : mask & ~UART_RX_IRQS;
  putreg32(mask, rx->base + UART_IMSC);
  ARM64_DSB();
  return (getreg32(rx->base + UART_IMSC) & UART_RX_IRQS) ==
         (enable ? UART_RX_IRQS : 0u) ? 0 : -EIO;
}

int pl011_rx_enable(struct pl011_rx_s *rx)
{
  return pl011_rx_mask(rx, 1);
}

int pl011_rx_disable(struct pl011_rx_s *rx)
{
  return pl011_rx_mask(rx, 0);
}

int pl011_rx_tx_mask(struct pl011_rx_s *rx, bool enable)
{
  if (rx == NULL || rx->base == 0)
    {
      return -EINVAL;
    }
  uint32_t mask = getreg32(rx->base + UART_IMSC);
  mask = enable ? mask | UART_TXIM : mask & ~UART_TXIM;
  putreg32(mask, rx->base + UART_IMSC);
  ARM64_DSB();
  return (getreg32(rx->base + UART_IMSC) & UART_TXIM) ==
         (enable ? UART_TXIM : 0u) ? 0 : -EIO;
}

int pl011_rx_cts_mask(struct pl011_rx_s *rx, bool enable)
{
  if (rx == NULL || rx->base == 0)
    {
      return -EINVAL;
    }
  uint32_t mask = getreg32(rx->base + UART_IMSC);
  mask = enable ? mask | UART_CTSMIM : mask & ~UART_CTSMIM;
  putreg32(mask, rx->base + UART_IMSC);
  ARM64_DSB();
  return (getreg32(rx->base + UART_IMSC) & UART_CTSMIM) ==
         (enable ? UART_CTSMIM : 0u) ? 0 : -EIO;
}

int pl011_rx_prepare(struct pl011_rx_s *rx, uintptr_t base,
                      int (*notify)(void *), void *arg)
{
  if (rx == NULL || base == 0 || (base & 3u) != 0 ||
      base > UINTPTR_MAX - UART_ICR || notify == NULL)
    {
      return -EINVAL;
    }

  /* Other enabled interrupt sources would need another handler. */

  if ((getreg32(base + UART_IMSC) & ~UART_RX_IRQS) != 0)
    {
      return -EBUSY;
    }

  memset(rx, 0, sizeof(*rx));
  rx->base = base;
  rx->notify = notify;
  rx->arg = arg;
  return pl011_rx_disable(rx);
}

int pl011_rx_ready(const struct pl011_rx_s *rx)
{
  return rx != NULL && (rx->error != 0 || rx->head != rx->tail);
}

int pl011_rx_counters(const struct pl011_rx_s *rx,
                      struct pl011_rx_counters_s *counters)
{
  if (rx == NULL || counters == NULL || rx->base == 0)
    {
      return -EINVAL;
    }

  irqstate_t flags = enter_critical_section();
  counters->rx = rx->received;
  counters->frame = rx->frame_errors;
  counters->overrun = rx->overrun_errors;
  counters->parity = rx->parity_errors;
  counters->brk = rx->break_errors;
  counters->buf_overrun = rx->overflow;
  leave_critical_section(flags);
  return 0;
}

int pl011_rx_pop(struct pl011_rx_s *rx, unsigned char *byte)
{
  int error;

  if (rx == NULL || byte == NULL || rx->base == 0)
    {
      return -EINVAL;
    }

  irqstate_t flags = enter_critical_section();
  if (rx->error != 0)
    {
      error = rx->error;
      rx->error = 0;
      rx->error_mask = 0;
      leave_critical_section(flags);
      return error;
    }

  if (rx->head == rx->tail)
    {
      leave_critical_section(flags);
      return -EAGAIN;
    }

  *byte = rx->buffer[rx->tail];
  rx->tail = (rx->tail + 1u) % PL011_RX_CAPACITY;
  leave_critical_section(flags);
  return 1;
}

int pl011_rx_error_pending(const struct pl011_rx_s *rx, uint32_t *mask)
{
  if (rx == NULL || mask == NULL || rx->base == 0)
    {
      return -EINVAL;
    }
  irqstate_t flags = enter_critical_section();
  *mask = rx->error_mask;
  leave_critical_section(flags);
  return 0;
}

int pl011_rx_error_drained(const struct pl011_rx_s *rx)
{
  if (rx == NULL || rx->base == 0)
    {
      return -EINVAL;
    }
  irqstate_t flags = enter_critical_section();
  int clear = rx->error == 0 && rx->error_mask == 0 &&
              rx->head == rx->tail ? 0 : -EBUSY;
  leave_critical_section(flags);
  return clear;
}

int pl011_rx_error_take(struct pl011_rx_s *rx, uint32_t allowed_mask)
{
  if (rx == NULL || rx->base == 0)
    {
      return -EINVAL;
    }
  irqstate_t flags = enter_critical_section();
  int ret = rx->error != 0 && rx->error_mask != 0 &&
            (rx->error_mask & ~allowed_mask) == 0 ? 0 : -EBUSY;
  if (ret == 0)
    {
      rx->error = 0;
      rx->error_mask = 0;
    }
  leave_critical_section(flags);
  return ret;
}

int pl011_rx_flush(struct pl011_rx_s *rx)
{
  if (rx == NULL || rx->base == 0)
    {
      return -EINVAL;
    }

  irqstate_t flags = enter_critical_section();
  putreg32(UART_RX_IRQS, rx->base + UART_ICR);
  unsigned int count;
  for (count = 0; count < UART_IRQ_BUDGET; count++)
    {
      if ((getreg32(rx->base + UART_FR) & UART_RXFE) != 0)
        {
          break;
        }
      (void)getreg32(rx->base + UART_DR);
      putreg32(0, rx->base + UART_ECR);
    }

  int ret = (getreg32(rx->base + UART_FR) & UART_RXFE) != 0 ? 0 : -EIO;
  if (ret == 0)
    {
      rx->head = 0;
      rx->tail = 0;
      rx->error = 0;
      rx->error_mask = 0;
    }
  ARM64_DSB();
  leave_critical_section(flags);
  return ret;
}

int pl011_rx_interrupt(struct pl011_rx_s *rx)
{
  unsigned int count;
  unsigned int next;
  uint32_t value;
  int was_ready;
  int ret;

  if (rx == NULL || rx->base == 0 || rx->notify == NULL)
    {
      return -EINVAL;
    }

  rx->interrupts++;
  was_ready = pl011_rx_ready(rx);
  putreg32(UART_RTIM, rx->base + UART_ICR);
  for (count = 0; count < UART_IRQ_BUDGET; count++)
    {
      if ((getreg32(rx->base + UART_FR) & UART_RXFE) != 0)
        {
          break;
        }

      value = getreg32(rx->base + UART_DR);
      if ((value & UART_DR_ERROR) != 0)
        {
          rx->errors++;
          if ((value & UART_DR_FE) != 0)
            {
              rx->frame_errors++;
            }
          if ((value & UART_DR_PE) != 0)
            {
              rx->parity_errors++;
            }
          if ((value & UART_DR_BE) != 0)
            {
              rx->break_errors++;
            }
          if ((value & UART_DR_OE) != 0)
            {
              rx->overrun_errors++;
            }
          rx->error = rx->error != 0 ? rx->error : -EIO;
          if ((value & UART_DR_FE) != 0)
            {
              rx->error_mask |= PL011_RX_ERROR_FRAME;
            }
          if ((value & UART_DR_PE) != 0)
            {
              rx->error_mask |= PL011_RX_ERROR_PARITY;
            }
          if ((value & UART_DR_BE) != 0)
            {
              rx->error_mask |= PL011_RX_ERROR_BREAK;
            }
          if ((value & UART_DR_OE) != 0)
            {
              rx->error_mask |= PL011_RX_ERROR_OVERRUN;
            }
          putreg32(0, rx->base + UART_ECR);
          continue;
        }

      next = (rx->head + 1u) % PL011_RX_CAPACITY;
      if (next == rx->tail)
        {
          rx->overflow++;
          rx->error = rx->error != 0 ? rx->error : -EOVERFLOW;
          continue;
        }

      rx->buffer[rx->head] = value;
      rx->head = next;
      rx->received++;
    }

  if (count == UART_IRQ_BUDGET)
    {
      rx->budget_exits++;
    }

  if (!was_ready && pl011_rx_ready(rx))
    {
      ret = rx->notify(rx->arg);
      if (ret < 0)
        {
          rx->error = ret;
          (void)pl011_rx_disable(rx);
          return ret;
        }
    }

  return 0;
}
