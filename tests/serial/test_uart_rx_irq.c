/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <libfdt.h>

#include "sinxos/arch/irq.h"
#include "bsp/arm64/raspi4b/src/raspi4b_uart_rx.h"

#define TREE_SIZE 131072u
#define UART_BASE 0xfe201400u
#define UART_BLOCK 0x200u
#define FIFO_CAPACITY 300u

struct uart_model_s
{
  uint32_t imsc;
  uint32_t fifo[FIFO_CAPACITY];
  unsigned int count;
  bool timeout_pending;
  bool corrupt_enable_once;
  bool enable_once_corrupted;
  bool stuck_after_enable;
  bool stuck;
  bool tx_full;
  bool cts;
  bool cts_pending;
  bool cts_change_on_enable;
};

struct time_model_s
{
  uint64_t now;
  unsigned int relaxes;
  int mode; /* 0 forward, 1 frozen, 2 reversed. */
};

struct irq_model_s
{
  int (*handler)(int irq, void *context, void *argument);
  void *argument;
  unsigned int attach_calls;
  unsigned int detach_calls;
  unsigned int enable_calls;
  unsigned int disable_calls;
  bool attached;
  bool enabled;
};

static struct uart_model_s g_uart[4];
static struct time_model_s g_time;
static struct irq_model_s g_irq;
static struct raspi4b_uart_irq_s g_owner;
static struct raspi4b_uart_board_s g_board[2];
static struct raspi4b_uart_rx_s g_rx[2];
static unsigned char g_source[TREE_SIZE];
static unsigned char g_tree[TREE_SIZE];
static unsigned int g_source_size;
static bool g_interrupt;
static unsigned int g_notifications;
static unsigned int g_tx_notifications;
static unsigned int g_modem_notifications;
static int g_modem_notify_error;
static unsigned int g_board_modem_calls;
static int g_board_modem_result;
static bool g_board_rts_known;
static bool g_board_rts;
static int g_notify_error;

bool up_interrupt_context(void) { return g_interrupt; }

static void model_push(unsigned int uart, uint32_t word)
{
  struct uart_model_s *model = &g_uart[uart - 2u];
  assert(model->count < FIFO_CAPACITY);
  model->fifo[model->count++] = word;
}

uint32_t getreg32(unsigned long address)
{
  assert(address >= UART_BASE &&
         address < UART_BASE + 4u * UART_BLOCK &&
         ((address - UART_BASE) % UART_BLOCK) / 4u < 0x200u / 4u);
  unsigned int index = (unsigned int)((address - UART_BASE) / UART_BLOCK);
  unsigned int offset = (unsigned int)((address - UART_BASE) % UART_BLOCK);
  struct uart_model_s *model = &g_uart[index];
  switch (offset)
    {
    case 0x00u:
      assert(model->count != 0);
      {
        uint32_t value = model->fifo[0];
        memmove(model->fifo, model->fifo + 1,
                --model->count * sizeof(model->fifo[0]));
        return value;
      }
    case 0x04u:
      return 0;
    case 0x18u:
      return (model->count == 0 ? 1u << 4 : 0u) |
             (model->tx_full ? 1u << 5 : 0u) |
             (model->cts ? 1u : 0u);
    case 0x38u:
      {
        uint32_t value = model->imsc;
        if ((value & 0x50u) != 0 && model->corrupt_enable_once &&
            !model->enable_once_corrupted)
          {
            model->enable_once_corrupted = true;
            value &= ~(1u << 4);
          }
        if (model->stuck)
          {
            value |= 1u;
          }
        return value;
      }
    case 0x40u:
      {
        uint32_t raw = model->count != 0 ? 1u << 4 : 0;
        if (model->timeout_pending)
          {
            raw |= 1u << 6;
          }
        if (!model->tx_full)
          {
            raw |= 1u << 5;
          }
        if (model->cts_pending)
          {
            raw |= 1u << 1;
          }
        return raw & model->imsc;
      }
    default:
      return 0;
    }
}

void putreg32(uint32_t value, unsigned long address)
{
  assert(address >= UART_BASE &&
         address < UART_BASE + 4u * UART_BLOCK);
  unsigned int index = (unsigned int)((address - UART_BASE) / UART_BLOCK);
  unsigned int offset = (unsigned int)((address - UART_BASE) % UART_BLOCK);
  struct uart_model_s *model = &g_uart[index];
  if (offset == 0x38u)
    {
      model->imsc = value;
      if ((value & (1u << 1)) != 0 && model->cts_change_on_enable)
        {
          model->cts = !model->cts;
          model->cts_pending = true;
          model->cts_change_on_enable = false;
        }
      if (model->stuck_after_enable && (value & 0x50u) != 0)
        {
          model->stuck = true;
        }
    }
  else if (offset == 0x44u)
    {
      if ((value & (1u << 6)) != 0)
        {
          model->timeout_pending = false;
        }
      if ((value & (1u << 1)) != 0)
        {
          model->cts_pending = false;
        }
    }
}

