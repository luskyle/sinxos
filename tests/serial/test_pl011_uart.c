/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/serial/pl011_uart.h"

#define DR 0x00u
#define ECR 0x04u
#define FR 0x18u
#define IBRD 0x24u
#define FBRD 0x28u
#define LCR_H 0x2cu
#define CR 0x30u
#define IFLS 0x34u
#define IMSC 0x38u
#define DMACR 0x48u

#define FR_CTS (1u << 0)
#define FR_BUSY (1u << 3)
#define FR_RXFE (1u << 4)
#define FR_TXFF (1u << 5)
#define FR_RXFF (1u << 6)
#define FR_TXFE (1u << 7)
#define LCR_FEN (1u << 4)
#define LCR_BRK (1u << 0)
#define LCR_5N1 (LCR_FEN)
#define LCR_6E1 (LCR_6 | LCR_PEN | LCR_EPS | LCR_FEN)
#define LCR_7O2 (LCR_7 | LCR_PEN | LCR_STP2 | LCR_FEN)
#define LCR_8E2S (LCR_8 | LCR_PEN | LCR_EPS | LCR_STP2 | LCR_SPS | LCR_FEN)
#define LCR_5  (0u << 5)
#define LCR_6  (1u << 5)
#define LCR_7  (2u << 5)
#define LCR_8  (3u << 5)
#define LCR_PEN  (1u << 1)
#define LCR_EPS  (1u << 2)
#define LCR_STP2 (1u << 3)
#define LCR_SPS  (1u << 7)
#define CR_UARTEN (1u << 0)
#define CR_TXE (1u << 8)
#define CR_RXE (1u << 9)
#define CR_RTS (1u << 11)
#define CR_RTSEN (1u << 14)
#define CR_CTSEN (1u << 15)

#define CAPACITY 32u
#define LOG_CAPACITY 256u
#define TRACE_CAPACITY 4096u

struct trace_entry_s
{
  unsigned int offset;
  uint32_t value;
};

struct model_s
{
  uint32_t regs[0x4c / 4];
  uint32_t rx[CAPACITY];
  uint8_t tx[CAPACITY];
  uint8_t transmitted[LOG_CAPACITY];
  struct trace_entry_s trace[TRACE_CAPACITY];
  unsigned int rx_count;
  unsigned int tx_count;
  unsigned int transmitted_count;
  unsigned int trace_count;
  unsigned int reads;
  unsigned int writes;
  unsigned int barriers;
  unsigned int relaxes;
  unsigned int fen_edges;
  unsigned int ecr_writes;
  uint64_t now;
  unsigned int relax_step;
  unsigned int unblock_after_relax;
  int time_mode; /* 0 forward, 1 frozen, 2 reversed. */
  int fail_read_offset;
  int fail_read_count;
  int fail_read_positive;
  int fail_write_offset;
  int fail_write_count;
  int ignore_write_offset;
  int ignore_write_count;
  uint32_t rsr;
  uint32_t extra_fr_bits;
  bool cts;
  bool force_busy;
  bool block_tx_space;
  bool hold_tx;
  bool interrupt;
};

static struct model_s model;

static void model_reset(void)
{
  memset(&model, 0, sizeof(model));
  model.regs[IBRD / 4] = 26;
  model.regs[FBRD / 4] = 3;
  model.regs[LCR_H / 4] = 0x60;
  model.regs[CR / 4] = 0x1000;
  model.regs[IFLS / 4] = 0x12;
  model.now = 100;
  model.relax_step = 1;
  model.time_mode = 0;
  model.fail_read_offset = -1;
  model.fail_write_offset = -1;
  model.ignore_write_offset = -1;
  model.cts = true;
}

static void model_originals(void)
{
  assert(model.regs[IBRD / 4] == 26);
  assert(model.regs[FBRD / 4] == 3);
  assert(model.regs[LCR_H / 4] == 0x60);
  assert(model.regs[CR / 4] == 0x1000);
  assert(model.regs[IFLS / 4] == 0x12);
  assert(model.regs[IMSC / 4] == 0);
  assert(model.regs[DMACR / 4] == 0);
  assert(model.rx_count == 0 && model.tx_count == 0);
  assert(model.rsr == 0);
}

static void push_rx(uint32_t word)
{
  assert(model.rx_count < CAPACITY);
  model.rx[model.rx_count++] = word;
}

static void push_pending_tx(uint8_t byte)
{
  assert(model.tx_count < CAPACITY);
  model.tx[model.tx_count++] = byte;
}

static void pump_tx(void)
{
  uint32_t cr = model.regs[CR / 4];
  if (model.hold_tx || model.block_tx_space ||
      (cr & (CR_UARTEN | CR_TXE)) != (CR_UARTEN | CR_TXE))
    {
      return;
    }
  while (model.tx_count != 0)
    {
      assert(model.transmitted_count < LOG_CAPACITY);
      model.transmitted[model.transmitted_count++] = model.tx[0];
      memmove(model.tx, model.tx + 1, --model.tx_count);
    }
}

static bool consume_failure(int *offset, int *count, unsigned int reg)
{
  if (*count == 0 || *offset != (int)reg)
    {
      return false;
    }
  if (*count > 0)
    {
      (*count)--;
    }
  return true;
}

