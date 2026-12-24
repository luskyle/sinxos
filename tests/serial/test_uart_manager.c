/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "bsp/arm64/raspi4b/src/raspi4b_uart_manager.h"

#define UART_BASE 0xfe201400u
#define UART_BLOCK 0x200u

static struct raspi4b_uart_manager_s g_manager;
static struct bcm2711_cprman_s g_cprman;
static const unsigned char g_fdt[8] = { 0 };
static unsigned int g_fdt_size = sizeof(g_fdt);
static unsigned int g_available = 0x03u;
static uint32_t g_imsc[4];
static char g_log[4096];
static size_t g_log_size;
static struct pl011_uart_dev_ops_s g_ops[4];
static unsigned int g_notify_calls;
static bool g_interrupt;
static int g_clock_init_error;
static int g_irq_init_error;
static int g_register_error[4];
static int g_rx_init_error[4];
static int g_rx_start_error[4];
static int g_rx_flush_error[4];
static int g_rx_stop_error[4];
static int g_rx_uninit_error[4];
static int g_rx_recover_error[4];
static int g_board_init_error[4];
static bool g_board_retain[4];
static int g_board_close_error[4];
static int g_board_recover_close_error[4];
static int g_board_restore_error[4];
static int g_irq_close_error;
static int g_irq_recover_error;
static unsigned int g_board_configure_calls;
static unsigned int g_board_write_calls;
static unsigned int g_board_flush_calls;
static unsigned int g_board_break_calls;
static bool g_board_break_state;
static unsigned int g_board_modem_calls;
static unsigned int g_board_set_rts_calls;
static int g_board_modem_result;
static int g_board_set_rts_result;
static struct pl011_uart_modem_s g_board_modem;
static bool g_board_rts_state;
static unsigned int g_board_restore_calls;
static unsigned int g_board_recover_calls;
static unsigned int g_rx_read_calls;
static unsigned int g_rx_flush_calls;
static unsigned int g_unregister_calls;
static unsigned int g_recover_unregister_calls;
static unsigned int g_signal_calls;
static unsigned int g_tx_signal_calls;
static unsigned int g_modem_signal_calls;
static unsigned int g_tx_arm_calls;
static unsigned int g_tx_disarm_calls;
static unsigned int g_rx_modem_status_calls;
static unsigned int g_rx_modem_wait_calls;
static unsigned int g_rx_modem_cancel_calls;
static unsigned int g_rx_modem_counters_calls;
static int g_rx_modem_wait_result;
static int g_rx_modem_cancel_result;
static int g_rx_modem_counters_result;
static struct raspi4b_uart_rx_counters_s g_rx_modem_counters;
static unsigned int g_rx_errors_calls;
static int g_rx_errors_result;
static uint32_t g_rx_errors_mask;
static unsigned int g_rx_take_errors_calls;
static int g_rx_take_errors_result;
static uint32_t g_rx_take_errors_mask;
static int g_notify_error;
static int g_signal_error;
static int g_tx_signal_error;
static int g_tx_arm_result;
static int g_board_tx_ready;
static struct pl011_uart_format_s g_last_format;
static bool g_signal_fault;

static void log_event(char event)
{
  assert(g_log_size + 1u < sizeof(g_log));
  g_log[g_log_size++] = event;
  g_log[g_log_size] = 0;
}

static unsigned int slot_index(const void *pointer)
{
  const struct raspi4b_uart_manager_slot_s *slot = pointer;
  assert(slot != NULL && slot->manager == &g_manager &&
         slot->uart >= 2u && slot->uart <= 5u);
  return slot->uart - 2u;
}

bool up_interrupt_context(void) { return g_interrupt; }
const void *fdt_get(void) { return g_fdt; }
unsigned int fdt_get_size(void) { return g_fdt_size; }

int raspi4b_clock_cprman(struct bcm2711_cprman_s **cprman)
{
  assert(cprman != NULL);
  *cprman = &g_cprman;
  return 0;
}

uint32_t getreg32(unsigned long address)
{
  assert(address >= UART_BASE && address < UART_BASE + 4u * UART_BLOCK);
  unsigned int uart = (unsigned int)((address - UART_BASE) / UART_BLOCK);
  unsigned int offset = (unsigned int)((address - UART_BASE) % UART_BLOCK);
  return offset == 0x38u ? g_imsc[uart] : 0;
}

int raspi4b_uart_clock_initialize(struct raspi4b_uart_clock_s *adapter,
                                  struct bcm2711_cprman_s *cprman,
                                  uint32_t maximum_uart_hz,
                                  uint32_t apb_minimum_hz,
                                  uint32_t apb_maximum_hz)
{
  assert(adapter == &g_manager.clock && cprman == &g_cprman);
  if (g_clock_init_error < 0) return g_clock_init_error;
  memset(adapter, 0, sizeof(*adapter));
  adapter->identity = adapter;
  adapter->cprman = cprman;
  adapter->maximum_uart_hz = maximum_uart_hz;
  adapter->apb_minimum_hz = apb_minimum_hz;
  adapter->apb_maximum_hz = apb_maximum_hz;
  log_event('c');
  return 0;
}

int raspi4b_uart_irq_initialize(struct raspi4b_uart_irq_s *owner,
                                const struct raspi4b_uart_irq_config_s *config)
{
  assert(owner == &g_manager.irq && config != NULL && config->fdt == g_fdt &&
         config->fdt_size == g_fdt_size);
  if (g_irq_init_error < 0) return g_irq_init_error;
  memset(owner, 0, sizeof(*owner));
  owner->identity = owner;
  owner->ready = true;
  owner->available = g_available;
  log_event('i');
  return 0;
}

int raspi4b_uart_irq_cover_quiet(struct raspi4b_uart_irq_s *owner,
                                 unsigned int uart)
{
  assert(owner == &g_manager.irq && uart >= 2u && uart <= 5u);
  owner->covered |= 1u << (uart - 2u);
  log_event('q');
  return 0;
}