int irq_attach_exclusive(int irq, xcpt_t handler, void *argument)
{
  assert(irq == 153 && handler != NULL && argument == &g_owner);
  g_irq.attach_calls++;
  assert(!g_irq.attached);
  g_irq.handler = handler;
  g_irq.argument = argument;
  g_irq.attached = true;
  return 0;
}

int irq_detach_exclusive(int irq, xcpt_t handler, void *argument)
{
  assert(irq == 153 && g_irq.attached && handler == g_irq.handler &&
         argument == g_irq.argument);
  g_irq.detach_calls++;
  g_irq.handler = NULL;
  g_irq.argument = NULL;
  g_irq.attached = false;
  g_irq.enabled = false;
  return 0;
}

void up_enable_irq(int irq)
{
  assert(irq == 153 && g_irq.attached);
  g_irq.enable_calls++;
  g_irq.enabled = true;
}

void up_disable_irq(int irq)
{
  assert(irq == 153 && g_irq.attached);
  g_irq.disable_calls++;
  g_irq.enabled = false;
}

static int notify(void *argument)
{
  assert(argument == NULL);
  g_notifications++;
  return g_notify_error;
}

static int tx_notify(void *argument)
{
  assert(argument == NULL);
  g_tx_notifications++;
  return 0;
}

static int modem_notify(void *argument)
{
  assert(argument == NULL);
  g_modem_notifications++;
  return g_modem_notify_error;
}

int raspi4b_uart_board_modem_status(
  struct raspi4b_uart_board_s *board, struct pl011_uart_modem_s *modem)
{
  assert(board != NULL && board->identity == board && modem != NULL &&
         board->uart >= 2u && board->uart <= 5u);
  g_board_modem_calls++;
  if (g_board_modem_result != 0) return g_board_modem_result;
  modem->cts = g_uart[board->uart - 2u].cts;
  modem->rts = g_board_rts;
  modem->rts_known = g_board_rts_known;
  return 0;
}

static uint64_t now_us(void *context)
{
  assert(context == &g_time);
  return g_time.now;
}

static void relax(void *context)
{
  assert(context == &g_time);
  g_time.relaxes++;
  if (g_time.mode == 0)
    {
      g_time.now++;
    }
  else if (g_time.mode == 2 && g_time.now != 0)
    {
      g_time.now--;
    }
}

static void fresh_tree(void)
{
  memset(g_tree, 0, sizeof(g_tree));
  assert(fdt_open_into(g_source, g_tree, sizeof(g_tree)) == 0);
}

static void disable_uart(unsigned int uart)
{
  char path[32];
  snprintf(path, sizeof(path), "/soc/serial@%x",
           0x7e201400u + (uart - 2u) * UART_BLOCK);
  int offset = fdt_path_offset(g_tree, path);
  assert(offset >= 0);
  assert(fdt_setprop_string(g_tree, offset, "status", "disabled") == 0);
}

static void initialize_owner(unsigned int mask)
{
  fresh_tree();
  for (unsigned int uart = 2u; uart <= 5u; uart++)
    {
      if ((mask & (1u << (uart - 2u))) == 0)
        {
          disable_uart(uart);
        }
    }
  struct raspi4b_uart_irq_config_s config =
    { g_tree, fdt_totalsize(g_tree) };
  assert(raspi4b_uart_irq_initialize(&g_owner, &config) == 0);
  assert(g_owner.available == mask);
}

static void initialize_board(struct raspi4b_uart_board_s *board,
                             unsigned int uart)
{
  memset(board, 0, sizeof(*board));
  board->identity = board;
  board->ready = true;
  board->uart = uart;
  board->resources.uart = uart;
  board->resources.base = UART_BASE + (uart - 2u) * UART_BLOCK;
  board->resources.size = UART_BLOCK;
  board->bus.ready = true;
  board->bus.uart.active = true;
  board->bus.io.now_us = now_us;
  board->bus.io.relax = relax;
  board->bus.io.context = &g_time;
}

static void reset(void)
{
  memset(g_uart, 0, sizeof(g_uart));
  for (unsigned int i = 0; i < 4u; i++)
    {
      g_uart[i].cts = true;
    }
  memset(&g_time, 0, sizeof(g_time));
  memset(&g_irq, 0, sizeof(g_irq));
  memset(&g_owner, 0, sizeof(g_owner));
  memset(g_board, 0, sizeof(g_board));
  memset(g_rx, 0, sizeof(g_rx));
  g_interrupt = false;
  g_notifications = 0;
  g_tx_notifications = 0;
  g_modem_notifications = 0;
  g_modem_notify_error = 0;
  g_board_modem_calls = 0;
  g_board_modem_result = 0;
  g_board_rts_known = false;
  g_board_rts = false;
  g_notify_error = 0;
  g_time.now = 100u;
  initialize_board(&g_board[0], 2u);
  initialize_board(&g_board[1], 3u);
}