static uint32_t model_frame(void)
{
  uint32_t frame = model.extra_fr_bits;
  if (model.cts)
    {
      frame |= FR_CTS;
    }
  if (model.force_busy || model.tx_count != 0)
    {
      frame |= FR_BUSY;
    }
  if (model.rx_count == 0)
    {
      frame |= FR_RXFE;
    }
  if (model.block_tx_space || model.tx_count >= CAPACITY)
    {
      frame |= FR_TXFF;
    }
  if (model.rx_count >= CAPACITY)
    {
      frame |= FR_RXFF;
    }
  if (model.tx_count == 0)
    {
      frame |= FR_TXFE;
    }
  return frame;
}

bool up_interrupt_context(void)
{
  return model.interrupt;
}

static int mread(void *context, unsigned int offset, uint32_t *value)
{
  assert(context == &model && value != NULL);
  assert(offset <= DMACR && (offset & 3u) == 0);
  model.reads++;
  if (consume_failure(&model.fail_read_offset, &model.fail_read_count,
                      offset))
    {
      return model.fail_read_positive ? 1 : -EIO;
    }

  if (offset == DR)
    {
      assert(model.rx_count != 0);
      *value = model.rx[0];
      if ((*value & 0x0f00u) != 0)
        {
          model.rsr |= (*value >> 8) & 0x0fu;
        }
      memmove(model.rx, model.rx + 1,
              --model.rx_count * sizeof(model.rx[0]));
    }
  else if (offset == ECR)
    {
      *value = model.rsr;
    }
  else if (offset == FR)
    {
      pump_tx();
      *value = model_frame();
    }
  else
    {
      *value = model.regs[offset / 4];
    }
  return 0;
}

static int mwrite(void *context, unsigned int offset, uint32_t value)
{
  assert(context == &model);
  assert(offset <= DMACR && (offset & 3u) == 0);
  model.writes++;
  if (consume_failure(&model.fail_write_offset, &model.fail_write_count,
                      offset))
    {
      return -EIO;
    }
  if (consume_failure(&model.ignore_write_offset,
                      &model.ignore_write_count, offset))
    {
      return 0;
    }

  assert(model.trace_count < TRACE_CAPACITY);
  model.trace[model.trace_count++] =
    (struct trace_entry_s){ .offset = offset, .value = value };

  if (offset == DR)
    {
      uint32_t cr = model.regs[CR / 4];
      assert((cr & (CR_UARTEN | CR_TXE)) == (CR_UARTEN | CR_TXE));
      assert(!model.block_tx_space && model.tx_count < CAPACITY);
      assert(!(cr & CR_CTSEN) || model.cts);
      push_pending_tx((uint8_t)value);
    }
  else if (offset == ECR)
    {
      assert(value == 0);
      model.rsr = 0;
      model.ecr_writes++;
    }
  else
    {
      if (offset == LCR_H &&
          ((model.regs[LCR_H / 4] ^ value) & LCR_FEN) != 0)
        {
          model.fen_edges++;
          model.tx_count = 0;
          model.rx_count = 0;
          model.block_tx_space = false;
        }
      model.regs[offset / 4] = value;
    }
  return 0;
}

static void mbarrier(void *context)
{
  assert(context == &model);
  model.barriers++;
}

static uint64_t mnow(void *context)
{
  assert(context == &model);
  return model.now;
}

static void mrelax(void *context)
{
  assert(context == &model);
  model.relaxes++;
  if (model.unblock_after_relax != 0 &&
      --model.unblock_after_relax == 0)
    {
      model.block_tx_space = false;
    }
  if (model.time_mode == 0)
    {
      model.now += model.relax_step;
    }
  else if (model.time_mode == 2 && model.now != 0)
    {
      model.now--;
    }
}

static const struct pl011_uart_ops_s g_ops =
{
  mread, mwrite, mbarrier, mnow, mrelax, &model
};

static void initialize(struct pl011_uart_s *uart)
{
  memset(uart, 0, sizeof(*uart));
  assert(pl011_uart_initialize(uart, &g_ops, 48000000u) == 0);
}

static void setup(struct pl011_uart_s *uart, bool flow_control)
{
  model_reset();
  initialize(uart);
  assert(pl011_uart_configure(uart, 115200u, flow_control) == 0);
}

