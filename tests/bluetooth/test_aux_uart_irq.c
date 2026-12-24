/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "drivers/serial/bcm2835_aux_uart.h"

#define IO 0x00u
#define IER 0x04u
#define IIR 0x08u
#define LCR 0x0cu
#define MCR 0x10u
#define LSR 0x14u
#define MSR 0x18u
#define CNTL 0x20u
#define BAUD 0x28u

struct model_s
{
  uint32_t regs[0x30 / 4];
  uint32_t rx[64];
  unsigned int rx_count;
  unsigned int rx_pos;
  uint32_t lsr;
  uint32_t msr;
  uint32_t iir;
  unsigned int reads;
  unsigned int writes;
  int fail_read;
  int fail_write;
};

static struct model_s model;
static unsigned int notifications;
static int notify_error;

bool up_interrupt_context(void)
{
  return false;
}

irqstate_t up_irq_save(void)
{
  return 0;
}

void up_irq_restore(irqstate_t flags)
{
  (void)flags;
}

static int mread(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &model && value != NULL && offset < 0x30 &&
         (offset & 3u) == 0);
  model.reads++;
  if ((int)offset == model.fail_read)
    {
      return -EIO;
    }
  if (offset == IO)
    {
      assert(model.rx_pos < model.rx_count);
      *value = model.rx[model.rx_pos++];
      if (model.rx_pos == model.rx_count)
        {
          model.rx_pos = 0;
          model.rx_count = 0;
          model.lsr &= ~0x01u;
        }
      return 0;
    }
  if (offset == LSR)
    {
      *value = model.lsr;
      return 0;
    }
  if (offset == IIR)
    {
      *value = model.iir;
      return 0;
    }
  if (offset == MSR)
    {
      *value = model.msr;
      return 0;
    }
  *value = model.regs[offset / 4];
  return 0;
}

static int mwrite(void *context, unsigned int offset, uint32_t value)
{
  assert(context == &model && offset < 0x30 && (offset & 3u) == 0);
  model.writes++;
  if ((int)offset == model.fail_write)
    {
      return -EIO;
    }
  model.regs[offset / 4] = value;
  return 0;
}

static void mbarrier(void *context)
{
  assert(context == &model);
}

static uint64_t mnow(void *context)
{
  assert(context == &model);
  return 0;
}

static void mrelax(void *context)
{
  assert(context == &model);
}

static int notify(void *argument)
{
  assert(argument == &model);
  notifications++;
  return notify_error;
}

static struct bcm2835_aux_uart_ops_s ops =
  {
    mread, mwrite, mbarrier, mnow, mrelax, &model
  };

static void reset(void)
{
  memset(&model, 0, sizeof(model));
  memset(&notifications, 0, sizeof(notifications));
  notify_error = 0;
  model.regs[IER / 4] = 0;
  model.regs[LCR / 4] = 3;
  model.regs[BAUD / 4] = 0x1234;
  model.lsr = 0x60;
  model.msr = 0x10;
  model.iir = 0xc1;
  model.fail_read = -1;
  model.fail_write = -1;
}

static void push(const unsigned char *bytes, unsigned int count)
{
  assert(model.rx_count == 0 && count <= sizeof(model.rx) / sizeof(model.rx[0]));
  for (unsigned int i = 0; i < count; i++)
    {
      model.rx[i] = bytes[i];
    }
  model.rx_count = count;
  model.rx_pos = 0;
  model.lsr |= 0x01u;
}