int raspi4b_uart_irq_close(struct raspi4b_uart_irq_s *owner)
{
  assert(owner == &g_manager.irq && owner->ready && owner->active == 0);
  if (g_irq_close_error < 0) return g_irq_close_error;
  memset(owner, 0, sizeof(*owner));
  log_event('I');
  return 0;
}

int raspi4b_uart_irq_detach(struct raspi4b_uart_irq_s *owner,
                             unsigned int uart)
{
  assert(owner == &g_manager.irq && owner->ready && !owner->fault);
  assert(uart >= 2u && uart <= 5u);
  unsigned int bit = 1u << (uart - 2u);
  if ((owner->active & bit) == 0) return -ENODEV;
  owner->active &= ~bit;
  log_event('T');
  return 0;
}

int raspi4b_uart_irq_recover_close(struct raspi4b_uart_irq_s *owner)
{
  assert(owner == &g_manager.irq);
  if (g_irq_recover_error < 0) return g_irq_recover_error;
  memset(owner, 0, sizeof(*owner));
  log_event('J');
  return 0;
}

int raspi4b_uart_board_initialize(
  struct raspi4b_uart_board_s *board,
  const struct raspi4b_uart_board_config_s *config)
{
  assert(board != NULL && config != NULL && config->fdt == g_fdt &&
         config->shared_clock == &g_manager.clock &&
         config->cprman == &g_cprman);
  unsigned int index = config->uart - 2u;
  if (g_board_init_error[index] < 0)
    {
      if (g_board_retain[index])
        {
          memset(board, 0, sizeof(*board));
          board->identity = board;
          board->ready = true;
          board->fault = true;
          board->uart = config->uart;
        }
      return g_board_init_error[index];
    }
  memset(board, 0, sizeof(*board));
  board->identity = board;
  board->ready = true;
  board->uart = config->uart;
  board->resources.uart = config->uart;
  board->resources.base = UART_BASE + index * UART_BLOCK;
  board->resources.size = UART_BLOCK;
  board->clock_state = config->shared_clock;
  board->bus.ready = true;
  log_event('0' + index);
  return 0;
}

int raspi4b_uart_board_configure(struct raspi4b_uart_board_s *board,
                                 uint32_t baud_hz, bool flow_control)
{
  (void)flow_control;
  assert(board != NULL && board->identity == board && baud_hz != 0);
  g_board_configure_calls++;
  if (board->fault) return -EIO;
  board->bus.uart.active = true;
  board->bus.uart.baud_hz = baud_hz;
  log_event('f');
  return 0;
}

int raspi4b_uart_board_configure_format(
  struct raspi4b_uart_board_s *board, uint32_t baud_hz, bool flow_control,
  const struct pl011_uart_format_s *format)
{
  (void)flow_control;
  assert(board != NULL && board->identity == board && baud_hz != 0 &&
         format != NULL);
  g_last_format = *format;
  g_board_configure_calls++;
  if (board->fault) return -EIO;
  board->bus.uart.active = true;
  board->bus.uart.baud_hz = baud_hz;
  log_event('f');
  return 0;
}

int raspi4b_uart_board_tx_ready(struct raspi4b_uart_board_s *board)
{
  assert(board != NULL && board->identity == board);
  if (!board->bus.uart.active || board->fault) return 0;
  return g_board_tx_ready;
}

int raspi4b_uart_board_write_byte(struct raspi4b_uart_board_s *board,
                                  uint8_t byte)
{
  (void)byte;
  assert(board != NULL && board->identity == board);
  g_board_write_calls++;
  if (!board->bus.uart.active || board->fault) return -EIO;
  log_event('w');
  return 0;
}

int raspi4b_uart_board_flush(struct raspi4b_uart_board_s *board,
                             unsigned int timeout_us)
{
  assert(board != NULL && timeout_us != 0);
  g_board_flush_calls++;
  if (!board->bus.uart.active || board->fault) return -EIO;
  log_event('l');
  return 0;
}

int raspi4b_uart_board_set_break(struct raspi4b_uart_board_s *board,
                                 bool enable)
{
  assert(board != NULL && board->identity == board);
  g_board_break_calls++;
  g_board_break_state = enable;
  if (!board->bus.uart.active || board->fault) return -EIO;
  log_event(enable ? 'b' : 'n');
  return 0;
}

int raspi4b_uart_board_modem_status(
  struct raspi4b_uart_board_s *board, struct pl011_uart_modem_s *modem)
{
  assert(board != NULL && board->identity == board && modem != NULL);
  g_board_modem_calls++;
  if (g_board_modem_result != 0) return g_board_modem_result;
  *modem = g_board_modem;
  log_event('m');
  return 0;
}

int raspi4b_uart_board_set_rts(struct raspi4b_uart_board_s *board,
                               bool asserted)
{
  assert(board != NULL && board->identity == board);
  g_board_set_rts_calls++;
  if (g_board_set_rts_result != 0) return g_board_set_rts_result;
  g_board_rts_state = asserted;
  log_event(asserted ? 't' : 'c');
  return 0;
}

int raspi4b_uart_board_restore(struct raspi4b_uart_board_s *board)
{
  assert(board != NULL && board->identity == board);
  unsigned int index = board->uart - 2u;
  g_board_restore_calls++;
  if (g_board_restore_error[index] < 0) return g_board_restore_error[index];
  board->bus.uart.active = false;
  log_event('r');
  return 0;
}

int raspi4b_uart_board_recover(struct raspi4b_uart_board_s *board)
{
  assert(board != NULL && board->identity == board);
  g_board_recover_calls++;
  board->fault = false;
  board->bus.fault = false;
  board->bus.uart.fault = false;
  board->bus.uart.active = false;
  log_event('p');
  return 0;
}