static void test_divisor(void)
{
  uint32_t ibrd = 0, fbrd = 0, actual = 0;
  assert(pl011_uart_divisor(0, 115200, &ibrd, &fbrd, &actual) == -EINVAL);
  assert(pl011_uart_divisor(48000000, 0, &ibrd, &fbrd, &actual) == -EINVAL);
  assert(pl011_uart_divisor(48000000, 115200, NULL, &fbrd, &actual) ==
         -EINVAL);
  assert(pl011_uart_divisor(48000000, 115200, &ibrd, NULL, &actual) ==
         -EINVAL);
  assert(pl011_uart_divisor(48000000, 115200, &ibrd, &fbrd, NULL) ==
         -EINVAL);

  assert(pl011_uart_divisor(48000000u, 115200u, &ibrd, &fbrd, &actual) ==
         0);
  assert(ibrd == 26 && fbrd == 3 && actual == 115176);
  assert(pl011_uart_divisor(1843200u, 115200u, &ibrd, &fbrd, &actual) == 0);
  assert(ibrd == 1 && fbrd == 0 && actual == 115200);

  /* The nearest 1/64 fraction rounds to 64 and must carry into IBRD. */
  assert(pl011_uart_divisor(4080u, 128u, &ibrd, &fbrd, &actual) == 0);
  assert(ibrd == 2 && fbrd == 0 && actual == 127);
  assert(pl011_uart_divisor(1048560u, 1u, &ibrd, &fbrd, &actual) == 0);
  assert(ibrd == 65535 && fbrd == 0 && actual == 1);
  assert(pl011_uart_divisor(1048576u, 1u, &ibrd, &fbrd, &actual) ==
         -ERANGE);
  assert(pl011_uart_divisor(1000u, 1000000u, &ibrd, &fbrd, &actual) ==
         -ERANGE);
  assert(pl011_uart_divisor(UINT32_MAX, 1u, &ibrd, &fbrd, &actual) ==
         -ERANGE);
}

static void init_rejected(void)
{
  struct pl011_uart_s uart;
  memset(&uart, 0, sizeof(uart));
  int ret = pl011_uart_initialize(&uart, &g_ops, 48000000u);
  assert(ret < 0 && uart.identity == NULL && !uart.ready);
  assert(model.writes == 0);
}

static void test_initialize(void)
{
  struct pl011_uart_s uart;
  struct pl011_uart_ops_s bad = g_ops;
  uint32_t saved_ibrd = 0x01010101u, saved_fbrd = 0x02020202u;
  uint32_t saved_actual = 0x03030303u;
  uint32_t ibrd = saved_ibrd, fbrd = saved_fbrd, actual = saved_actual;

  model_reset();
  model.interrupt = true;
  memset(&uart, 0, sizeof(uart));
  assert(pl011_uart_initialize(&uart, &g_ops, 48000000u) == -EPERM);
  assert(model.reads == 0 && model.writes == 0);
  model.interrupt = false;

  assert(pl011_uart_divisor(0, 115200, &ibrd, &fbrd, &actual) == -EINVAL);
  assert(ibrd == saved_ibrd && fbrd == saved_fbrd && actual == saved_actual);
  assert(pl011_uart_initialize(NULL, &g_ops, 48000000u) == -EINVAL);
  assert(pl011_uart_initialize(&uart, NULL, 48000000u) == -EINVAL);
  assert(pl011_uart_initialize(&uart, &g_ops, 0) == -EINVAL);
  bad.read = NULL;
  assert(pl011_uart_initialize(&uart, &bad, 48000000u) == -EINVAL);
  bad = g_ops;
  bad.write = NULL;
  assert(pl011_uart_initialize(&uart, &bad, 48000000u) == -EINVAL);
  bad = g_ops;
  bad.barrier = NULL;
  assert(pl011_uart_initialize(&uart, &bad, 48000000u) == -EINVAL);
  bad = g_ops;
  bad.now_us = NULL;
  assert(pl011_uart_initialize(&uart, &bad, 48000000u) == -EINVAL);
  bad = g_ops;
  bad.relax = NULL;
  assert(pl011_uart_initialize(&uart, &bad, 48000000u) == -EINVAL);
  assert(model.reads == 0 && model.writes == 0);

  initialize(&uart);
  assert(model.writes == 0 && uart.ready && uart.identity == &uart);
  assert(uart.original_ibrd == 26 && uart.original_fbrd == 3 &&
         uart.original_lcr_h == 0x60 && uart.original_cr == 0x1000 &&
         uart.original_ifls == 0x12);
  assert(pl011_uart_initialize(&uart, &g_ops, 48000000u) == -EBUSY);

  model_reset(); model.regs[IBRD / 4] = 0x10026u; init_rejected();
  model_reset(); model.regs[FBRD / 4] = 0x40u; init_rejected();
  model_reset(); model.regs[LCR_H / 4] = 0x160u; init_rejected();
  model_reset(); model.regs[CR / 4] = 0x1008u; init_rejected();
  model_reset(); model.regs[IFLS / 4] = 0x52u; init_rejected();
  model_reset(); model.extra_fr_bits = 1u << 9; init_rejected();
  model_reset(); model.regs[CR / 4] |= CR_UARTEN; init_rejected();
  model_reset(); model.regs[CR / 4] |= CR_TXE; init_rejected();
  model_reset(); model.regs[CR / 4] |= CR_RXE; init_rejected();
  model_reset(); model.regs[LCR_H / 4] |= 1u; init_rejected();
  model_reset(); model.regs[IMSC / 4] = 1u; init_rejected();
  model_reset(); model.regs[DMACR / 4] = 1u; init_rejected();
  model_reset(); model.rsr = 1u; init_rejected();
  model_reset(); model.force_busy = true; init_rejected();
  model_reset(); push_rx('r'); init_rejected();
  model_reset(); push_pending_tx('t'); init_rejected();
  model_reset(); model.extra_fr_bits = FR_RXFF; init_rejected();
  model_reset(); model.extra_fr_bits = FR_TXFF; init_rejected();

  model_reset();
  model.fail_read_offset = IBRD;
  model.fail_read_count = 1;
  init_rejected();
  model_reset();
  model.fail_read_offset = IBRD;
  model.fail_read_count = 1;
  model.fail_read_positive = 1;
  init_rejected();
}

