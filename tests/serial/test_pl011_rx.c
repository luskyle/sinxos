/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include "drivers/serial/pl011_rx.h"

#define BASE 0xfe201000u
static uint32_t fifo[1024];
static unsigned int produced;
static unsigned int consumed;
static uint32_t mask;
static unsigned int notifications;
static unsigned int clears;
static unsigned int error_clears;
static int notify_error;
static int stuck_fifo;

uint32_t getreg32(unsigned long address)
{
  assert(address >= BASE && address <= BASE + 0x44);
  if (address == BASE + 0x18)
    {
      return produced == consumed && !stuck_fifo ? 1u << 4 : 0;
    }

  if (address == BASE)
    {
      return stuck_fifo ? 's' : fifo[consumed++];
    }

  assert(address == BASE + 0x38);
  return mask;
}

void putreg32(uint32_t value, unsigned long address)
{
  if (address == BASE + 0x38)
    {
      mask = value;
    }
  else if (address == BASE + 0x44)
    {
      assert(value == (1u << 6) || value == 0x50u);
      clears++;
    }
  else
    {
      assert(address == BASE + 4 && value == 0);
      error_clears++;
    }
}

static int notify(void *arg)
{
  assert(arg == fifo);
  notifications++;
  return notify_error;
}

static void push(unsigned int count)
{
  unsigned int i;
  for (i = 0; i < count; i++)
    {
      assert(produced < 1024);
      fifo[produced++] = i & 0xffu;
    }
}