int raspi4b_uart_board_close(struct raspi4b_uart_board_s *board)
{
  assert(board != NULL && board->identity == board);
  unsigned int index = board->uart - 2u;
  if (g_board_close_error[index] < 0 || board->fault) return -EUCLEAN;
  memset(board, 0, sizeof(*board));
  log_event('B');
  return 0;
}

int raspi4b_uart_board_recover_close(struct raspi4b_uart_board_s *board)
{
  assert(board != NULL && board->identity == board);
  unsigned int index = board->uart - 2u;
  if (g_board_recover_close_error[index] < 0) return -EIO;
  memset(board, 0, sizeof(*board));
  log_event('X');
  return 0;
}

int raspi4b_uart_rx_initialize(struct raspi4b_uart_rx_s *rx,
                               const struct raspi4b_uart_rx_config_s *config)
{
  assert(rx != NULL && config != NULL && config->board != NULL &&
         config->irq == &g_manager.irq && config->notify != NULL &&
         config->tx_notify != NULL && config->modem_notify != NULL);
  unsigned int index = slot_index(config->argument);
  if (g_rx_init_error[index] < 0) return g_rx_init_error[index];
  memset(rx, 0, sizeof(*rx));
  rx->identity = rx;
  rx->board = config->board;
  rx->irq = config->irq;
  rx->receiver.notify = config->notify;
  rx->receiver.arg = config->argument;
  rx->tx_notify = config->tx_notify;
  rx->tx_argument = config->tx_argument;
  rx->modem_notify = config->modem_notify;
  rx->modem_argument = config->modem_argument;
  log_event('a');
  return 0;
}

int raspi4b_uart_rx_start(struct raspi4b_uart_rx_s *rx)
{
  unsigned int index = slot_index(rx->receiver.arg);
  if (g_rx_start_error[index] < 0 || rx->irq->fault) return -EIO;
  if (rx->fault) return -EUCLEAN;
  if (rx->started) return -EBUSY;
  rx->irq->active |= 1u << index;
  rx->started = true;
  rx->fault = false;
  log_event('s');
  return 0;
}

int raspi4b_uart_rx_stop(struct raspi4b_uart_rx_s *rx)
{
  unsigned int index = slot_index(rx->receiver.arg);
  if (rx->fault) return -EUCLEAN;
  if (g_rx_stop_error[index] < 0)
    {
      rx->fault = true;
      rx->irq->fault = true;
      return g_rx_stop_error[index];
    }
  rx->started = false;
  rx->irq->active &= ~(1u << index);
  log_event('t');
  return 0;
}

int raspi4b_uart_rx_read(struct raspi4b_uart_rx_s *rx, uint8_t *bytes,
                         size_t count, unsigned int timeout_us)
{
  assert(rx != NULL && bytes != NULL && count != 0 && timeout_us != 0);
  g_rx_read_calls++;
  memset(bytes, 'R', count);
  log_event('d');
  return 0;
}

int pl011_rx_ready(const struct pl011_rx_s *rx)
{
  assert(rx != NULL);
  return rx->error != 0 || rx->head != rx->tail;
}

int raspi4b_uart_rx_flush(struct raspi4b_uart_rx_s *rx)
{
  unsigned int index = slot_index(rx->receiver.arg);
  assert(rx->started && !rx->fault);
  g_rx_flush_calls++;
  if (g_rx_flush_error[index] < 0)
    {
      rx->fault = true;
      return g_rx_flush_error[index];
    }
  rx->receiver.head = 0;
  rx->receiver.tail = 0;
  rx->receiver.error = 0;
  log_event('x');
  return 0;
}

int raspi4b_uart_rx_tx_arm(struct raspi4b_uart_rx_s *rx)
{
  assert(rx != NULL && rx->started && !rx->fault);
  g_tx_arm_calls++;
  if (g_tx_arm_result < 0)
    {
      rx->fault = true;
      return g_tx_arm_result;
    }
  rx->tx_waiting = g_tx_arm_result > 0;
  return g_tx_arm_result;
}

int raspi4b_uart_rx_tx_disarm(struct raspi4b_uart_rx_s *rx)
{
  assert(rx != NULL);
  g_tx_disarm_calls++;
  rx->tx_waiting = false;
  return 0;
}

int raspi4b_uart_rx_modem_status(struct raspi4b_uart_rx_s *rx,
                                 struct pl011_uart_modem_s *modem)
{
  assert(rx != NULL && rx->started && modem != NULL);
  g_rx_modem_status_calls++;
  return raspi4b_uart_board_modem_status(rx->board, modem);
}

int raspi4b_uart_rx_modem_arm(struct raspi4b_uart_rx_s *rx,
                              struct pl011_uart_modem_s *modem)
{
  assert(rx != NULL && rx->started && modem != NULL);
  g_rx_modem_wait_calls++;
  if (g_rx_modem_wait_result < 0)
    {
      rx->fault = true;
      return g_rx_modem_wait_result;
    }
  rx->modem_waiting = g_rx_modem_wait_result > 0;
  modem->cts = true;
  return g_rx_modem_wait_result;
}

int raspi4b_uart_rx_modem_disarm(struct raspi4b_uart_rx_s *rx)
{
  assert(rx != NULL);
  g_rx_modem_cancel_calls++;
  if (g_rx_modem_cancel_result < 0) return g_rx_modem_cancel_result;
  rx->modem_waiting = false;
  return 0;
}

int raspi4b_uart_rx_counters(struct raspi4b_uart_rx_s *rx,
                             struct raspi4b_uart_rx_counters_s *counters)
{
  assert(rx != NULL && counters != NULL);
  g_rx_modem_counters_calls++;
  if (g_rx_modem_counters_result < 0) return g_rx_modem_counters_result;
  *counters = g_rx_modem_counters;
  return 0;
}