static void test_configure_stop_restore(void)
{
  struct pl011_uart_s uart;
  uint32_t tx_only = 0;
  unsigned int start_trace, start_edges;
  uint8_t tx[] = { 'H', 'i', '!' };
  uint8_t rx[3] = { 0 };
  const uint8_t received[] = { 'x', 'y', 'z' };
  unsigned int ifls_trace = 0, cr_trace = 0;

  model_reset();
  initialize(&uart);
  assert(pl011_uart_configure(&uart, 0, false) == -EINVAL);
  tx_only = 48000000u / 12u;
  assert(pl011_uart_configure(&uart, tx_only, false) == -ERANGE);
  assert(model.writes == 0 && !uart.fault);
  assert(pl011_uart_configure(&uart, 115200, false) == 0);
  assert(uart.active && !uart.fault && uart.flow_control == false);
  assert(uart.ibrd_reg == 26 && uart.fbrd_reg == 3 &&
         uart.actual_baud_hz == 115176 && uart.baud_hz == 115200);
  assert(model.regs[IBRD / 4] == 26 && model.regs[FBRD / 4] == 3);
  assert(model.regs[LCR_H / 4] == 0x70);
  assert(model.regs[CR / 4] == 0x301);
  assert(model.regs[IFLS / 4] == 0x12);
  assert(pl011_uart_configure(&uart, 230400, false) == -EBUSY);

  assert(pl011_uart_write(&uart, tx, sizeof(tx), 1000) == 0);
  assert(model.transmitted_count == sizeof(tx));
  assert(memcmp(model.transmitted, tx, sizeof(tx)) == 0);
  for (size_t i = 0; i < sizeof(received); i++)
    {
      push_rx(received[i]);
    }
  assert(pl011_uart_read(&uart, rx, sizeof(rx), 1000) == 0);
  assert(memcmp(rx, received, sizeof(rx)) == 0 && model.rx_count == 0);
  assert(pl011_uart_flush(&uart, 1000) == 0);

  assert(pl011_uart_write(&uart, NULL, 1, 1000) == -EINVAL);
  assert(pl011_uart_write(&uart, tx, 0, 1000) == -EINVAL);
  assert(pl011_uart_write(&uart, tx, 1, 0) == -EINVAL);
  assert(pl011_uart_write(&uart, tx, 1, 1000001) == -EINVAL);
  assert(pl011_uart_read(&uart, NULL, 1, 1000) == -EINVAL);
  assert(pl011_uart_read(&uart, rx, 0, 1000) == -EINVAL);
  assert(pl011_uart_read(&uart, rx, 1, 0) == -EINVAL);
  assert(pl011_uart_read(&uart, rx, 1, 1000001) == -EINVAL);
  assert(pl011_uart_flush(&uart, 0) == -EINVAL);
  assert(pl011_uart_flush(&uart, 1000001) == -EINVAL);
  assert(!uart.fault);

  push_rx(0x55u);
  push_pending_tx(0x66u);
  start_trace = model.trace_count;
  start_edges = model.fen_edges;
  unsigned int transmitted_before = model.transmitted_count;
  assert(pl011_uart_stop(&uart) == 0);
  assert(!uart.active && !uart.fault && uart.current_cr == 0);
  assert(model.regs[CR / 4] == 0);
  assert(model.regs[IBRD / 4] == 26 && model.regs[FBRD / 4] == 3);
  assert(model.regs[LCR_H / 4] == 0x70);
  assert(model.rx_count == 0 && model.tx_count == 0);
  assert(model.fen_edges >= start_edges + 2u);
  assert(model.transmitted_count == transmitted_before);
  assert(model.trace[start_trace].offset == CR &&
         model.trace[start_trace].value == 0);
  assert(pl011_uart_stop(&uart) == 0);

  assert(pl011_uart_configure(&uart, 230400, true) == 0);
  assert(model.regs[CR / 4] == 0xc301);
  assert(pl011_uart_stop(&uart) == 0);
  assert(pl011_uart_restore(&uart) == 0);
  model_originals();
  assert(!uart.active && !uart.fault);

  for (unsigned int i = 0; i < model.trace_count; i++)
    {
      if (model.trace[i].offset == IFLS)
        {
          ifls_trace = i;
        }
      if (model.trace[i].offset == CR)
        {
          cr_trace = i;
        }
    }
  assert(ifls_trace != 0 && cr_trace > ifls_trace);
  assert(model.trace[cr_trace].value == 0x1000);

  model_reset();
  initialize(&uart);
  assert(pl011_uart_uninitialize(&uart) == 0);
  assert(!uart.ready && uart.identity == NULL);
}