int main(void)
{
  struct pl011_rx_s rx;
  unsigned char byte = 0xaa;
  unsigned int i;

  assert(pl011_rx_prepare(NULL, BASE, notify, fifo) == -EINVAL);
  assert(pl011_rx_prepare(&rx, BASE + 1, notify, fifo) == -EINVAL);
  assert(pl011_rx_prepare(&rx, UINTPTR_MAX - 3, notify, fifo) == -EINVAL);
  assert(pl011_rx_prepare(&rx, BASE, NULL, fifo) == -EINVAL);
  mask = 1u << 5;
  assert(pl011_rx_prepare(&rx, BASE, notify, fifo) == -EBUSY);
  mask = 0;
  assert(pl011_rx_prepare(&rx, BASE, notify, fifo) == 0);
  assert(pl011_rx_enable(&rx) == 0 && mask == 0x50);
  struct pl011_rx_s no_rx = { 0 };
  struct pl011_rx_counters_s counts;
  assert(pl011_rx_counters(NULL, &counts) == -EINVAL);
  assert(pl011_rx_counters(&no_rx, &counts) == -EINVAL);
  assert(pl011_rx_counters(&rx, NULL) == -EINVAL);
  assert(pl011_rx_tx_mask(NULL, true) == -EINVAL);
  assert(pl011_rx_tx_mask(&no_rx, true) == -EINVAL);
  assert(pl011_rx_cts_mask(NULL, true) == -EINVAL);
  assert(pl011_rx_cts_mask(&no_rx, true) == -EINVAL);
  assert(pl011_rx_tx_mask(&rx, true) == 0 && mask == 0x70);
  assert(pl011_rx_cts_mask(&rx, true) == 0 && mask == 0x72);
  assert(pl011_rx_disable(&rx) == 0 && mask == 0x22);
  assert(pl011_rx_tx_mask(&rx, false) == 0 && mask == 0x02);
  assert(pl011_rx_cts_mask(&rx, false) == 0 && mask == 0);
  assert(pl011_rx_enable(&rx) == 0 && mask == 0x50);
  assert(pl011_rx_pop(&rx, &byte) == -EAGAIN && byte == 0xaa);
  assert(pl011_rx_interrupt(&rx) == 0 && notifications == 0);

  /* Coalesce notifications until empty, retain order across queue wrap. */

  for (i = 0; i < 10; i++)
    {
      unsigned int n;
      produced = consumed = 0;
      push(100);
      assert(pl011_rx_interrupt(&rx) == 0);
      assert(notifications == i + 1);
      for (n = 0; n < 100; n++)
        {
          assert(pl011_rx_pop(&rx, &byte) == 1 && byte == n);
        }
      assert(!pl011_rx_ready(&rx));
    }

  produced = consumed = 0;
  push(300);
  assert(pl011_rx_interrupt(&rx) == 0 && consumed == 256);
  assert(rx.budget_exits == 1);
  assert(pl011_rx_interrupt(&rx) == 0 && consumed == 300);
  assert(rx.overflow == 45);
  assert(pl011_rx_pop(&rx, &byte) == -EOVERFLOW);
  for (i = 0; i < 255; i++)
    {
      assert(pl011_rx_pop(&rx, &byte) == 1 && byte == i);
    }
  assert(!pl011_rx_ready(&rx));

  /* Bad hardware bytes are discarded and wake even an otherwise empty RX. */

  produced = 2;
  consumed = 0;
  fifo[0] = 0x100u | 0x200u | 0x400u | 0x800u | 'x';
  fifo[1] = 'y';
  assert(pl011_rx_interrupt(&rx) == 0 && rx.errors == 1);
  assert(error_clears == 1);
  uint32_t error_mask = 0;
  assert(pl011_rx_error_pending(&rx, &error_mask) == 0);
  assert(error_mask == (PL011_RX_ERROR_FRAME | PL011_RX_ERROR_PARITY |
                        PL011_RX_ERROR_BREAK | PL011_RX_ERROR_OVERRUN));
  assert(pl011_rx_error_drained(&rx) == -EBUSY);
  assert(pl011_rx_error_pending(&rx, &error_mask) == 0);
  assert(error_mask == (PL011_RX_ERROR_FRAME | PL011_RX_ERROR_PARITY |
                        PL011_RX_ERROR_BREAK | PL011_RX_ERROR_OVERRUN));
  assert(pl011_rx_error_drained(NULL) == -EINVAL);
  assert(pl011_rx_error_drained(&no_rx) == -EINVAL);
  assert(pl011_rx_error_take(NULL, PL011_RX_ERROR_BREAK) == -EINVAL);
  assert(pl011_rx_error_take(&no_rx, PL011_RX_ERROR_BREAK) == -EINVAL);
  assert(pl011_rx_error_take(&rx, PL011_RX_ERROR_BREAK) == -EBUSY);
  assert(pl011_rx_error_pending(&rx, &error_mask) == 0);
  assert(error_mask == (PL011_RX_ERROR_FRAME | PL011_RX_ERROR_PARITY |
                        PL011_RX_ERROR_BREAK | PL011_RX_ERROR_OVERRUN));
  assert(pl011_rx_error_pending(NULL, &error_mask) == -EINVAL);
  assert(pl011_rx_error_pending(&rx, NULL) == -EINVAL);
  assert(pl011_rx_counters(&rx, &counts) == 0 &&
         counts.rx == 1256u && counts.frame == 1u &&
         counts.parity == 1u && counts.brk == 1u &&
         counts.overrun == 1u && counts.buf_overrun == 45u);
  assert(pl011_rx_pop(&rx, &byte) == -EIO);
  assert(pl011_rx_error_pending(&rx, &error_mask) == 0 && error_mask == 0);
  assert(pl011_rx_error_drained(&rx) == -EBUSY);
  assert(pl011_rx_pop(&rx, &byte) == 1 && byte == 'y');
  assert(pl011_rx_error_drained(&rx) == 0);

  rx.head = rx.tail = 0;
  produced = 2;
  consumed = 0;
  fifo[0] = 0x400u | 'b';
  fifo[1] = 'c';
  assert(pl011_rx_interrupt(&rx) == 0);
  assert(pl011_rx_error_take(&rx, PL011_RX_ERROR_BREAK) == 0);
  assert(pl011_rx_error_pending(&rx, &error_mask) == 0 && error_mask == 0);
  assert(pl011_rx_error_take(&rx, PL011_RX_ERROR_BREAK) == -EBUSY);
  assert(pl011_rx_error_drained(&rx) == -EBUSY);
  assert(pl011_rx_pop(&rx, &byte) == 1 && byte == 'c');
  assert(pl011_rx_error_drained(&rx) == 0);

  /* Flush drains both queues atomically and reports a stuck FIFO. */

  struct pl011_rx_s empty = { 0 };
  assert(pl011_rx_flush(NULL) == -EINVAL);
  assert(pl011_rx_flush(&empty) == -EINVAL);
  produced = consumed = 0;
  push(5);
  rx.head = rx.tail = 7u;
  rx.error = -EIO;
  rx.error_mask = PL011_RX_ERROR_FRAME;
  assert(pl011_rx_flush(&rx) == 0 && consumed == 5 &&
         rx.head == 0 && rx.tail == 0 && rx.error == 0 &&
         rx.error_mask == 0 &&
         !pl011_rx_ready(&rx));
  assert(pl011_rx_counters(&rx, &counts) == 0 &&
         counts.rx == 1257u && counts.buf_overrun == 45u);
  rx.head = 1u;
  rx.tail = 0u;
  rx.error = -EOVERFLOW;
  rx.error_mask = PL011_RX_ERROR_OVERRUN;
  stuck_fifo = 1;
  assert(pl011_rx_flush(&rx) == -EIO && rx.head == 1u &&
         rx.tail == 0u && rx.error == -EOVERFLOW &&
         rx.error_mask == PL011_RX_ERROR_OVERRUN);
  stuck_fifo = 0;
  rx.head = rx.tail = 0;
  rx.error = 0;

  produced = consumed = 0;
  stuck_fifo = 1;
  assert(pl011_rx_interrupt(&rx) == 0);
  assert(rx.budget_exits == 2);
  stuck_fifo = 0;
  assert(pl011_rx_prepare(&rx, BASE, notify, fifo) == 0);
  notify_error = -EIO;
  push(1);
  assert(pl011_rx_enable(&rx) == 0);
  assert(pl011_rx_interrupt(&rx) == -EIO && mask == 0);
  assert(pl011_rx_pop(&rx, &byte) == -EIO);
  assert(pl011_rx_pop(&rx, &byte) == 1);
  assert(pl011_rx_disable(&rx) == 0);
  assert(clears >= 15);
  puts("PL011 bounded IRQ receive tests passed.");
  return 0;
}