int raspi4b_uart_rx_errors(struct raspi4b_uart_rx_s *rx, uint32_t *mask)
{
  assert(rx != NULL && mask != NULL);
  g_rx_errors_calls++;
  if (g_rx_errors_result < 0) return g_rx_errors_result;
  *mask = g_rx_errors_mask;
  return 0;
}

int raspi4b_uart_rx_take_errors(struct raspi4b_uart_rx_s *rx,
                                uint32_t allowed_mask)
{
  assert(rx != NULL);
  g_rx_take_errors_calls++;
  g_rx_take_errors_mask = allowed_mask;
  return g_rx_take_errors_result;
}

int raspi4b_uart_rx_uninitialize(struct raspi4b_uart_rx_s *rx)
{
  unsigned int index = slot_index(rx->receiver.arg);
  assert(rx->identity == rx && !rx->started && !rx->fault);
  assert((rx->irq->active & (1u << index)) == 0);
  if (g_rx_uninit_error[index] < 0) return g_rx_uninit_error[index];
  memset(rx, 0, sizeof(*rx));
  log_event('u');
  return 0;
}

int raspi4b_uart_rx_recover_close(struct raspi4b_uart_rx_s *rx)
{
  unsigned int index = slot_index(rx->receiver.arg);
  if (g_rx_recover_error[index] < 0) return g_rx_recover_error[index];
  if (rx->irq->identity == rx->irq && rx->irq->ready)
    assert((rx->irq->active & (1u << index)) == 0);
  memset(rx, 0, sizeof(*rx));
  log_event('U');
  return 0;
}

int pl011_uart_dev_register(struct pl011_uart_dev_s *dev, const char *path,
                            const struct pl011_uart_dev_ops_s *ops)
{
  assert(dev != NULL && path != NULL && ops != NULL && ops->context != NULL);
  unsigned int index = slot_index(ops->context);
  assert(strncmp(path, "/dev/ttyS", 9) == 0 &&
         path[9] == (char)('2' + index));
  if (g_register_error[index] < 0) return g_register_error[index];
  memset(dev, 0, sizeof(*dev));
  dev->identity = dev;
  dev->registered = true;
  dev->ops = *ops;
  memcpy(dev->path, path, strlen(path) + 1u);
  g_ops[index] = *ops;
  log_event('D');
  return 0;
}

int pl011_uart_dev_unregister(struct pl011_uart_dev_s *dev)
{
  assert(dev != NULL && dev->identity == dev && dev->registered);
  g_unregister_calls++;
  if (dev->opens != 0 || dev->configured || dev->fault) return -EBUSY;
  memset(dev, 0, sizeof(*dev));
  log_event('E');
  return 0;
}

int pl011_uart_dev_recover_close(struct pl011_uart_dev_s *dev)
{
  assert(dev != NULL && dev->identity == dev && dev->registered);
  g_recover_unregister_calls++;
  if (dev->opens != 0) return -EBUSY;
  memset(dev, 0, sizeof(*dev));
  log_event('G');
  return 0;
}

int pl011_uart_dev_signal(struct pl011_uart_dev_s *dev, bool fault)
{
  assert(dev != NULL && dev->identity == dev && dev->registered);
  g_signal_calls++;
  g_signal_fault = fault;
  return g_signal_error;
}

int pl011_uart_dev_tx_signal(struct pl011_uart_dev_s *dev)
{
  assert(dev != NULL && dev->identity == dev && dev->registered);
  g_tx_signal_calls++;
  return g_tx_signal_error;
}

int pl011_uart_dev_modem_signal(struct pl011_uart_dev_s *dev)
{
  assert(dev != NULL && dev->identity == dev && dev->registered);
  g_modem_signal_calls++;
  return 0;
}

static int notify(void *argument)
{
  assert(argument == (void *)0x1234u);
  g_notify_calls++;
  return g_notify_error;
}

static void reset(void)
{
  memset(&g_manager, 0, sizeof(g_manager));
  memset(&g_cprman, 0, sizeof(g_cprman));
  g_cprman.identity = &g_cprman;
  memset(g_imsc, 0, sizeof(g_imsc));
  memset(g_ops, 0, sizeof(g_ops));
  memset(g_log, 0, sizeof(g_log));
  g_log_size = 0;
  g_available = 0x03u;
  g_notify_calls = 0;
  g_interrupt = false;
  g_clock_init_error = 0;
  g_irq_init_error = 0;
  memset(g_register_error, 0, sizeof(g_register_error));
  memset(g_rx_init_error, 0, sizeof(g_rx_init_error));
  memset(g_rx_start_error, 0, sizeof(g_rx_start_error));
  memset(g_rx_flush_error, 0, sizeof(g_rx_flush_error));
  memset(g_rx_stop_error, 0, sizeof(g_rx_stop_error));
  memset(g_rx_uninit_error, 0, sizeof(g_rx_uninit_error));
  memset(g_rx_recover_error, 0, sizeof(g_rx_recover_error));
  memset(g_board_init_error, 0, sizeof(g_board_init_error));
  memset(g_board_retain, 0, sizeof(g_board_retain));
  memset(g_board_close_error, 0, sizeof(g_board_close_error));
  memset(g_board_recover_close_error, 0, sizeof(g_board_recover_close_error));
  memset(g_board_restore_error, 0, sizeof(g_board_restore_error));
  g_irq_close_error = 0;
  g_irq_recover_error = 0;
  g_board_configure_calls = 0;
  g_board_write_calls = 0;
  g_board_flush_calls = 0;
  g_board_break_calls = 0;
  g_board_break_state = false;
  g_board_modem_calls = 0;
  g_board_set_rts_calls = 0;
  g_board_modem_result = 0;
  g_board_set_rts_result = 0;
  memset(&g_board_modem, 0, sizeof(g_board_modem));
  g_board_rts_state = false;
  g_board_restore_calls = 0;
  g_board_recover_calls = 0;
  g_rx_read_calls = 0;
  g_rx_flush_calls = 0;
  g_unregister_calls = 0;
  g_recover_unregister_calls = 0;
  g_signal_calls = 0;
  g_tx_signal_calls = 0;
  g_modem_signal_calls = 0;
  g_tx_arm_calls = 0;
  g_tx_disarm_calls = 0;
  g_rx_modem_status_calls = 0;
  g_rx_modem_wait_calls = 0;
  g_rx_modem_cancel_calls = 0;
  g_rx_modem_counters_calls = 0;
  g_rx_errors_calls = 0;
  g_rx_errors_result = 0;
  g_rx_errors_mask = 0;
  g_rx_take_errors_calls = 0;
  g_rx_take_errors_result = 0;
  g_rx_take_errors_mask = 0;
  g_rx_modem_wait_result = 1;
  g_rx_modem_cancel_result = 0;
  g_rx_modem_counters_result = 0;
  memset(&g_rx_modem_counters, 0, sizeof(g_rx_modem_counters));
  g_notify_error = 0;
  g_signal_error = 0;
  g_tx_signal_error = 0;
  g_tx_arm_result = 1;
  g_board_tx_ready = 1;
  memset(&g_last_format, 0, sizeof(g_last_format));
  g_signal_fault = false;
}