static void test_deadlines_and_budget(void)
{
  struct pl011_uart_s uart;
  uint8_t byte = 'a';
  uint8_t rx[4];
  unsigned int before;

  setup(&uart, false);
  model.block_tx_space = true;
  model.now = 100;
  before = model.relaxes;
  assert(pl011_uart_write(&uart, &byte, 1, 5) == -ETIMEDOUT);
  assert(model.relaxes - before == 5u);
  assert(uart.fault && !uart.active && model.regs[CR / 4] == 0);
  assert(model.transmitted_count == 0 && model.rx_count == 0 &&
         model.tx_count == 0);
  assert(pl011_uart_recover(&uart) == 0);
  model_originals();

  setup(&uart, false);
  model.block_tx_space = true;
  model.unblock_after_relax = 1;
  model.relax_step = 5;
  model.now = 100;
  assert(pl011_uart_write(&uart, &byte, 1, 5) == -ETIMEDOUT);
  assert(model.tx_count == 0 && model.transmitted_count == 0 && uart.fault);
  assert(pl011_uart_recover(&uart) == 0);

  setup(&uart, false);
  model.block_tx_space = true;
  model.time_mode = 1;
  before = model.relaxes;
  assert(pl011_uart_write(&uart, &byte, 1, 1) == -ETIMEDOUT);
  assert(model.relaxes - before == 1025u);
  assert(pl011_uart_recover(&uart) == 0);

  setup(&uart, false);
  model.block_tx_space = true;
  model.time_mode = 2;
  before = model.relaxes;
  assert(pl011_uart_write(&uart, &byte, 1, 100) == -ETIMEDOUT);
  assert(model.relaxes - before == 1u);
  assert(pl011_uart_recover(&uart) == 0);

  setup(&uart, false);
  model.hold_tx = true;
  push_pending_tx('p');
  model.now = 500;
  before = model.relaxes;
  assert(pl011_uart_flush(&uart, 8) == -ETIMEDOUT);
  assert(model.relaxes - before == 8u);
  assert(uart.fault && model.tx_count == 0);
  assert(pl011_uart_recover(&uart) == 0);
  model_originals();

  setup(&uart, false);
  memset(rx, 0xaa, sizeof(rx));
  model.now = 1000;
  assert(pl011_uart_read(&uart, rx, sizeof(rx), 6) == -ETIMEDOUT);
  for (size_t i = 0; i < sizeof(rx); i++)
    {
      assert(rx[i] == 0);
    }
  assert(uart.fault && model.regs[CR / 4] == 0);
}

static void test_flow_control(void)
{
  struct pl011_uart_s uart;
  uint8_t byte = 'F';
  uint8_t received = 0;

  setup(&uart, true);
  assert(model.regs[CR / 4] == 0xc301);
  model.cts = false;
  assert(pl011_uart_write(&uart, &byte, 1, 20) == -ETIMEDOUT);
  assert(uart.fault && model.transmitted_count == 0);
  assert(model.regs[CR / 4] == 0);
  assert(pl011_uart_recover(&uart) == 0);
  model_originals();

  assert(pl011_uart_configure(&uart, 115200, true) == 0);
  model.cts = false;
  push_rx('R');
  assert(pl011_uart_read(&uart, &received, 1, 20) == 0);
  assert(received == 'R' && !uart.fault);
  model.cts = true;
  assert(pl011_uart_write(&uart, &byte, 1, 20) == 0);
  assert(model.transmitted_count == 1 && model.transmitted[0] == 'F');
}

static void test_receive_errors(void)
{
  const uint32_t errors[] = { 0x800u, 0x400u, 0x200u, 0x100u };
  struct pl011_uart_s uart;
  uint8_t buffer[4];

  for (size_t i = 0; i < sizeof(errors) / sizeof(errors[0]); i++)
    {
      setup(&uart, false);
      push_rx('a');
      push_rx(errors[i] | 'b');
      push_rx('c');
      memset(buffer, 0xaa, sizeof(buffer));
      unsigned int clears = model.ecr_writes;
      assert(pl011_uart_read(&uart, buffer, sizeof(buffer), 100) == -EIO);
      for (size_t j = 0; j < sizeof(buffer); j++)
        {
          assert(buffer[j] == 0);
        }
      assert(model.ecr_writes == clears + 1u && model.rsr == 0);
      assert(uart.fault && !uart.active && model.regs[CR / 4] == 0);
      assert(model.rx_count == 0 && model.tx_count == 0);
    }
}