static void initialize_receivers(unsigned int mask)
{
  initialize_owner(mask);
  assert(raspi4b_uart_rx_initialize(&g_rx[0],
           &(struct raspi4b_uart_rx_config_s)
           { &g_board[0], &g_owner, notify, NULL, tx_notify, NULL,
             modem_notify, NULL }) == 0);
  if ((mask & 0x02u) != 0)
    {
      assert(raspi4b_uart_rx_initialize(&g_rx[1],
               &(struct raspi4b_uart_rx_config_s)
               { &g_board[1], &g_owner, notify, NULL, tx_notify, NULL,
                 modem_notify, NULL }) == 0);
    }
}

static void start_two(void)
{
  initialize_receivers(0x03u);
  assert(raspi4b_uart_rx_start(&g_rx[0]) == -EBUSY);
  assert(!g_rx[0].started && !g_rx[0].fault && !g_owner.fault &&
         g_uart[0].imsc == 0);
  assert(raspi4b_uart_rx_start(&g_rx[1]) == 0);
  assert(g_rx[1].started && g_owner.enabled && g_irq.enabled &&
         g_uart[1].imsc == 0x50u);
  assert(raspi4b_uart_rx_start(&g_rx[0]) == 0);
  assert(g_rx[0].started && g_owner.active == 0x03u &&
         g_owner.enabled && g_irq.enabled && g_uart[0].imsc == 0x50u &&
         g_uart[1].imsc == 0x50u);
}

static int dispatch(void)
{
  assert(g_irq.attached && g_irq.handler != NULL);
  return g_irq.handler(153, NULL, g_irq.argument);
}