int main(void)
{
  struct bcm2835_aux_uart_s uart;
  unsigned char bytes[16];
  unsigned char byte;

  reset();
  memset(&uart, 0, sizeof(uart));
  assert(bcm2835_aux_uart_initialize(&uart, &ops, 48000000) == 0);
  assert(bcm2835_aux_uart_configure(&uart, 230400, false) == 0);
  assert(bcm2835_aux_uart_rx_prepare(&uart, notify, &model) == 0);
  assert(!uart.rx_enabled && model.regs[IER / 4] == 0);

  /* Enable sets only RX; TX stays off and reads back verified. */
  assert(bcm2835_aux_uart_rx_enable(&uart) == 0);
  assert(uart.rx_enabled && model.regs[IER / 4] == 1);
  assert(bcm2835_aux_uart_rx_enable(&uart) == 0);
  assert(model.regs[IER / 4] == 1);
  assert(bcm2835_aux_uart_read(&uart, bytes, 1, 100) == -EBUSY);

  /* No-pending IIR is a no-op; RX IIR with FIFO data drains and notifies. */
  model.iir = 0xc1;
  assert(bcm2835_aux_uart_rx_interrupt(&uart) == 0);
  assert(notifications == 0 && !bcm2835_aux_uart_rx_ready(&uart));
  /* rx_pending is read-only and mirrors the IIR RX id. */
  assert(bcm2835_aux_uart_rx_pending(NULL) == -EINVAL);
  assert(bcm2835_aux_uart_rx_pending(&uart) == 0);
  model.iir = 0xc4;
  assert(bcm2835_aux_uart_rx_pending(&uart) == 1);
  model.iir = 0xc2;
  assert(bcm2835_aux_uart_rx_pending(&uart) == 0);
  model.iir = 0xc4;
  model.lsr = 0x61;
  for (unsigned int i = 0; i < 8; i++)
    {
      bytes[i] = (unsigned char)(0x40 + i);
    }
  push(bytes, 8);
  assert(bcm2835_aux_uart_rx_interrupt(&uart) == 0);
  assert(notifications == 1 && bcm2835_aux_uart_rx_ready(&uart));
  assert(model.regs[IER / 4] == 1);
  struct bcm2835_aux_uart_rx_counters_s counters;
  assert(bcm2835_aux_uart_rx_counters(NULL, &counters) == -EINVAL);
  assert(bcm2835_aux_uart_rx_counters(&uart, NULL) == -EINVAL);
  assert(bcm2835_aux_uart_rx_counters(&uart, &counters) == 0);
  assert(counters.received == 8 && counters.interrupts == 2 &&
         counters.overruns == 0 && counters.overflow == 0 &&
         counters.errors == 0);

  /* Good bytes pop in order; a second pass coalesces no duplicate notify. */
  for (unsigned int i = 0; i < 8; i++)
    {
      assert(bcm2835_aux_uart_rx_pop(&uart, &byte) == 1);
      assert(byte == (unsigned char)(0x40 + i));
    }
  assert(bcm2835_aux_uart_rx_pop(&uart, &byte) == -EAGAIN);
  assert(!bcm2835_aux_uart_rx_ready(&uart));
  model.lsr = 0x61;
  push(bytes, 8);
  assert(bcm2835_aux_uart_rx_interrupt(&uart) == 0);
  assert(notifications == 2);

  /* LSR error consumes the byte, latches -EIO without blocking good bytes. */
  model.lsr = 0x65;
  push(bytes, 1);
  model.lsr = 0x65;
  assert(bcm2835_aux_uart_rx_interrupt(&uart) == 0);
  assert(bcm2835_aux_uart_rx_error_pending(&uart) == -EIO);
  assert(bcm2835_aux_uart_rx_pop(&uart, &byte) == -EIO);
  assert(bcm2835_aux_uart_rx_error_pending(&uart) == 0);
  assert(bcm2835_aux_uart_rx_pop(&uart, &byte) == 1 && byte == 0x40);
  model.lsr = 0x61;

  /* Software ring overflow reports -EOVERFLOW and keeps existing bytes. */
  for (unsigned int round = 0; round < 8; round++)
    {
      model.lsr = 0x61;
      push(bytes, 8);
      assert(bcm2835_aux_uart_rx_interrupt(&uart) == 0);
    }
  assert(bcm2835_aux_uart_rx_pop(&uart, &byte) == -EOVERFLOW);
  unsigned int drained = 0;
  while (bcm2835_aux_uart_rx_pop(&uart, &byte) == 1)
    {
      drained++;
    }
  assert(drained > 0);

  /* Read error latches and masks RX; notify error also masks RX. */
  model.lsr = 0x61;
  push(bytes, 1);
  model.fail_read = LSR;
  assert(bcm2835_aux_uart_rx_interrupt(&uart) == -EIO);
  assert(!uart.rx_enabled && model.regs[IER / 4] == 0);
  assert(bcm2835_aux_uart_rx_error_pending(&uart) == -EIO);
  model.fail_read = -1;
  assert(bcm2835_aux_uart_recover(&uart) == 0);

  /* Restore returns the original register set after the IRQ path was used. */
  reset();
  memset(&uart, 0, sizeof(uart));
  assert(bcm2835_aux_uart_initialize(&uart, &ops, 48000000) == 0);
  assert(bcm2835_aux_uart_configure(&uart, 230400, true) == 0);
  assert(bcm2835_aux_uart_rx_prepare(&uart, notify, &model) == 0);
  assert(bcm2835_aux_uart_rx_enable(&uart) == 0);
  assert(bcm2835_aux_uart_stop(&uart) == 0);
  assert(model.regs[IER / 4] == 0 && !uart.rx_enabled);
  assert(bcm2835_aux_uart_restore(&uart) == 0);
  assert(model.regs[IER / 4] == 0 && model.regs[CNTL / 4] == 0 &&
         model.regs[LCR / 4] == 3 && model.regs[BAUD / 4] == 0x1234);
  assert(bcm2835_aux_uart_uninitialize(&uart) == 0);

  puts("BCM2835 AUX mini UART IRQ tests passed.");
  return 0;
}