static void test_io_faults_and_cleanup(void)
{
  struct pl011_uart_s uart;
  uint8_t byte = 'q';
  uint8_t rx[2] = { 0 };

  setup(&uart, false);
  model.fail_write_offset = DR;
  model.fail_write_count = 1;
  assert(pl011_uart_write(&uart, &byte, 1, 100) == -EIO);
  assert(uart.fault && !uart.active && model.regs[CR / 4] == 0);
  assert(model.tx_count == 0 && model.transmitted_count == 0);
  assert(pl011_uart_recover(&uart) == 0);
  model_originals();

  setup(&uart, false);
  push_rx('t');
  model.fail_read_offset = DR;
  model.fail_read_count = 1;
  memset(rx, 0xaa, sizeof(rx));
  assert(pl011_uart_read(&uart, rx, sizeof(rx), 100) == -EIO);
  assert(rx[0] == 0 && rx[1] == 0);
  assert(uart.fault && model.rx_count == 0 && model.regs[CR / 4] == 0);
  assert(pl011_uart_recover(&uart) == 0);

  setup(&uart, false);
  model.fail_write_offset = DR;
  model.fail_write_count = 1;
  model.ignore_write_offset = CR;
  model.ignore_write_count = 1;
  assert(pl011_uart_write(&uart, &byte, 1, 100) == -EUCLEAN);
  assert(uart.fault && uart.active);
  model.ignore_write_offset = -1;
  assert(pl011_uart_recover(&uart) == 0);
  model_originals();
  assert(!uart.fault && !uart.active);

  model_reset();
  initialize(&uart);
  model.ignore_write_offset = IBRD;
  model.ignore_write_count = 1;
  assert(pl011_uart_configure(&uart, 230400, false) == -EIO);
  assert(uart.fault && !uart.active);
  model_originals();
  assert(pl011_uart_configure(&uart, 115200, false) == -EUCLEAN);
  assert(pl011_uart_restore(&uart) == -EUCLEAN);
  assert(pl011_uart_recover(&uart) == 0 && !uart.fault);
  assert(pl011_uart_configure(&uart, 115200, false) == 0);

  model_reset();
  initialize(&uart);
  model.fail_write_offset = FBRD;
  model.fail_write_count = 2;
  assert(pl011_uart_configure(&uart, 230400, false) == -EUCLEAN);
  assert(uart.fault);
  model.fail_write_offset = -1;
  assert(pl011_uart_recover(&uart) == 0);
  model_originals();

  model_reset();
  initialize(&uart);
  model.fail_write_offset = CR;
  model.fail_write_count = 1;
  assert(pl011_uart_configure(&uart, 115200, false) == -EIO);
  assert(uart.fault);
  model_originals();
}

static void test_drift_recovery_and_lifecycle(void)
{
  struct pl011_uart_s uart;
  unsigned int before;

  setup(&uart, false);
  assert(pl011_uart_stop(&uart) == 0);
  model.regs[IFLS / 4] = 0x2a;
  assert(pl011_uart_restore(&uart) == -EUCLEAN);
  assert(uart.fault && model.regs[IFLS / 4] == 0x2a);
  assert(pl011_uart_recover(&uart) == 0 && !uart.fault);
  model_originals();

  setup(&uart, false);
  push_rx('x');
  push_pending_tx('y');
  assert(pl011_uart_stop(&uart) == 0);
  assert(pl011_uart_uninitialize(&uart) == -EUCLEAN && !uart.fault);
  assert(pl011_uart_restore(&uart) == 0);
  model_originals();
  assert(pl011_uart_uninitialize(&uart) == 0 && !uart.ready);

  setup(&uart, false);
  assert(pl011_uart_uninitialize(&uart) == -EBUSY && !uart.fault);
  assert(pl011_uart_recover(&uart) == 0);
  model_originals();
  assert(pl011_uart_uninitialize(&uart) == 0);

  model_reset();
  initialize(&uart);
  model.regs[IBRD / 4] = 77;
  assert(pl011_uart_uninitialize(&uart) == -EUCLEAN);
  assert(uart.fault && model.regs[IBRD / 4] == 77);
  assert(pl011_uart_recover(&uart) == 0);
  model_originals();
  assert(pl011_uart_uninitialize(&uart) == 0);

  setup(&uart, false);
  model.force_busy = true;
  before = model.relaxes;
  assert(pl011_uart_stop(&uart) == -EUCLEAN);
  assert(model.relaxes - before == 1024u && uart.fault);
  model.force_busy = false;
  assert(pl011_uart_recover(&uart) == 0);
  model_originals();
}

static void test_break_control(void)
{
  struct pl011_uart_s uart;
  uint8_t byte = 'x';

  setup(&uart, false);
  assert(pl011_uart_tx_ready(&uart) == 1);
  assert(pl011_uart_set_break(&uart, true) == 0);
  assert((uart.current_lcr_h & LCR_BRK) != 0 &&
         (model.regs[LCR_H / 4] & LCR_BRK) != 0);
  assert(pl011_uart_tx_ready(&uart) == 0);
  assert(pl011_uart_write_byte(&uart, byte) == -EAGAIN);
  assert(pl011_uart_flush(&uart, 100) == -EBUSY);
  assert(pl011_uart_write(&uart, &byte, 1, 100) == -EBUSY && !uart.fault);
  assert(pl011_uart_set_break(&uart, true) == 0);
  assert(pl011_uart_set_break(&uart, false) == 0 &&
         (uart.current_lcr_h & LCR_BRK) == 0 &&
         (model.regs[LCR_H / 4] & LCR_BRK) == 0);
  assert(pl011_uart_tx_ready(&uart) == 1 &&
         pl011_uart_write_byte(&uart, byte) == 0 &&
         pl011_uart_flush(&uart, 100) == 0);
  assert(pl011_uart_set_break(&uart, true) == 0);
  assert(pl011_uart_stop(&uart) == 0 &&
         (uart.current_lcr_h & LCR_BRK) == 0 &&
         (model.regs[LCR_H / 4] & LCR_BRK) == 0);
  assert(pl011_uart_restore(&uart) == 0);
  model_originals();

  setup(&uart, false);
  model.fail_write_offset = LCR_H;
  model.fail_write_count = 1;
  assert(pl011_uart_set_break(&uart, true) == -EIO && uart.fault &&
         !uart.active);
  assert(pl011_uart_recover(&uart) == 0 && !uart.fault);
  model_originals();
  assert(pl011_uart_set_break(NULL, true) == -ENODEV);
}