int main(int argc, char **argv)
{
  assert(argc >= 2);
  FILE *input = fopen(argv[1], "rb");
  assert(input != NULL);
  g_source_size = (unsigned int)fread(g_source, 1, sizeof(g_source), input);
  assert(g_source_size > 0 && fclose(input) == 0 &&
         fdt_check_full(g_source, g_source_size) == 0);

  reset();
  initialize_owner(0x03u);
  assert(raspi4b_uart_rx_initialize(NULL,
           &(struct raspi4b_uart_rx_config_s)
           { &g_board[0], &g_owner, notify, NULL, tx_notify, NULL,
             modem_notify, NULL }) == -EINVAL);
  assert(raspi4b_uart_rx_initialize(&g_rx[0], NULL) == -EINVAL);
  assert(raspi4b_uart_rx_initialize(&g_rx[0],
           &(struct raspi4b_uart_rx_config_s)
           { &g_board[0], &g_owner, NULL, NULL, tx_notify, NULL,
             modem_notify, NULL }) == -EINVAL);
  assert(raspi4b_uart_rx_initialize(&g_rx[0],
           &(struct raspi4b_uart_rx_config_s)
           { &g_board[0], &g_owner, notify, NULL, NULL, NULL,
             modem_notify, NULL }) == -EINVAL);
  g_board[0].ready = false;
  assert(raspi4b_uart_rx_initialize(&g_rx[0],
           &(struct raspi4b_uart_rx_config_s)
           { &g_board[0], &g_owner, notify, NULL, tx_notify, NULL,
             modem_notify, NULL }) == -EINVAL);
  g_board[0].ready = true;
  g_board[0].uart = 4u;
  assert(raspi4b_uart_rx_initialize(&g_rx[0],
           &(struct raspi4b_uart_rx_config_s)
           { &g_board[0], &g_owner, notify, NULL, tx_notify, NULL,
             modem_notify, NULL }) == -EINVAL);
  g_board[0].uart = 2u;
  assert(raspi4b_uart_rx_initialize(&g_rx[0],
           &(struct raspi4b_uart_rx_config_s)
           { &g_board[0], &g_owner, notify, NULL, tx_notify, NULL,
             modem_notify, NULL }) == 0);
  assert(raspi4b_uart_rx_initialize(&g_rx[0],
           &(struct raspi4b_uart_rx_config_s)
           { &g_board[0], &g_owner, notify, NULL, tx_notify, NULL,
             modem_notify, NULL }) == -EBUSY);
  uint8_t bytes[4] = { 0xaa, 0xaa, 0xaa, 0xaa };
  assert(raspi4b_uart_rx_read(&g_rx[0], bytes, 1, 10) == -EINVAL);
  assert(raspi4b_uart_rx_stop(&g_rx[0]) == 0);
  assert(raspi4b_uart_rx_uninitialize(&g_rx[0]) == 0 &&
         g_rx[0].identity == NULL);
  assert(raspi4b_uart_rx_initialize(&g_rx[0],
           &(struct raspi4b_uart_rx_config_s)
           { &g_board[0], &g_owner, notify, NULL, tx_notify, NULL,
             modem_notify, NULL }) == 0);
  g_board[0].bus.uart.active = false;
  assert(raspi4b_uart_rx_start(&g_rx[0]) == -EINVAL);
  g_board[0].bus.uart.active = true;
  g_interrupt = true;
  assert(raspi4b_uart_rx_start(&g_rx[0]) == -EPERM);
  assert(raspi4b_uart_rx_stop(&g_rx[0]) == -EPERM);
  assert(raspi4b_uart_rx_read(&g_rx[0], bytes, 1, 10) == -EPERM);
  assert(raspi4b_uart_rx_recover_close(&g_rx[0]) == -EPERM);
  assert(raspi4b_uart_rx_uninitialize(&g_rx[0]) == -EPERM);
  g_interrupt = false;

  reset();
  start_two();
  assert(g_owner.active == 0x03u && g_owner.enabled && g_irq.enabled);
  model_push(2u, 'A');
  model_push(2u, 'B');
  model_push(3u, 'C');
  assert(dispatch() == 0 && g_notifications == 2 && g_owner.handled == 2);
  uint8_t rx2[2] = { 0 };
  uint8_t rx3 = 0;
  assert(raspi4b_uart_rx_read(&g_rx[0], rx2, 2, 100) == 0 &&
         rx2[0] == 'A' && rx2[1] == 'B');
  assert(raspi4b_uart_rx_read(&g_rx[1], &rx3, 1, 100) == 0 && rx3 == 'C');
  assert(raspi4b_uart_rx_read(&g_rx[0], NULL, 1, 100) == -EINVAL);
  assert(raspi4b_uart_rx_read(&g_rx[0], rx2, 0, 100) == -EINVAL);
  assert(raspi4b_uart_rx_read(&g_rx[0], rx2, 1, 0) == -EINVAL);
  assert(raspi4b_uart_rx_read(&g_rx[0], rx2, 1, 1000001) == -EINVAL);
  assert(raspi4b_uart_rx_uninitialize(&g_rx[0]) == -EBUSY);

  model_push(2u, 'D');
  g_uart[0].timeout_pending = true;
  assert(raspi4b_uart_rx_stop(&g_rx[0]) == 0);
  assert(!g_rx[0].started && g_uart[0].imsc == 0 &&
         !g_uart[0].timeout_pending &&
         g_owner.active == 0x02u && g_owner.enabled && g_irq.enabled);
  assert(raspi4b_uart_rx_stop(&g_rx[1]) == 0);
  assert(!g_rx[1].started && g_uart[1].imsc == 0 &&
         g_owner.active == 0 && !g_owner.gic_attached && !g_irq.attached);
  assert(raspi4b_uart_rx_uninitialize(&g_rx[0]) == 0);
  assert(raspi4b_uart_rx_uninitialize(&g_rx[1]) == 0);

  reset();
  start_two();
  model_push(2u, 'a');
  model_push(2u, 0x100u | 'b');
  model_push(2u, 'c');
  assert(dispatch() == 0);
  memset(bytes, 0xaa, sizeof(bytes));
  assert(raspi4b_uart_rx_read(&g_rx[0], bytes, 3, 100) == -EIO);
  for (size_t i = 0; i < 3; i++) assert(bytes[i] == 0);
  assert(!g_rx[0].fault && !g_owner.fault);
  uint8_t one = 0;
  assert(raspi4b_uart_rx_read(&g_rx[0], &one, 1, 100) == 0 && one == 'a');
  assert(raspi4b_uart_rx_read(&g_rx[0], &one, 1, 100) == 0 && one == 'c');

  for (unsigned int i = 0; i < 256u; i++)
    {
      model_push(2u, '0' + (i % 10u));
    }
  assert(dispatch() == 0);
  memset(bytes, 0xaa, sizeof(bytes));
  assert(raspi4b_uart_rx_read(&g_rx[0], bytes, 4, 100) == -EOVERFLOW);
  for (size_t i = 0; i < 3; i++) assert(bytes[i] == 0);
  assert(!g_rx[0].fault && !g_owner.fault);

  reset();
  start_two();
  g_notify_error = -EIO;
  model_push(2u, 'x');
  assert(dispatch() == -EIO && g_owner.fault && g_owner.last_error == -EIO &&
         !g_owner.enabled && !g_irq.enabled);
  assert(raspi4b_uart_rx_read(&g_rx[0], bytes, 1, 100) == -EUCLEAN &&
         g_rx[0].fault);
  assert(raspi4b_uart_rx_recover_close(&g_rx[0]) == -EUCLEAN);
  assert(raspi4b_uart_irq_recover_close(&g_owner) == 0 &&
         !g_irq.attached && g_owner.identity == NULL);
  assert(raspi4b_uart_rx_recover_close(&g_rx[0]) == 0 &&
         g_rx[0].identity == NULL);
  assert(raspi4b_uart_rx_recover_close(&g_rx[1]) == 0 &&
         g_rx[1].identity == NULL);

  reset();
  initialize_receivers(0x01u);
  assert(raspi4b_uart_rx_flush(&g_rx[0]) == -EINVAL);
  assert(raspi4b_uart_rx_start(&g_rx[0]) == 0);
  g_uart[0].stuck = true;
  assert(raspi4b_uart_rx_stop(&g_rx[0]) == -EIO);
  assert(g_rx[0].fault && g_owner.fault && !g_irq.enabled);
  assert(raspi4b_uart_rx_recover_close(&g_rx[0]) == -EIO);
  g_uart[0].stuck = false;
  g_uart[0].imsc = 0;
  assert(raspi4b_uart_irq_recover_close(&g_owner) == 0);
  assert(raspi4b_uart_rx_recover_close(&g_rx[0]) == 0);

  reset();
  initialize_receivers(0x01u);
  g_uart[0].corrupt_enable_once = true;
  assert(raspi4b_uart_rx_start(&g_rx[0]) == -EIO);
  assert(!g_rx[0].started && !g_rx[0].fault && !g_owner.fault &&
         g_owner.active == 0 && !g_irq.attached && g_uart[0].imsc == 0);
  g_uart[0].corrupt_enable_once = false;
  assert(raspi4b_uart_rx_start(&g_rx[0]) == 0 && g_rx[0].started);
  assert(raspi4b_uart_rx_stop(&g_rx[0]) == 0);

  reset();
  initialize_receivers(0x01u);
  g_uart[0].stuck_after_enable = true;
  assert(raspi4b_uart_rx_start(&g_rx[0]) == -EUCLEAN);
  assert(g_rx[0].fault && g_owner.fault && g_uart[0].stuck);
  assert(raspi4b_uart_irq_recover_close(&g_owner) == -EIO);
  g_uart[0].stuck = false;
  g_uart[0].imsc = 0;
  assert(raspi4b_uart_irq_recover_close(&g_owner) == 0);
  assert(raspi4b_uart_rx_recover_close(&g_rx[0]) == 0);

  reset();
  initialize_receivers(0x01u);
  assert(raspi4b_uart_rx_start(&g_rx[0]) == 0);
  g_time.now = 100u;
  g_time.relaxes = 0;
  g_time.mode = 0;
  model_push(2u, 'q');
  assert(dispatch() == 0);
  memset(bytes, 0xaa, sizeof(bytes));
  assert(raspi4b_uart_rx_read(&g_rx[0], bytes, 3, 5) == -ETIMEDOUT);
  for (size_t i = 0; i < 3; i++) assert(bytes[i] == 0);
  assert(g_time.relaxes == 5u && !g_rx[0].fault && !g_owner.fault);
  g_time.now = 100u;
  g_time.relaxes = 0;
  g_time.mode = 1;
  memset(bytes, 0xaa, sizeof(bytes));
  assert(raspi4b_uart_rx_read(&g_rx[0], bytes, 4, 1) == -ETIMEDOUT);
  for (size_t i = 0; i < 4; i++) assert(bytes[i] == 0);
  assert(g_time.relaxes == 1025u && !g_rx[0].fault && !g_owner.fault);
  g_time.now = 100u;
  g_time.relaxes = 0;
  g_time.mode = 2;
  memset(bytes, 0xaa, sizeof(bytes));
  assert(raspi4b_uart_rx_read(&g_rx[0], bytes, 4, 100) == -ETIMEDOUT);
  for (size_t i = 0; i < 4; i++) assert(bytes[i] == 0);
  assert(g_time.relaxes == 1u && !g_rx[0].fault && !g_owner.fault);

  model_push(2u, 'm');
  model_push(2u, 'n');
  assert(dispatch() == 0 && pl011_rx_ready(&g_rx[0].receiver));
  assert(raspi4b_uart_rx_flush(&g_rx[0]) == 0 &&
         !pl011_rx_ready(&g_rx[0].receiver) && !g_rx[0].fault &&
         g_owner.enabled);

  assert(raspi4b_uart_rx_tx_arm(&g_rx[0]) == 0 && !g_rx[0].tx_waiting);
  g_uart[0].tx_full = true;
  assert(raspi4b_uart_rx_tx_arm(&g_rx[0]) == 1 && g_rx[0].tx_waiting &&
         g_uart[0].imsc == 0x70u);
  g_uart[0].tx_full = false;
  assert(dispatch() == 0 && g_tx_notifications == 1u &&
         !g_rx[0].tx_waiting && g_uart[0].imsc == 0x50u &&
         g_owner.enabled && !g_owner.fault);
  assert(raspi4b_uart_rx_tx_disarm(&g_rx[0]) == 0);
  g_board[0].bus.uart.flow_control = false;
  g_uart[0].tx_full = false;
  g_uart[0].cts = false;
  assert(raspi4b_uart_rx_tx_arm(&g_rx[0]) == 0 && !g_rx[0].tx_waiting);
  g_board[0].bus.uart.flow_control = true;
  g_uart[0].cts_pending = true;
  assert(raspi4b_uart_rx_tx_arm(&g_rx[0]) == 1 && g_rx[0].tx_waiting &&
         g_uart[0].imsc == 0x52u && !g_uart[0].cts_pending);
  g_uart[0].cts = true;
  g_uart[0].cts_pending = true;
  unsigned int tx_before = g_tx_notifications;
  assert(dispatch() == 0 && g_tx_notifications == tx_before + 1u &&
         !g_rx[0].tx_waiting && g_uart[0].imsc == 0x50u &&
         !g_uart[0].cts_pending && g_owner.enabled && !g_owner.fault);
  g_uart[0].cts = false;
  assert(raspi4b_uart_rx_tx_arm(&g_rx[0]) == 1 &&
         g_uart[0].imsc == 0x52u);
  assert(raspi4b_uart_rx_tx_disarm(&g_rx[0]) == 0 &&
         g_uart[0].imsc == 0x50u && !g_rx[0].tx_waiting);
  g_board[0].bus.uart.flow_control = false;
  g_uart[0].tx_full = true;
  assert(raspi4b_uart_rx_tx_arm(&g_rx[0]) == 1);

  g_interrupt = true;
  assert(raspi4b_uart_rx_read(&g_rx[0], bytes, 1, 10) == -EPERM);
  assert(raspi4b_uart_rx_flush(&g_rx[0]) == -EPERM);
  assert(raspi4b_uart_rx_tx_arm(&g_rx[0]) == -EPERM);
  assert(raspi4b_uart_rx_tx_disarm(&g_rx[0]) == -EPERM);
  assert(raspi4b_uart_rx_stop(&g_rx[0]) == -EPERM);
  assert(raspi4b_uart_rx_recover_close(&g_rx[0]) == -EPERM);
  assert(raspi4b_uart_rx_uninitialize(&g_rx[0]) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_uart_rx_stop(&g_rx[0]) == 0);
  assert(g_uart[0].imsc == 0 && !g_rx[0].tx_waiting);
  assert(raspi4b_uart_irq_close(&g_owner) == 0);

  reset();
  initialize_receivers(0x01u);
  assert(raspi4b_uart_rx_start(&g_rx[0]) == 0);
  struct pl011_uart_modem_s modem = { false, false, false };
  struct raspi4b_uart_rx_counters_s counts;
  assert(raspi4b_uart_rx_modem_status(NULL, &modem) == -ENODEV);
  assert(raspi4b_uart_rx_modem_status(&g_rx[0], NULL) == -EINVAL);
  assert(raspi4b_uart_rx_modem_arm(&g_rx[0], NULL) == -EINVAL);
  assert(raspi4b_uart_rx_modem_status(&g_rx[0], &modem) == 0 &&
         modem.cts && g_board_modem_calls == 1u);
  assert(raspi4b_uart_rx_counters(&g_rx[0], &counts) == 0 &&
         counts.cts == 0 && counts.rx == 0 &&
         counts.buf_overrun == 0);
  g_board_modem_result = -ENOTSUP;
  assert(raspi4b_uart_rx_modem_status(&g_rx[0], &modem) == -ENOTSUP);
  assert(raspi4b_uart_rx_modem_arm(&g_rx[0], &modem) == -ENOTSUP);
  g_board_modem_result = 0;
  g_rx[0].modem_notify = NULL;
  assert(raspi4b_uart_rx_modem_arm(&g_rx[0], &modem) == -ENOTSUP);
  g_rx[0].modem_notify = modem_notify;

  g_uart[0].cts = false;
  g_uart[0].cts_pending = true;
  assert(raspi4b_uart_rx_modem_arm(&g_rx[0], &modem) == 1 &&
         !modem.cts && g_rx[0].modem_waiting &&
         g_uart[0].imsc == 0x52u && !g_uart[0].cts_pending);
  assert(raspi4b_uart_rx_modem_arm(&g_rx[0], &modem) == -EBUSY);
  assert(raspi4b_uart_rx_counters(&g_rx[0], &counts) == 0 &&
         counts.cts == 1u);
  g_uart[0].cts = true;
  g_uart[0].cts_pending = true;
  unsigned int modem_before = g_modem_notifications;
  assert(dispatch() == 0 && g_modem_notifications == modem_before + 1u &&
         !g_rx[0].modem_waiting && g_uart[0].imsc == 0x50u &&
         !g_uart[0].cts_pending && g_owner.enabled && !g_owner.fault);
  assert(raspi4b_uart_rx_counters(&g_rx[0], &counts) == 0 &&
         counts.cts == 2u);
  g_uart[0].cts = false;
  assert(raspi4b_uart_rx_modem_status(&g_rx[0], &modem) == 0 && !modem.cts);
  g_uart[0].cts = true;
  assert(raspi4b_uart_rx_modem_status(&g_rx[0], &modem) == 0 && modem.cts);
  assert(raspi4b_uart_rx_counters(&g_rx[0], &counts) == 0 &&
         counts.cts == 4u);

  /* A transition in the sample-to-enable window is reported as an immediate
   * retry instead of being hidden by the pending-bit clear. */
  g_uart[0].cts = true;
  g_uart[0].cts_change_on_enable = true;
  assert(raspi4b_uart_rx_modem_arm(&g_rx[0], &modem) == 0 &&
         modem.cts && !g_uart[0].cts && !g_rx[0].modem_waiting &&
         g_uart[0].imsc == 0x50u && !g_uart[0].cts_pending);
  assert(raspi4b_uart_rx_counters(&g_rx[0], &counts) == 0 &&
         counts.cts == 5u);

  /* TX backpressure and a modem waiter can share CTSMIM without consuming
   * each other's event. */
  g_board[0].bus.uart.flow_control = true;
  g_uart[0].cts = false;
  assert(raspi4b_uart_rx_tx_arm(&g_rx[0]) == 1 &&
         g_rx[0].tx_waiting && g_rx[0].tx_cts_waiting &&
         g_uart[0].imsc == 0x52u);
  assert(raspi4b_uart_rx_modem_arm(&g_rx[0], &modem) == 1 &&
         g_rx[0].modem_waiting && g_uart[0].imsc == 0x52u);
  g_uart[0].cts = true;
  g_uart[0].cts_pending = true;
  unsigned int tx_shared = g_tx_notifications;
  modem_before = g_modem_notifications;
  assert(dispatch() == 0 && g_tx_notifications == tx_shared + 1u &&
         g_modem_notifications == modem_before + 1u &&
         !g_rx[0].tx_waiting && !g_rx[0].tx_cts_waiting &&
         !g_rx[0].modem_waiting && g_uart[0].imsc == 0x50u);

  g_uart[0].tx_full = true;
  assert(raspi4b_uart_rx_tx_arm(&g_rx[0]) == 1 &&
         g_uart[0].imsc == 0x70u && !g_rx[0].tx_cts_waiting);
  assert(raspi4b_uart_rx_modem_arm(&g_rx[0], &modem) == 1 &&
         g_uart[0].imsc == 0x72u);
  g_uart[0].cts = false;
  g_uart[0].cts_pending = true;
  modem_before = g_modem_notifications;
  assert(dispatch() == 0 && g_modem_notifications == modem_before + 1u &&
         g_rx[0].tx_waiting && !g_rx[0].modem_waiting &&
         g_uart[0].imsc == 0x70u);
  g_uart[0].tx_full = false;
  unsigned int tx_later = g_tx_notifications;
  assert(dispatch() == 0 && g_tx_notifications == tx_later + 1u &&
         !g_rx[0].tx_waiting && g_uart[0].imsc == 0x50u);

  g_uart[0].cts = false;
  assert(raspi4b_uart_rx_tx_arm(&g_rx[0]) == 1 &&
         raspi4b_uart_rx_modem_arm(&g_rx[0], &modem) == 1);
  assert(raspi4b_uart_rx_modem_disarm(&g_rx[0]) == 0 &&
         !g_rx[0].modem_waiting && g_rx[0].tx_waiting &&
         g_uart[0].imsc == 0x52u);
  assert(raspi4b_uart_rx_tx_disarm(&g_rx[0]) == 0 &&
         !g_rx[0].tx_waiting && g_uart[0].imsc == 0x50u);
  assert(raspi4b_uart_rx_modem_arm(&g_rx[0], &modem) == 1 &&
         raspi4b_uart_rx_tx_arm(&g_rx[0]) == 1);
  assert(raspi4b_uart_rx_tx_disarm(&g_rx[0]) == 0 &&
         !g_rx[0].tx_waiting && g_rx[0].modem_waiting &&
         g_uart[0].imsc == 0x52u);
  assert(raspi4b_uart_rx_modem_disarm(&g_rx[0]) == 0 &&
         !g_rx[0].modem_waiting && g_uart[0].imsc == 0x50u);
  assert(raspi4b_uart_rx_modem_disarm(&g_rx[0]) == 0);

  model_push(2u, 0x100u | 'e');
  model_push(2u, 0x200u | 'p');
  model_push(2u, 0x400u | 'b');
  model_push(2u, 0x800u | 'o');
  model_push(2u, 'x');
  assert(dispatch() == 0);
  uint32_t rx_errors = 0;
  assert(raspi4b_uart_rx_errors(&g_rx[0], &rx_errors) == 0 &&
         rx_errors == (PL011_RX_ERROR_FRAME | PL011_RX_ERROR_PARITY |
                       PL011_RX_ERROR_BREAK | PL011_RX_ERROR_OVERRUN));
  assert(raspi4b_uart_rx_take_errors(&g_rx[0],
                                     PL011_RX_ERROR_BREAK) == -EBUSY);
  assert(raspi4b_uart_rx_take_errors(&g_rx[0],
                                     PL011_RX_ERROR_FRAME |
                                     PL011_RX_ERROR_PARITY |
                                     PL011_RX_ERROR_BREAK |
                                     PL011_RX_ERROR_OVERRUN) == 0);
  assert(raspi4b_uart_rx_errors(&g_rx[0], &rx_errors) == 0 &&
         rx_errors == 0);
  assert(raspi4b_uart_rx_errors(&g_rx[0], NULL) == -EINVAL);
  g_interrupt = true;
  assert(raspi4b_uart_rx_errors(&g_rx[0], &rx_errors) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_uart_rx_read(&g_rx[0], bytes, 1, 100) == 0);
  assert(pl011_rx_pop(&g_rx[0].receiver, &one) == -EAGAIN);
  assert(raspi4b_uart_rx_counters(&g_rx[0], &counts) == 0 &&
         counts.rx == 1u && counts.frame == 1u && counts.parity == 1u &&
         counts.brk == 1u && counts.overrun == 1u);
  unsigned int cts_total = counts.cts;
  assert(raspi4b_uart_rx_modem_arm(&g_rx[0], &modem) == 1);
  assert(raspi4b_uart_rx_stop(&g_rx[0]) == 0 &&
         !g_rx[0].modem_waiting && g_uart[0].imsc == 0);
  assert(raspi4b_uart_rx_counters(&g_rx[0], &counts) == 0 &&
         counts.rx == 1u && counts.cts == cts_total);
  assert(raspi4b_uart_rx_start(&g_rx[0]) == 0);
  model_push(2u, 'z');
  assert(dispatch() == 0);
  assert(raspi4b_uart_rx_counters(&g_rx[0], &counts) == 0 &&
         counts.rx == 2u && counts.frame == 1u &&
         counts.cts == cts_total);
  assert(raspi4b_uart_rx_stop(&g_rx[0]) == 0);
  assert(raspi4b_uart_rx_counters(&g_rx[0], &counts) == 0 &&
         counts.rx == 2u && counts.frame == 1u &&
         counts.cts == cts_total);
  g_interrupt = true;
  assert(raspi4b_uart_rx_modem_status(&g_rx[0], &modem) == -EPERM);
  assert(raspi4b_uart_rx_modem_arm(&g_rx[0], &modem) == -EPERM);
  assert(raspi4b_uart_rx_modem_disarm(&g_rx[0]) == -EPERM);
  assert(raspi4b_uart_rx_counters(&g_rx[0], &counts) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_uart_irq_close(&g_owner) == 0);

  reset();
  initialize_receivers(0x01u);
  assert(raspi4b_uart_rx_start(&g_rx[0]) == 0 &&
         raspi4b_uart_rx_modem_arm(&g_rx[0], &modem) == 1);
  g_modem_notify_error = -EIO;
  g_uart[0].cts = !g_uart[0].cts;
  g_uart[0].cts_pending = true;
  assert(dispatch() == -EIO && g_owner.fault &&
         g_owner.last_error == -EIO && !g_owner.enabled &&
         !g_irq.enabled);
  assert(raspi4b_uart_rx_recover_close(&g_rx[0]) == -EUCLEAN);
  assert(raspi4b_uart_irq_recover_close(&g_owner) == 0);
  assert(raspi4b_uart_rx_recover_close(&g_rx[0]) == 0);

  puts("Pi 4B PL011 shared RX IRQ tests passed.");
  return 0;
}