static struct raspi4b_uart_manager_config_s config(void)
{
  return (struct raspi4b_uart_manager_config_s)
    {
      g_fdt, g_fdt_size, &g_cprman, 48000000u, 250000000u,
      500000000u, notify, (void *)0x1234u
    };
}

static void initialize(void)
{
  struct raspi4b_uart_manager_config_s cfg = config();
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == 0);
}

int main(void)
{
  struct raspi4b_uart_manager_config_s cfg = config();
  struct raspi4b_uart_manager_status_s status;

  reset();
  assert(raspi4b_uart_manager_initialize(NULL, &cfg) == -EINVAL);
  assert(raspi4b_uart_manager_initialize(&g_manager, NULL) == -EINVAL);
  cfg.fdt = NULL;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EINVAL);
  cfg = config(); cfg.notify = NULL;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EINVAL);
  cfg = config(); cfg.fdt_size = 0;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EINVAL);
  cfg = config(); cfg.cprman = NULL;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EINVAL);
  cfg = config(); cfg.maximum_uart_hz = 0;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EINVAL);
  cfg = config(); cfg.apb_minimum_hz = 0;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EINVAL);
  cfg = config(); cfg.apb_maximum_hz = cfg.apb_minimum_hz - 1u;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EINVAL);
  cfg = config(); g_interrupt = true;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EPERM);
  g_interrupt = false;
  assert(g_log_size == 0);
  assert(raspi4b_uart_manager_status(NULL, &status) == -ENODEV);
  assert(raspi4b_uart_manager_status(&g_manager, NULL) == -EINVAL);
  assert(raspi4b_uart_manager_close(&g_manager) == -ENODEV);
  assert(raspi4b_uart_manager_recover(&g_manager) == -ENODEV);
  assert(raspi4b_uart_manager_recover_close(&g_manager) == -ENODEV);

  reset();
  g_clock_init_error = -EIO;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EIO);
  assert(g_manager.identity == NULL);
  reset();
  g_irq_init_error = -ENODEV;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -ENODEV);
  assert(g_manager.identity == NULL);

  reset();
  initialize();
  assert(g_manager.ready && !g_manager.fault && g_manager.available == 0x03u &&
         g_manager.board_mask == 0x03u && g_manager.rx_mask == 0x03u &&
         g_manager.stream_mask == 0x03u &&
         strcmp(g_log, "ci0qa1qaDD") == 0);
  assert(g_manager.slots[0].board.clock_state == &g_manager.clock &&
         g_manager.slots[1].board.clock_state == &g_manager.clock &&
         g_manager.clock.identity == &g_manager.clock);
  assert(raspi4b_uart_manager_status(&g_manager, &status) == 0 &&
         status.ready && !status.fault && status.streams == 0x03u);
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EBUSY);

  g_log_size = 0; g_log[0] = 0;
  assert(g_ops[0].ready(g_ops[0].context) == -EINVAL);
  assert(g_ops[0].configure(g_ops[0].context, 115200u, true) == 0);
  assert(g_manager.slots[0].board.bus.uart.active &&
         g_manager.slots[0].rx.started &&
         strcmp(g_log, "fs") == 0);
  struct pl011_uart_format_s format = { 7u, true, true, true, false };
  assert(g_ops[0].configure_format(g_ops[0].context, 19200u, false,
                                   &format) == 0 &&
         g_last_format.data_bits == 7u && g_last_format.parity &&
         g_last_format.odd && g_last_format.two_stop &&
         !g_last_format.stick);
  uint8_t byte = 'q';
  assert(g_ops[0].write_ready(g_ops[0].context) == 1);
  assert(g_ops[0].write_byte(g_ops[0].context, byte) == 0);
  assert(g_ops[0].write_wait(g_ops[0].context) == 0 && g_tx_arm_calls == 0);
  g_tx_arm_result = 1;
  g_board_tx_ready = 0;
  assert(g_ops[0].write_wait(g_ops[0].context) == 1 &&
         g_manager.slots[0].rx.tx_waiting && g_tx_arm_calls == 1);
  assert(g_manager.slots[0].rx.tx_notify(
           g_manager.slots[0].rx.tx_argument) == 0 &&
         g_tx_signal_calls == 1);
  assert(g_ops[0].write_cancel(g_ops[0].context) == 0 &&
         !g_manager.slots[0].rx.tx_waiting && g_tx_disarm_calls == 1);
  g_board_tx_ready = 1;
  g_tx_signal_error = -EIO;
  assert(g_manager.slots[0].rx.tx_notify(
           g_manager.slots[0].rx.tx_argument) == -EIO &&
         g_tx_signal_calls == 2);
  g_tx_signal_error = 0;
  assert(g_ops[0].read(g_ops[0].context, &byte, 1, 1000) == 0 && byte == 'R');
  assert(g_ops[0].flush(g_ops[0].context, 1000) == 0);
  assert(g_ops[0].set_break(g_ops[0].context, true) == 0 &&
         g_board_break_calls == 1 && g_board_break_state);
  assert(g_ops[0].set_break(g_ops[0].context, false) == 0 &&
         g_board_break_calls == 2 && !g_board_break_state);
  assert(g_ops[0].modem_status != NULL && g_ops[0].set_rts != NULL);
  struct pl011_uart_modem_s modem = { false, false, false };
  g_board_modem = (struct pl011_uart_modem_s){ true, true, true };
  assert(g_ops[0].modem_status(g_ops[0].context, &modem) == 0 &&
         g_board_modem_calls == 1u && modem.cts && modem.rts &&
         modem.rts_known);
  assert(g_ops[0].set_rts(g_ops[0].context, true) == 0 &&
         g_board_set_rts_calls == 1u && g_board_rts_state);
  assert(g_ops[0].set_rts(g_ops[0].context, false) == 0 &&
         g_board_set_rts_calls == 2u && !g_board_rts_state);
  g_board_modem_result = -ENOTSUP;
  assert(g_ops[0].modem_status(g_ops[0].context, &modem) == -ENOTSUP &&
         g_board_modem_calls == 2u && !g_manager.slots[0].board.fault);
  g_board_set_rts_result = -EBUSY;
  assert(g_ops[0].set_rts(g_ops[0].context, true) == -EBUSY &&
         g_board_set_rts_calls == 3u && !g_manager.slots[0].board.fault);
  g_board_modem_result = 2;
  assert(g_ops[0].modem_status(g_ops[0].context, &modem) == -EIO);
  g_board_modem_result = -EIO;
  g_manager.slots[0].board.fault = true;
  assert(g_ops[0].modem_status(g_ops[0].context, &modem) == -EUCLEAN);
  g_manager.slots[0].board.fault = false;
  g_board_set_rts_result = -EIO;
  g_manager.irq.fault = true;
  assert(g_ops[0].set_rts(g_ops[0].context, true) == -EUCLEAN);
  g_manager.irq.fault = false;
  g_board_modem_result = 0;
  g_board_set_rts_result = 0;
  assert(g_ops[0].modem_wait != NULL &&
         g_ops[0].modem_cancel != NULL &&
         g_ops[0].modem_counters != NULL);
  assert(g_manager.slots[0].rx.modem_notify(
           g_manager.slots[0].rx.modem_argument) == 0 &&
         g_modem_signal_calls == 1u);
  g_board_modem = (struct pl011_uart_modem_s){ true, false, true };
  assert(g_ops[0].modem_wait(g_ops[0].context, &modem) == 1 &&
         modem.cts && g_rx_modem_wait_calls == 1u &&
         g_manager.slots[0].rx.modem_waiting);
  g_rx_modem_wait_result = 0;
  assert(g_ops[0].modem_wait(g_ops[0].context, &modem) == 0 &&
         g_rx_modem_wait_calls == 2u);
  g_rx_modem_wait_result = -EIO;
  assert(g_ops[0].modem_wait(g_ops[0].context, &modem) == -EUCLEAN);
  g_rx_modem_wait_result = 1;
  g_manager.slots[0].rx.fault = false;
  assert(g_ops[0].modem_cancel(g_ops[0].context) == 0 &&
         g_rx_modem_cancel_calls == 1u &&
         !g_manager.slots[0].rx.modem_waiting);
  g_rx_modem_cancel_result = -EIO;
  g_manager.slots[0].rx.fault = true;
  assert(g_ops[0].modem_cancel(g_ops[0].context) == -EUCLEAN);
  g_rx_modem_cancel_result = 0;
  g_manager.slots[0].rx.fault = false;
  g_rx_modem_counters =
    (struct raspi4b_uart_rx_counters_s){ 7, 11, 1, 2, 3, 4, 5 };
  struct pl011_uart_dev_counters_s lower_counts = { 0 };
  assert(g_ops[0].modem_counters(g_ops[0].context, &lower_counts) == 0 &&
         g_rx_modem_counters_calls == 1u &&
         lower_counts.cts == 7 && lower_counts.rx == 11 &&
         lower_counts.frame == 1 && lower_counts.overrun == 2 &&
         lower_counts.parity == 3 && lower_counts.brk == 4 &&
         lower_counts.buf_overrun == 5);
  g_rx_modem_counters_result = -ENOTSUP;
  assert(g_ops[0].modem_counters(g_ops[0].context,
           &lower_counts) == -ENOTSUP);
  g_rx_modem_counters_result = 0;
  uint32_t rx_errors = 0;
  g_rx_errors_mask = PL011_RX_ERROR_PARITY | PL011_RX_ERROR_OVERRUN;
  assert(g_ops[0].rx_errors(g_ops[0].context, &rx_errors) == 0 &&
         g_rx_errors_calls == 1u &&
         rx_errors == (PL011_RX_ERROR_PARITY | PL011_RX_ERROR_OVERRUN));
  g_rx_errors_result = -ENOTSUP;
  assert(g_ops[0].rx_errors(g_ops[0].context, &rx_errors) == -ENOTSUP);
  g_rx_errors_result = 0;
  assert(g_ops[0].rx_error_take(g_ops[0].context, 1u) == 0 &&
         g_rx_take_errors_calls == 1u &&
         g_rx_take_errors_mask == 1u);
  g_rx_take_errors_result = -EBUSY;
  assert(g_ops[0].rx_error_take(g_ops[0].context, 1u) == -EBUSY);
  g_rx_take_errors_result = 0;
  assert(g_board_write_calls == 1 && g_rx_read_calls == 1 &&
         g_board_flush_calls == 1);
  assert(g_ops[0].ready(g_ops[0].context) == 0);
  g_manager.slots[0].rx.receiver.head = 1u;
  assert(g_ops[0].ready(g_ops[0].context) == 1);
  assert(g_ops[0].discard(g_ops[0].context) == 0 &&
         g_manager.slots[0].rx.receiver.head == 0 &&
         g_rx_flush_calls == 1);
  assert(g_ops[0].ready(g_ops[0].context) == 0);
  assert(g_manager.slots[0].rx.receiver.notify(
           g_manager.slots[0].rx.receiver.arg) == 0);
  assert(g_notify_calls == 1 && g_signal_calls == 1 && !g_signal_fault);
  g_notify_error = -EIO;
  assert(g_manager.slots[0].rx.receiver.notify(
           g_manager.slots[0].rx.receiver.arg) == -EIO);
  assert(g_notify_calls == 2 && g_signal_calls == 2 && g_signal_fault);
  g_notify_error = 0;
  g_signal_error = -EIO;
  assert(g_manager.slots[0].rx.receiver.notify(
           g_manager.slots[0].rx.receiver.arg) == -EIO);
  assert(g_notify_calls == 3 && g_signal_calls == 3 && !g_signal_fault);
  g_signal_error = 0;
  g_manager.slots[0].rx.fault = true;
  assert(g_ops[0].ready(g_ops[0].context) == -EUCLEAN);
  g_manager.slots[0].rx.fault = false;
  g_manager.slots[0].board.bus.fault = true;
  assert(g_ops[0].write_ready(g_ops[0].context) == -EUCLEAN);
  assert(g_ops[0].recover(g_ops[0].context) == 0);
  assert(g_board_recover_calls == 1 && !g_manager.slots[0].rx.started);

  assert(g_ops[0].configure(g_ops[0].context, 115200u, false) == 0);
  g_rx_start_error[0] = -EIO;
  g_board_restore_error[0] = -EIO;
  assert(g_ops[0].configure(g_ops[0].context, 230400u, false) == -EUCLEAN);
  g_rx_start_error[0] = 0;
  g_board_restore_error[0] = 0;
  assert(g_ops[0].configure(g_ops[0].context, 230400u, false) == 0);
  assert(g_ops[0].restore(g_ops[0].context) == 0 &&
         !g_manager.slots[0].rx.started &&
         !g_manager.slots[0].board.bus.uart.active);

  g_manager.slots[0].stream.opens = 1;
  assert(raspi4b_uart_manager_close(&g_manager) == -EBUSY &&
         g_unregister_calls == 0);
  g_manager.slots[0].stream.opens = 0;
  g_manager.slots[0].stream.configured = true;
  assert(raspi4b_uart_manager_close(&g_manager) == -EBUSY &&
         g_unregister_calls == 0);
  g_manager.slots[0].stream.configured = false;
  g_log_size = 0; g_log[0] = 0;
  assert(raspi4b_uart_manager_close(&g_manager) == 0);
  assert(g_manager.identity == NULL && g_unregister_calls == 2 &&
         g_recover_unregister_calls == 0);
  assert(strstr(g_log, "EE") != NULL && g_log[g_log_size - 1u] == 'B');

  reset();
  initialize();
  g_manager.slots[0].stream.opens = 1;
  g_manager.slots[1].stream.opens = 1;
  assert(g_ops[0].configure(g_ops[0].context, 115200u, false) == 0);
  assert(g_ops[1].configure(g_ops[1].context, 115200u, false) == 0);
  g_manager.irq.fault = true;
  g_manager.irq.enabled = true;
  g_log_size = 0; g_log[0] = 0;
  assert(raspi4b_uart_manager_recover(&g_manager) == 0);
  assert(g_manager.ready && !g_manager.fault &&
         g_manager.stream_mask == 0x03u && g_manager.rx_mask == 0x03u &&
         g_manager.board_mask == 0x03u &&
         g_manager.slots[0].stream.identity == &g_manager.slots[0].stream &&
         g_manager.slots[1].stream.identity == &g_manager.slots[1].stream &&
         g_manager.slots[0].stream.registered &&
         g_manager.slots[1].stream.registered &&
         g_manager.slots[0].stream.fault && g_manager.slots[1].stream.fault &&
         !g_manager.slots[0].rx.started && !g_manager.slots[1].rx.started);
  assert(strstr(g_log, "J") != NULL && strstr(g_log, "c") != NULL);
  assert(g_ops[0].recover(g_ops[0].context) == 0 &&
         g_ops[1].recover(g_ops[1].context) == 0);
  g_manager.slots[0].stream.opens = 0;
  g_manager.slots[1].stream.opens = 0;
  g_manager.slots[0].stream.fault = false;
  g_manager.slots[1].stream.fault = false;
  assert(raspi4b_uart_manager_close(&g_manager) == 0);

  reset();
  initialize();
  g_manager.slots[0].stream.fault = true;
  g_manager.slots[1].stream.opens = 1;
  g_manager.irq.fault = true;
  assert(raspi4b_uart_manager_recover_close(&g_manager) == -EBUSY &&
         g_manager.identity == &g_manager && g_manager.stream_mask == 0x03u &&
         g_manager.slots[0].stream.registered &&
         g_manager.slots[1].stream.registered &&
         g_recover_unregister_calls == 0);
  g_manager.slots[1].stream.opens = 0;
  g_log_size = 0; g_log[0] = 0;
  assert(raspi4b_uart_manager_recover_close(&g_manager) == 0);
  assert(g_manager.identity == NULL && g_recover_unregister_calls == 2 &&
         strstr(g_log, "GG") != NULL && g_log[g_log_size - 1u] == 'B' &&
         g_manager.clock.identity == NULL &&
         g_manager.clock.acquired_mask == 0);

  reset();
  initialize();
  g_manager.slots[1].stream.opens = 1;
  g_manager.slots[0].rx.fault = true;
  assert(g_ops[0].recover(g_ops[0].context) == 0);
  assert(g_manager.ready && !g_manager.fault && g_manager.stream_mask == 0x03u &&
         g_manager.slots[0].rx.identity == &g_manager.slots[0].rx &&
         !g_manager.slots[0].rx.fault &&
         g_manager.slots[0].stream.fault && g_manager.slots[1].stream.fault &&
         g_manager.slots[1].stream.registered);
  g_manager.slots[1].stream.opens = 0;
  g_manager.slots[0].stream.opens = 0;
  g_manager.slots[0].stream.fault = false;
  g_manager.slots[1].stream.fault = false;
  assert(raspi4b_uart_manager_close(&g_manager) == 0);

  reset();
  initialize();
  g_manager.slots[0].stream.opens = 1;
  assert(g_ops[0].configure(g_ops[0].context, 115200u, false) == 0 &&
         g_manager.slots[0].rx.started &&
         (g_manager.irq.active & 0x01u) != 0);
  g_manager.slots[0].rx.fault = true;
  assert(g_ops[0].recover(g_ops[0].context) == 0);
  assert(g_manager.ready && !g_manager.fault &&
         !g_manager.slots[0].rx.started && !g_manager.slots[0].rx.fault &&
         g_manager.slots[0].stream.fault &&
         g_manager.slots[0].stream.registered);
  g_manager.slots[0].stream.opens = 0;
  g_manager.slots[0].stream.fault = false;
  g_manager.slots[1].stream.fault = false;
  assert(raspi4b_uart_manager_close(&g_manager) == 0);

  reset();
  initialize();
  assert(g_ops[0].configure(g_ops[0].context, 115200u, false) == 0 &&
         g_ops[1].configure(g_ops[1].context, 115200u, false) == 0);
  g_manager.fault = true;
  g_rx_stop_error[0] = -EIO;
  assert(raspi4b_uart_manager_recover_close(&g_manager) == 0);
  assert(g_manager.identity == NULL);

  reset();
  g_available = 0x0au;
  initialize();
  assert(g_manager.available == 0x0au && g_manager.board_mask == 0x0au &&
         g_manager.rx_mask == 0x0au && g_manager.stream_mask == 0x0au &&
         g_manager.slots[0].stream.identity == NULL &&
         g_manager.slots[1].stream.identity == &g_manager.slots[1].stream &&
         g_manager.slots[2].stream.identity == NULL &&
         g_manager.slots[3].stream.identity == &g_manager.slots[3].stream);
  assert(strcmp(g_manager.slots[1].stream.path, "/dev/ttyS3") == 0 &&
         strcmp(g_manager.slots[3].stream.path, "/dev/ttyS5") == 0);
  assert(raspi4b_uart_manager_close(&g_manager) == 0);

  reset();
  g_imsc[1] = 0x50u;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EBUSY);
  assert(g_manager.identity == NULL && g_manager.board_mask == 0 &&
         g_manager.rx_mask == 0 && g_manager.stream_mask == 0 &&
         strstr(g_log, "IuBB") != NULL);

  reset();
  initialize();
  g_irq_close_error = -EIO;
  assert(raspi4b_uart_manager_close(&g_manager) == -EIO &&
         g_manager.identity == &g_manager && g_manager.ready &&
         g_manager.fault && g_manager.stream_mask == 0);
  g_irq_close_error = 0;
  assert(raspi4b_uart_manager_recover_close(&g_manager) == 0 &&
         g_manager.identity == NULL);

  reset();
  initialize();
  g_manager.irq.fault = true;
  g_irq_recover_error = -EIO;
  assert(raspi4b_uart_manager_recover_close(&g_manager) == -EIO &&
         g_manager.identity == &g_manager && g_manager.fault &&
         g_manager.stream_mask == 0 &&
         g_manager.irq.identity == &g_manager.irq);
  g_irq_recover_error = 0;
  assert(raspi4b_uart_manager_recover_close(&g_manager) == 0 &&
         g_manager.identity == NULL);

  reset();
  g_board_init_error[1] = -EIO;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EIO);
  assert(g_manager.identity == NULL);
  reset();
  g_board_init_error[1] = -EUCLEAN;
  g_board_retain[1] = true;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -EUCLEAN);
  assert(g_manager.identity == &g_manager && g_manager.fault &&
         g_manager.ready && g_manager.board_mask == 0x03u);
  assert(raspi4b_uart_manager_recover_close(&g_manager) == 0 &&
         g_manager.identity == NULL);

  reset();
  g_register_error[1] = -ENOMEM;
  assert(raspi4b_uart_manager_initialize(&g_manager, &cfg) == -ENOMEM);
  assert(g_manager.identity == NULL && g_register_error[1] == -ENOMEM &&
         g_unregister_calls == 1);

  reset();
  initialize();
  g_interrupt = true;
  assert(raspi4b_uart_manager_close(&g_manager) == -EPERM);
  assert(raspi4b_uart_manager_recover(&g_manager) == -EPERM);
  assert(raspi4b_uart_manager_recover_close(&g_manager) == -EPERM);
  g_interrupt = false;
  assert(raspi4b_uart_manager_close(&g_manager) == 0);

  reset();
  assert(raspi4b_uart_manager_initialize_board(&g_manager, 48000000u,
                                               250000000u, 500000000u,
                                               notify, (void *)0x1234u) == 0);
  assert(g_manager.ready && g_manager.stream_mask == 0x03u &&
         raspi4b_uart_manager_close(&g_manager) == 0);

  puts("Pi 4B multi-instance UART manager tests passed.");
  return 0;
}