static void test_modem_control(void)
{
  struct pl011_uart_s uart;
  struct pl011_uart_modem_s modem;
  unsigned int writes;

  model_reset();
  initialize(&uart);
  modem = (struct pl011_uart_modem_s){ true, true, false };
  assert(pl011_uart_modem_status(NULL, &modem) == -ENODEV);
  assert(pl011_uart_set_rts(NULL, true) == -ENODEV);
  assert(pl011_uart_modem_status(&uart, &modem) == -EINVAL);
  assert(pl011_uart_set_rts(&uart, true) == -EINVAL);
  assert(modem.cts && modem.rts && !modem.rts_known);

  setup(&uart, false);
  assert(pl011_uart_modem_status(&uart, NULL) == -EINVAL);
  assert(pl011_uart_modem_status(&uart, &modem) == 0 && modem.cts &&
         !modem.rts && modem.rts_known);
  model.cts = false;
  assert(pl011_uart_modem_status(&uart, &modem) == 0 && !modem.cts &&
         !modem.rts && modem.rts_known);
  assert(pl011_uart_set_rts(&uart, true) == 0 &&
         (uart.current_cr & CR_RTS) != 0 &&
         (model.regs[CR / 4] & CR_RTS) != 0 &&
         (model.regs[CR / 4] & (CR_RTSEN | CR_CTSEN)) == 0);
  assert(pl011_uart_modem_status(&uart, &modem) == 0 && !modem.cts &&
         modem.rts && modem.rts_known);
  writes = model.writes;
  assert(pl011_uart_set_rts(&uart, true) == 0 && model.writes == writes);
  assert(pl011_uart_set_rts(&uart, false) == 0 &&
         (uart.current_cr & CR_RTS) == 0 &&
         (model.regs[CR / 4] & CR_RTS) == 0);
  assert(pl011_uart_modem_status(&uart, &modem) == 0 && !modem.rts);

  setup(&uart, true);
  assert((uart.current_cr & (CR_RTSEN | CR_CTSEN)) ==
         (CR_RTSEN | CR_CTSEN));
  assert(pl011_uart_modem_status(&uart, &modem) == 0 && modem.cts &&
         !modem.rts && !modem.rts_known);
  uart.current_cr |= CR_RTS;
  model.regs[CR / 4] |= CR_RTS;
  assert(pl011_uart_modem_status(&uart, &modem) == 0 && modem.cts &&
         !modem.rts && !modem.rts_known);
  writes = model.writes;
  assert(pl011_uart_set_rts(&uart, true) == -EBUSY &&
         model.writes == writes && !uart.fault && uart.active);

  setup(&uart, false);
  model.regs[CR / 4] ^= CR_RTS;
  assert(pl011_uart_modem_status(&uart, &modem) == -EUCLEAN && uart.fault &&
         !uart.active);
  assert(pl011_uart_recover(&uart) == 0 && !uart.fault);
  model_originals();

  setup(&uart, false);
  model.regs[IFLS / 4] = 0x2a;
  assert(pl011_uart_set_rts(&uart, true) == -EUCLEAN && uart.fault &&
         uart.active);
  assert(pl011_uart_recover(&uart) == 0 && !uart.fault);
  model_originals();

  setup(&uart, false);
  model.fail_read_offset = FR;
  model.fail_read_count = 1;
  assert(pl011_uart_modem_status(&uart, &modem) == -EIO && uart.fault &&
         !uart.active);
  model.fail_read_offset = -1;
  assert(pl011_uart_recover(&uart) == 0 && !uart.fault);
  model_originals();

  setup(&uart, false);
  model.fail_write_offset = CR;
  model.fail_write_count = 1;
  assert(pl011_uart_set_rts(&uart, true) == -EIO && uart.fault &&
         !uart.active && uart.current_cr == 0);
  model.fail_write_offset = -1;
  assert(pl011_uart_recover(&uart) == 0 && !uart.fault);
  model_originals();

  setup(&uart, false);
  model.ignore_write_offset = CR;
  model.ignore_write_count = 1;
  assert(pl011_uart_set_rts(&uart, true) == -EIO && uart.fault &&
         !uart.active);
  model.ignore_write_offset = -1;
  assert(pl011_uart_recover(&uart) == 0 && !uart.fault);
  model_originals();

  setup(&uart, false);
  model.fail_write_offset = CR;
  model.fail_write_count = -1;
  assert(pl011_uart_set_rts(&uart, true) == -EUCLEAN && uart.fault &&
         uart.active);
  model.fail_write_offset = -1;
  model.fail_write_count = 0;
  assert(pl011_uart_recover(&uart) == 0 && !uart.fault);
  model_originals();
}

static void test_interrupt_context(void)
{
  struct pl011_uart_s uart;
  struct pl011_uart_modem_s modem = { false, false, false };
  uint8_t byte = 0;

  model_reset();
  initialize(&uart);
  model.interrupt = true;
  assert(pl011_uart_configure(&uart, 115200, false) == -EPERM);
  assert(!uart.active && !uart.fault);
  model.interrupt = false;
  assert(pl011_uart_configure(&uart, 115200, false) == 0);
  unsigned int reads = model.reads;
  unsigned int writes = model.writes;
  model.interrupt = true;
  assert(pl011_uart_configure(&uart, 230400, false) == -EPERM);
  assert(pl011_uart_set_break(&uart, true) == -EPERM);
  assert(pl011_uart_tx_ready(&uart) == -EPERM);
  assert(pl011_uart_write_byte(&uart, 'x') == -EPERM);
  assert(pl011_uart_write(&uart, &byte, 1, 10) == -EPERM);
  assert(pl011_uart_read(&uart, &byte, 1, 10) == -EPERM);
  assert(pl011_uart_flush(&uart, 10) == -EPERM);
  assert(pl011_uart_modem_status(&uart, &modem) == -EPERM);
  assert(pl011_uart_set_rts(&uart, true) == -EPERM);
  assert(pl011_uart_stop(&uart) == -EPERM);
  assert(pl011_uart_restore(&uart) == -EPERM);
  assert(pl011_uart_recover(&uart) == -EPERM);
  assert(pl011_uart_uninitialize(&uart) == -EPERM);
  assert(model.reads == reads && model.writes == writes);
  assert(uart.active && !uart.fault);
  model.interrupt = false;
}

static void test_framing_formats(void)
{
  struct pl011_uart_s uart;
  static const struct pl011_uart_format_s invalid[] =
    {
      { 4u, false, false, false, false },
      { 9u, false, false, false, false },
      { 8u, false, true, false, false },
      { 8u, false, false, false, true }
    };
  static const struct
    {
      struct pl011_uart_format_s format;
      uint32_t lcr;
    } cases[] =
    {
      { { 5u, false, false, false, false }, LCR_5N1 },
      { { 6u, true, false, false, false }, LCR_6E1 },
      { { 7u, true, true, true, false }, LCR_7O2 },
      { { 8u, true, false, true, true }, LCR_8E2S }
    };

  model_reset();
  initialize(&uart);
  assert(pl011_uart_configure_format(&uart, 115200u, false, NULL) ==
         -EINVAL);
  for (unsigned int i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
    {
      assert(pl011_uart_configure_format(&uart, 115200u, false,
                                         &invalid[i]) == -EINVAL);
      assert(!uart.active && !uart.fault && model.writes == 0);
    }
  for (unsigned int i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
      model_reset();
      initialize(&uart);
      assert(pl011_uart_configure_format(&uart, 115200u, false,
                                         &cases[i].format) == 0);
      assert(uart.active && uart.current_lcr_h == cases[i].lcr &&
             model.regs[LCR_H / 4] == cases[i].lcr);
      assert(pl011_uart_restore(&uart) == 0);
      model_originals();
    }
}

static void test_nonblocking_tx_entry(void)
{
  struct pl011_uart_s uart;
  uint8_t byte = 0;

  setup(&uart, false);
  model.hold_tx = true;
  assert(pl011_uart_tx_ready(&uart) == 1);
  for (unsigned int i = 0; i < CAPACITY; i++)
    {
      assert(pl011_uart_write_byte(&uart, (uint8_t)i) == 0);
    }
  assert(model.tx_count == CAPACITY && model.transmitted_count == 0);
  unsigned int writes = model.writes;
  assert(pl011_uart_tx_ready(&uart) == 0);
  assert(pl011_uart_write_byte(&uart, 'z') == -EAGAIN &&
         model.writes == writes && !uart.fault && uart.active);
  model.hold_tx = false;
  assert(pl011_uart_tx_ready(&uart) == 1 && model.tx_count == 0 &&
         model.transmitted_count == CAPACITY);
  assert(pl011_uart_write_byte(&uart, 'z') == 0 &&
         model.tx_count == 1 && model.transmitted_count == CAPACITY);

  setup(&uart, true);
  model.cts = false;
  assert(pl011_uart_tx_ready(&uart) == 0);
  assert(pl011_uart_write_byte(&uart, 'x') == -EAGAIN &&
         !uart.fault && model.tx_count == 0);
  model.cts = true;
  assert(pl011_uart_tx_ready(&uart) == 1);
  assert(pl011_uart_write_byte(&uart, 'x') == 0 && model.tx_count == 1);

  memset(&uart, 0, sizeof(uart));
  assert(pl011_uart_tx_ready(NULL) == -ENODEV);
  assert(pl011_uart_write_byte(NULL, byte) == -ENODEV);
}

int main(void)
{
  test_divisor();
  test_initialize();
  test_configure_stop_restore();
  test_deadlines_and_budget();
  test_flow_control();
  test_receive_errors();
  test_io_faults_and_cleanup();
  test_drift_recovery_and_lifecycle();
  test_interrupt_context();
  test_nonblocking_tx_entry();
  test_framing_formats();
  test_break_control();
  test_modem_control();
  puts("PL011 bounded polled UART tests passed.");
  return 0;
}
