/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/clock.h"
#include "sinxos/libs/serial/tioctl.h"
#include "sinxos/libs/mutex.h"
#include "sinxos/poll.h"
#include "drivers/serial/pl011_uart_dev.h"

#define TEST_TERMIOS_CBAUD 0010017u
#define TEST_TERMIOS_BOTHER 0010000u

static const struct file_operations *g_registered_ops;
static void *g_registered_device;
static char g_registered_path[64];
static unsigned int g_registered_mode;
static bool g_lock_held;
static bool g_fail_lock;
static bool g_fail_unlock;
static bool g_interrupt;
static int g_register_error;
static int g_unregister_result;
static unsigned int g_poll_notify_calls;
static int g_semaphore_count;
static int g_semaphore_init_error;
static unsigned int g_tickwait_calls;
static unsigned int g_write_wait_calls;
static unsigned int g_modem_wait_calls;
static uint32_t g_last_write_wait_ticks;
static uint32_t g_last_modem_wait_ticks;
static uint32_t g_last_wait_ticks;
static clock_t g_ticks;
static struct pl011_uart_dev_s *g_wait_device;
static int g_wait_mode;
static int g_write_wake_after;
static int g_write_event_wake;
static int g_modem_wait_mode;

bool up_interrupt_context(void) { return g_interrupt; }

int nxmutex_init(mutex_t *mutex) { *mutex = 0; return 0; }
int nxmutex_destroy(mutex_t *mutex) { (void)mutex; return 0; }
int nxmutex_lock(mutex_t *mutex)
{
  assert(!g_lock_held);
  if (g_fail_lock) return -EIO;
  *mutex = 1;
  g_lock_held = true;
  return 0;
}
int nxmutex_unlock(mutex_t *mutex)
{
  assert(g_lock_held);
  if (g_fail_unlock) return -EIO;
  *mutex = 0;
  g_lock_held = false;
  return 0;
}

int register_driver(const char *path, const struct file_operations *ops,
                    unsigned int mode, void *priv)
{
  assert(strlen(path) < sizeof(g_registered_path));
  if (g_register_error != 0) return g_register_error;
  assert(g_registered_ops == NULL);
  strcpy(g_registered_path, path);
  g_registered_ops = ops;
  g_registered_device = priv;
  g_registered_mode = mode;
  return 0;
}

int unregister_driver(const char *path)
{
  assert(g_registered_ops != NULL && strcmp(path, g_registered_path) == 0);
  if (g_unregister_result != 0)
    {
      int ret = g_unregister_result;
      g_unregister_result = 0;
      return ret;
    }
  g_registered_ops = NULL;
  g_registered_device = NULL;
  return 0;
}

void poll_notify(struct pollfd **fds, int count, pollevent_t events)
{
  assert(fds != NULL && *fds != NULL && count == 1);
  g_poll_notify_calls++;
  (*fds)->revents = events &
    ((*fds)->events | POLLERR | POLLHUP | POLLNVAL);
}

struct model_s
{
  uint8_t tx[PL011_UART_DEV_MAX_XFER];
  uint8_t rx[PL011_UART_DEV_MAX_XFER];
  size_t rx_offset;
  size_t tx_count;
  uint32_t baud_hz;
  bool flow_control;
  uint8_t data_bits;
  bool parity;
  bool odd;
  bool two_stop;
  bool stick;
  bool configured;
  unsigned int configures;
  unsigned int writes;
  unsigned int reads;
  unsigned int flushes;
  unsigned int break_calls;
  unsigned int modem_status_calls;
  unsigned int set_rts_calls;
  unsigned int discards;
  unsigned int restores;
  unsigned int recovers;
  unsigned int ready_calls;
  int ready_state;
  int ready_error;
  int ready_bytes;
  bool ready_limited;
  int tx_ready_state;
  int tx_quota;
  int write_arm_result;
  bool write_armed;
  bool break_active;
  bool modem_cts;
  bool modem_rts;
  bool modem_known;
  unsigned int write_arm_calls;
  unsigned int write_cancel_calls;
  int configure_error;
  int write_error;
  int read_error;
  int flush_error;
  int break_error;
  int modem_status_error;
  int set_rts_error;
  int modem_wait_error;
  int modem_cancel_error;
  int modem_counters_error;
  struct pl011_uart_dev_counters_s modem_counts;
  uint32_t rx_error_mask;
  int rx_errors_error;
  unsigned int rx_errors_calls;
  uint32_t rx_take_mask;
  int rx_take_error;
  unsigned int rx_take_calls;
  unsigned int modem_wait_calls;
  unsigned int modem_cancel_calls;
  unsigned int modem_counters_calls;
  bool modem_armed;
  int discard_error;
  int restore_error;
  int recover_error;
};

static struct model_s g_model;

int nxsem_init(sem_t *sem, int pshared, unsigned int value)
{
  assert(sem != NULL && pshared == 0);
  if (g_semaphore_init_error < 0) return g_semaphore_init_error;
  *sem = (int)value;
  g_semaphore_count = (int)value;
  return 0;
}

int nxsem_destroy(sem_t *sem) { (void)sem; return 0; }

int nxsem_post(sem_t *sem)
{
  assert(sem != NULL);
  *sem += 1;
  g_semaphore_count++;
  return 0;
}

int nxsem_get_value(sem_t *sem, int *value)
{
  assert(sem != NULL && value != NULL);
  *value = *sem;
  return 0;
}

clock_t clock_systime_ticks(void) { return g_ticks; }

int nxsem_tickwait(sem_t *sem, uint32_t delay)
{
  assert(g_wait_device != NULL && !g_lock_held && delay > 0);
  if (sem == &g_wait_device->write_wait)
    {
      assert(g_wait_device->write_waiters == 1);
      g_write_wait_calls++;
      g_last_write_wait_ticks = delay;
      if (g_model.write_armed && g_write_event_wake > 0 &&
          --g_write_event_wake == 0)
        {
          g_model.tx_ready_state = 1;
          assert(pl011_uart_dev_tx_signal(g_wait_device) == 0);
          assert(*sem == 1 && g_semaphore_count == 1);
          *sem = 0;
          g_semaphore_count = 0;
          return 0;
        }
      g_ticks += delay;
      if (g_write_wake_after > 0 && --g_write_wake_after == 0)
        {
          g_model.tx_ready_state = 1;
          g_model.tx_quota = 0;
        }
      return -ETIMEDOUT;
    }
  if (sem == &g_wait_device->modem_wait)
    {
      assert(g_wait_device->modem_waiters == 1);
      g_modem_wait_calls++;
      g_last_modem_wait_ticks = delay;
      if (g_modem_wait_mode == 1)
        {
          g_model.modem_cts = !g_model.modem_cts;
          assert(pl011_uart_dev_modem_signal(g_wait_device) == 0);
          assert(*sem == 1 && g_semaphore_count == 1);
          *sem = 0;
          g_semaphore_count = 0;
          return 0;
        }
      if (g_modem_wait_mode == 2)
        {
          return -EINTR;
        }
      if (g_modem_wait_mode == 5)
        {
          g_model.modem_cts = !g_model.modem_cts;
          return -ETIMEDOUT;
        }
      g_ticks += delay;
      return -ETIMEDOUT;
    }
  g_tickwait_calls++;
  g_last_wait_ticks = delay;
  switch (g_wait_mode)
    {
      case 1:
        g_model.ready_state = 1;
        assert(pl011_uart_dev_signal(g_wait_device, false) == 0);
        assert(*sem == 1 && g_semaphore_count == 1);
        *sem = 0;
        g_semaphore_count = 0;
        return 0;
      case 5:
        g_model.ready_limited = true;
        g_model.ready_bytes = 2;
        g_model.ready_state = 1;
        assert(pl011_uart_dev_signal(g_wait_device, false) == 0);
        assert(*sem == 1 && g_semaphore_count == 1);
        *sem = 0;
        g_semaphore_count = 0;
        return 0;
      case 2:
        g_model.ready_error = -EIO;
        return 0;
      case 3:
        return -ETIMEDOUT;
      case 4:
        return -EINTR;
      default:
        return -EIO;
    }
}

static int model_configure_format(
  void *context, uint32_t baud_hz, bool flow_control,
  const struct pl011_uart_format_s *format)
{
  assert(context == &g_model && !g_model.configured && format != NULL);
  g_model.configures++;
  if (g_model.configure_error != 0)
    {
      int ret = g_model.configure_error;
      g_model.configure_error = 0;
      return ret;
    }
  g_model.baud_hz = baud_hz;
  g_model.flow_control = flow_control;
  g_model.data_bits = format->data_bits;
  g_model.parity = format->parity;
  g_model.odd = format->odd;
  g_model.two_stop = format->two_stop;
  g_model.stick = format->stick;
  g_model.configured = true;
  return 0;
}

static int model_configure(void *context, uint32_t baud_hz,
                           bool flow_control)
{
  static const struct pl011_uart_format_s format8n1 =
    { 8u, false, false, false, false };
  return model_configure_format(context, baud_hz, flow_control, &format8n1);
}

static int model_write_ready(void *context)
{
  assert(context == &g_model && g_model.configured);
  return g_model.break_active ? 0 : g_model.tx_ready_state;
}

static int model_write_byte(void *context, uint8_t byte)
{
  assert(context == &g_model && g_model.configured && g_model.tx_ready_state &&
         !g_model.break_active);
  if (g_model.write_error != 0)
    {
      int ret = g_model.write_error;
      g_model.write_error = 0;
      return ret;
    }
  g_model.writes++;
  assert(g_model.tx_count < PL011_UART_DEV_MAX_XFER);
  g_model.tx[g_model.tx_count++] = byte;
  if (g_model.tx_quota > 0 && --g_model.tx_quota == 0)
    {
      g_model.tx_ready_state = 0;
    }
  return 0;
}

static int model_write_wait(void *context)
{
  assert(context == &g_model && g_model.configured);
  g_model.write_arm_calls++;
  if (g_model.write_arm_result > 0)
    {
      g_model.write_armed = true;
    }
  return g_model.write_arm_result;
}

static int model_write_cancel(void *context)
{
  assert(context == &g_model);
  g_model.write_cancel_calls++;
  g_model.write_armed = false;
  return 0;
}

static int model_read(void *context, uint8_t *bytes, size_t count,
                      unsigned int timeout_us)
{
  assert(context == &g_model && g_model.configured && bytes != NULL &&
         count >= 1u && count <= PL011_UART_DEV_MAX_XFER &&
         timeout_us >= 1u && timeout_us <= 1000000u);
  g_model.reads++;
  if (g_model.read_error != 0)
    {
      int ret = g_model.read_error;
      g_model.read_error = 0;
      memset(bytes, 0x5a, count);
      return ret;
    }
  assert(g_model.rx_offset + count <= sizeof(g_model.rx));
  memcpy(bytes, g_model.rx + g_model.rx_offset, count);
  g_model.rx_offset += count;
  if (g_model.ready_limited)
    {
      assert((int)count <= g_model.ready_bytes);
      g_model.ready_bytes -= (int)count;
      if (g_model.ready_bytes == 0)
        {
          g_model.ready_state = 0;
        }
    }
  return 0;
}

static int model_flush(void *context, unsigned int timeout_us)
{
  assert(context == &g_model && g_model.configured &&
         timeout_us >= 1u && timeout_us <= 1000000u);
  if (g_model.break_active) return -EBUSY;
  g_model.flushes++;
  if (g_model.flush_error != 0)
    {
      int ret = g_model.flush_error;
      g_model.flush_error = 0;
      return ret;
    }
  return 0;
}

static int model_set_break(void *context, bool enable)
{
  assert(context == &g_model && g_model.configured);
  g_model.break_calls++;
  if (g_model.break_error != 0)
    {
      int ret = g_model.break_error;
      g_model.break_error = 0;
      return ret;
    }
  g_model.break_active = enable;
  return 0;
}

static int model_modem_status(void *context,
                              struct pl011_uart_modem_s *modem)
{
  assert(context == &g_model && g_model.configured && modem != NULL);
  g_model.modem_status_calls++;
  if (g_model.modem_status_error != 0)
    {
      int ret = g_model.modem_status_error;
      g_model.modem_status_error = 0;
      return ret;
    }
  modem->cts = g_model.modem_cts;
  modem->rts = g_model.modem_rts;
  modem->rts_known = g_model.modem_known;
  return 0;
}

static int model_set_rts(void *context, bool asserted)
{
  assert(context == &g_model && g_model.configured);
  g_model.set_rts_calls++;
  if (g_model.set_rts_error != 0)
    {
      int ret = g_model.set_rts_error;
      g_model.set_rts_error = 0;
      return ret;
    }
  g_model.modem_rts = asserted;
  return 0;
}

static int model_modem_wait(void *context,
                            struct pl011_uart_modem_s *modem)
{
  assert(context == &g_model && g_model.configured && modem != NULL);
  g_model.modem_wait_calls++;
  if (g_model.modem_wait_error != 0)
    {
      int ret = g_model.modem_wait_error;
      g_model.modem_wait_error = 0;
      return ret;
    }
  modem->cts = g_model.modem_cts;
  modem->rts = g_model.modem_rts;
  modem->rts_known = g_model.modem_known;
  if (g_modem_wait_mode == 3)
    {
      g_model.modem_cts = !g_model.modem_cts;
      return 0;
    }
  if (g_modem_wait_mode == 4)
    {
      g_model.modem_cts = !g_model.modem_cts;
      modem->cts = g_model.modem_cts;
      return 1;
    }
  if (g_modem_wait_mode == 6)
    {
      return 2;
    }
  g_model.modem_armed = true;
  return 1;
}

static int model_modem_cancel(void *context)
{
  assert(context == &g_model);
  g_model.modem_cancel_calls++;
  if (g_model.modem_cancel_error != 0)
    {
      int ret = g_model.modem_cancel_error;
      g_model.modem_cancel_error = 0;
      return ret;
    }
  g_model.modem_armed = false;
  return 0;
}

static int model_modem_counters(
  void *context, struct pl011_uart_dev_counters_s *counters)
{
  assert(context == &g_model && g_model.configured && counters != NULL);
  g_model.modem_counters_calls++;
  if (g_model.modem_counters_error != 0)
    {
      int ret = g_model.modem_counters_error;
      g_model.modem_counters_error = 0;
      return ret;
    }
  *counters = g_model.modem_counts;
  return 0;
}

static int model_rx_errors(void *context, uint32_t *mask)
{
  assert(context == &g_model && g_model.configured && mask != NULL);
  g_model.rx_errors_calls++;
  if (g_model.rx_errors_error != 0)
    {
      int ret = g_model.rx_errors_error;
      g_model.rx_errors_error = 0;
      return ret;
    }
  *mask = g_model.rx_error_mask;
  return 0;
}

static int model_rx_error_take(void *context, uint32_t allowed_mask)
{
  assert(context == &g_model);
  g_model.rx_take_calls++;
  g_model.rx_take_mask = allowed_mask;
  if (g_model.rx_take_error != 0)
    {
      int ret = g_model.rx_take_error;
      g_model.rx_take_error = 0;
      return ret;
    }
  if ((g_model.rx_error_mask & ~allowed_mask) != 0)
    {
      return -EBUSY;
    }
  g_model.rx_error_mask = 0;
  return 0;
}

static int model_discard(void *context)
{
  assert(context == &g_model && g_model.configured);
  g_model.discards++;
  if (g_model.discard_error != 0)
    {
      int ret = g_model.discard_error;
      g_model.discard_error = 0;
      return ret;
    }
  return 0;
}

static int model_restore(void *context)
{
  assert(context == &g_model && g_model.configured);
  g_model.restores++;
  if (g_model.restore_error != 0)
    {
      int ret = g_model.restore_error;
      g_model.restore_error = 0;
      return ret;
    }
  g_model.configured = false;
  g_model.break_active = false;
  return 0;
}

static int model_recover(void *context)
{
  assert(context == &g_model);
  g_model.recovers++;
  if (g_model.recover_error != 0)
    {
      int ret = g_model.recover_error;
      g_model.recover_error = 0;
      return ret;
    }
  g_model.configured = false;
  g_model.break_active = false;
  return 0;
}

static int model_ready(void *context)
{
  assert(context == &g_model && g_model.configured);
  g_model.ready_calls++;
  if (g_model.ready_error != 0)
    {
      int ret = g_model.ready_error;
      g_model.ready_error = 0;
      return ret;
    }
  if (g_model.ready_limited)
    {
      return g_model.ready_bytes > 0;
    }
  return g_model.ready_state;
}

static const struct pl011_uart_dev_ops_s g_ops =
{
  model_configure, model_configure_format, model_write_ready,
  model_write_byte, model_write_wait, model_write_cancel, model_read,
  model_flush, model_set_break, model_modem_status, model_set_rts,
  model_modem_wait, model_modem_cancel, model_modem_counters,
  model_rx_errors, model_rx_error_take, model_discard, model_restore, model_recover,
  model_ready, &g_model
};

static void reset(void)
{
  memset(&g_model, 0, sizeof(g_model));
  g_model.tx_ready_state = 1;
  g_model.modem_cts = true;
  g_model.modem_known = true;
  for (unsigned int i = 0; i < PL011_UART_DEV_MAX_XFER; i++)
    {
      g_model.rx[i] = (uint8_t)(i * 3u + 1u);
    }
  g_lock_held = false;
  g_fail_lock = false;
  g_fail_unlock = false;
  g_interrupt = false;
  g_register_error = 0;
  g_unregister_result = 0;
  g_poll_notify_calls = 0;
  g_semaphore_count = 0;
  g_semaphore_init_error = 0;
  g_tickwait_calls = 0;
  g_write_wait_calls = 0;
  g_modem_wait_calls = 0;
  g_last_write_wait_ticks = 0;
  g_last_modem_wait_ticks = 0;
  g_last_wait_ticks = 0;
  g_ticks = 1u;
  g_wait_device = NULL;
  g_wait_mode = 0;
  g_write_wake_after = 0;
  g_write_event_wake = 0;
  g_modem_wait_mode = 0;
}

static struct pl011_uart_dev_config_s config(uint32_t baud, bool flow)
{
  return (struct pl011_uart_dev_config_s)
    { baud, 1000u, (uint8_t)flow, { 0, 0, 0 } };
}

static struct termios raw_termios(uint8_t vmin, uint8_t vtime)
{
  struct termios result = { 0 };
  result.c_cflag = CS8 | CREAD | CLOCAL | B230400;
  result.c_cc[VMIN] = vmin;
  result.c_cc[VTIME] = vtime;
  result.c_speed = 230400u;
  return result;
}

static void test_modem_wait(void)
{
  struct pl011_uart_dev_s dev;
  struct inode inode = { 0 };
  struct file file = { 0 };
  struct pl011_uart_dev_config_s cfg = config(115200u, false);
  struct serial_icounter_struct counts;
  uint8_t byte = 'm';

  reset();
  memset(&dev, 0, sizeof(dev));
  inode.i_private = &dev;
  file.f_inode = &inode;
  file.f_oflags = O_RDWR;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &g_ops) == 0);
  assert(g_registered_ops->open(&file) == 0);
  g_wait_device = &dev;

  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT, 0) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_DSR) == -ENOTSUP);
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_CTS) == -EAGAIN);
  assert(g_registered_ops->ioctl(&file, TIOCGICOUNT, 0) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, TIOCGICOUNT,
           (unsigned long)&dev) == -EINVAL);
  memset(&counts, 0xaa, sizeof(counts));
  assert(g_registered_ops->ioctl(&file, TIOCGICOUNT,
           (unsigned long)&counts) == -EAGAIN);

  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  g_model.modem_counts =
    (struct pl011_uart_dev_counters_s){ 3, 10, 1, 2, 3, 4, 5 };
  assert(g_registered_ops->ioctl(&file, TIOCGICOUNT,
           (unsigned long)&counts) == 0 &&
         counts.cts == 3 && counts.rx == 10 && counts.tx == 0 &&
         counts.dsr == 0 && counts.rng == 0 && counts.dcd == 0 &&
         counts.frame == 1 && counts.overrun == 2 &&
         counts.parity == 3 && counts.brk == 4 &&
         counts.buf_overrun == 5);
  for (unsigned int i = 0; i < sizeof(counts.reserved) /
                                      sizeof(counts.reserved[0]); i++)
    {
      assert(counts.reserved[i] == 0);
    }
  assert(g_registered_ops->write(&file, (char *)&byte, 0) == 0);
  assert(g_registered_ops->write(&file, (char *)&byte, 1) == 1);
  assert(g_registered_ops->ioctl(&file, TIOCGICOUNT,
           (unsigned long)&counts) == 0 && counts.tx == 1);
  g_model.modem_counts.cts = UINT32_MAX;
  g_model.modem_counts.rx = UINT32_MAX - 1u;
  assert(g_registered_ops->ioctl(&file, TIOCGICOUNT,
           (unsigned long)&counts) == 0 &&
         counts.cts == 2147483647 && counts.rx == 2147483647);
  g_model.modem_counts =
    (struct pl011_uart_dev_counters_s){ 3, 10, 1, 2, 3, 4, 5 };

  g_model.modem_counters_error = -EBUSY;
  memset(&counts, 0xaa, sizeof(counts));
  assert(g_registered_ops->ioctl(&file, TIOCGICOUNT,
           (unsigned long)&counts) == -EBUSY && !dev.fault &&
         counts.cts == (int)0xaaaaaaaa);
  g_model.modem_counters_error = -EIO;
  assert(g_registered_ops->ioctl(&file, TIOCGICOUNT,
           (unsigned long)&counts) == -EIO && dev.fault);
  assert(g_registered_ops->ioctl(&file, TIOCGICOUNT,
           (unsigned long)&counts) == -EUCLEAN);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0 &&
         g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);

  uint32_t rx_errors = 0;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RX_ERRORS, 0) ==
         -EINVAL);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RX_ERRORS,
           (unsigned long)&dev) == -EINVAL);
  g_model.rx_error_mask = PL011_RX_ERROR_FRAME | PL011_RX_ERROR_BREAK;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RX_ERRORS,
           (unsigned long)&rx_errors) == 0 &&
         rx_errors == (PL011_RX_ERROR_FRAME | PL011_RX_ERROR_BREAK));
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RX_ERRORS,
           (unsigned long)&rx_errors) == 0 &&
         rx_errors == (PL011_RX_ERROR_FRAME | PL011_RX_ERROR_BREAK));
  g_model.rx_errors_error = -EBUSY;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RX_ERRORS,
           (unsigned long)&rx_errors) == -EBUSY && !dev.fault);
  g_model.rx_errors_error = -EIO;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RX_ERRORS,
           (unsigned long)&rx_errors) == -EIO && dev.fault);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0 &&
         g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);

  g_modem_wait_mode = 1;
  unsigned int wait_calls = g_model.modem_wait_calls;
  unsigned int cancel_calls = g_model.modem_cancel_calls;
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_CTS) == 0 && !g_model.modem_cts &&
         g_model.modem_wait_calls == wait_calls + 1u &&
         g_model.modem_cancel_calls == cancel_calls + 1u &&
         !g_model.modem_armed && dev.modem_waiters == 0 &&
         !dev.fault && !g_lock_held);
  g_modem_wait_mode = 3;
  wait_calls = g_model.modem_wait_calls;
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_CTS) == 0 && g_model.modem_cts &&
         g_model.modem_wait_calls == wait_calls + 1u &&
         dev.modem_waiters == 0 && !dev.fault);
  g_modem_wait_mode = 4;
  g_ticks = 1u;
  wait_calls = g_model.modem_wait_calls;
  cancel_calls = g_model.modem_cancel_calls;
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_CTS) == 0 && !g_model.modem_cts &&
         g_model.modem_wait_calls == wait_calls + 1u &&
         g_model.modem_cancel_calls == cancel_calls + 1u &&
         !g_model.modem_armed && dev.modem_waiters == 0 &&
         !dev.fault && !g_lock_held && g_ticks == 1u);
  g_modem_wait_mode = 0;
  g_ticks = 1u;
  wait_calls = g_model.modem_wait_calls;
  cancel_calls = g_model.modem_cancel_calls;
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_CTS) == -ETIMEDOUT &&
         g_model.modem_wait_calls == wait_calls + 1u &&
         g_model.modem_cancel_calls == cancel_calls + 1u &&
         g_last_modem_wait_ticks == USEC2TICK(cfg.timeout_us) &&
         !g_model.modem_armed && !dev.fault);
  g_modem_wait_mode = 5;
  g_ticks = 1u;
  wait_calls = g_model.modem_wait_calls;
  cancel_calls = g_model.modem_cancel_calls;
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_CTS) == 0 && g_model.modem_cts &&
         g_model.modem_wait_calls == wait_calls + 1u &&
         g_model.modem_cancel_calls == cancel_calls + 1u &&
         !g_model.modem_armed && dev.modem_waiters == 0 &&
         !dev.fault);
  g_modem_wait_mode = 2;
  wait_calls = g_model.modem_wait_calls;
  cancel_calls = g_model.modem_cancel_calls;
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_CTS) == -EINTR &&
         g_model.modem_wait_calls == wait_calls + 1u &&
         g_model.modem_cancel_calls == cancel_calls + 1u &&
         !g_model.modem_armed && !dev.fault);

  dev.ops.modem_wait = NULL;
  dev.ops.modem_cancel = NULL;
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_CTS) == -ENOTSUP);
  dev.ops.modem_wait = model_modem_wait;
  dev.ops.modem_cancel = model_modem_cancel;
  dev.modem_waiters = 1;
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_CTS) == -EBUSY);
  dev.modem_waiters = 0;

  g_modem_wait_mode = 0;
  g_modem_wait_mode = 6;
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_CTS) == -EIO && dev.fault &&
         dev.modem_waiters == 0);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0 &&
         g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  g_modem_wait_mode = 0;
  g_model.modem_wait_error = -EIO;
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_CTS) == -EIO && dev.fault);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0 &&
         g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  g_modem_wait_mode = 1;
  g_model.modem_cancel_error = -EIO;
  assert(g_registered_ops->ioctl(&file, TIOCMIWAIT,
           TIOCM_CTS) == -EIO && dev.fault);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0);
  assert(g_registered_ops->close(&file) == 0);
  assert(pl011_uart_dev_unregister(&dev) == 0);
}

static void test_ignbrk(void)
{
  struct pl011_uart_dev_s dev;
  struct inode inode = { 0 };
  struct file file = { 0 };
  struct pl011_uart_dev_config_s cfg = config(115200u, false);
  struct termios termios = { 0 };
  uint8_t byte = 0;

  reset();
  memset(&dev, 0, sizeof(dev));
  inode.i_private = &dev;
  file.f_inode = &inode;
  file.f_oflags = O_RDWR;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &g_ops) == 0);
  assert(g_registered_ops->open(&file) == 0);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&termios) == 0);
  termios.c_iflag = IGNBRK | BRKINT;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&termios) == -EINVAL);
  termios.c_iflag = IGNBRK;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&termios) == 0);
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&termios) == 0 &&
         termios.c_iflag == IGNBRK);
  g_model.read_error = -EIO;
  g_model.rx_error_mask = PL011_RX_ERROR_BREAK;
  g_model.ready_state = 1;
  uint32_t take_before = g_model.rx_take_calls;
  assert(g_registered_ops->read(&file, (char *)&byte, 1) == 1 &&
         g_model.rx_take_calls == take_before + 1u &&
         g_model.rx_take_mask == PL011_RX_ERROR_BREAK);
  g_model.read_error = -EIO;
  g_model.rx_error_mask = PL011_RX_ERROR_BREAK | PL011_RX_ERROR_FRAME;
  assert(g_registered_ops->read(&file, (char *)&byte, 1) == -EIO);
  g_model.rx_take_error = -EUCLEAN;
  g_model.read_error = -EIO;
  g_model.rx_error_mask = PL011_RX_ERROR_BREAK;
  assert(g_registered_ops->read(&file, (char *)&byte, 1) == -EUCLEAN &&
         dev.fault);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  g_model.rx_take_error = -EIO;
  g_model.read_error = -EIO;
  g_model.rx_error_mask = PL011_RX_ERROR_BREAK;
  assert(g_registered_ops->read(&file, (char *)&byte, 1) == -EIO &&
         !dev.fault);
  g_model.rx_take_error = -EBUSY;
  g_model.read_error = -EIO;
  g_model.rx_error_mask = PL011_RX_ERROR_BREAK | PL011_RX_ERROR_FRAME;
  assert(g_registered_ops->read(&file, (char *)&byte, 1) == -EIO &&
         !dev.fault);
  assert(g_registered_ops->close(&file) == 0);
  assert(pl011_uart_dev_unregister(&dev) == 0);
}

static void test_istrip(void)
{
  struct pl011_uart_dev_s dev;
  struct inode inode = { 0 };
  struct file file = { 0 };
  struct pl011_uart_dev_config_s cfg = config(115200u, false);
  struct termios termios = { 0 };
  uint8_t byte = 0;

  reset();
  memset(&dev, 0, sizeof(dev));
  inode.i_private = &dev;
  file.f_inode = &inode;
  file.f_oflags = O_RDWR;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &g_ops) == 0);
  assert(g_registered_ops->open(&file) == 0);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&termios) == 0);
  termios.c_iflag = ISTRIP | INPCK;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&termios) == -EINVAL);
  termios.c_iflag = ISTRIP;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&termios) == 0);
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&termios) == 0 &&
         termios.c_iflag == ISTRIP);
  g_model.rx[g_model.rx_offset] = 0xff;
  g_model.ready_state = 1;
  assert(g_registered_ops->read(&file, (char *)&byte, 1) == 1 &&
         byte == 0x7f);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0);
  assert(g_registered_ops->close(&file) == 0);
  assert(pl011_uart_dev_unregister(&dev) == 0);
}

static void test_crlf_map(void)
{
  struct pl011_uart_dev_s dev;
  struct inode inode = { 0 };
  struct file file = { 0 };
  struct pl011_uart_dev_config_s cfg = config(115200u, false);
  struct termios termios = { 0 };
  uint8_t byte = 0;

  reset();
  memset(&dev, 0, sizeof(dev));
  inode.i_private = &dev;
  file.f_inode = &inode;
  file.f_oflags = O_RDWR;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &g_ops) == 0);
  assert(g_registered_ops->open(&file) == 0);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&termios) == 0);
  g_model.ready_state = 1;

  termios.c_iflag = ICRNL;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&termios) == 0);
  g_model.rx[g_model.rx_offset] = '\r';
  assert(g_registered_ops->read(&file, (char *)&byte, 1) == 1 &&
         byte == '\n');

  termios.c_iflag = INLCR;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&termios) == 0);
  g_model.rx[g_model.rx_offset] = '\n';
  assert(g_registered_ops->read(&file, (char *)&byte, 1) == 1 &&
         byte == '\r');

  g_model.rx_offset = 0;
  termios.c_iflag = IGNCR | ISTRIP;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&termios) == 0);
  g_model.rx[g_model.rx_offset] = '\r';
  g_model.rx[g_model.rx_offset + 1u] = 'z';
  assert(g_registered_ops->read(&file, (char *)&byte, 1) == 1 &&
         byte == 'z');

  g_model.rx_offset = 0;
  termios.c_iflag = ICRNL | ISTRIP;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&termios) == 0);
  g_model.rx[g_model.rx_offset] = 0x8d;
  assert(g_registered_ops->read(&file, (char *)&byte, 1) == 1 &&
         byte == '\r');

  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0);
  assert(g_registered_ops->close(&file) == 0);
  assert(pl011_uart_dev_unregister(&dev) == 0);
}

int main(void)
{
  struct pl011_uart_dev_s dev;
  struct inode inode = { 0 };
  struct file file = { 0 }, second = { 0 };
  struct pl011_uart_dev_config_s cfg, got;
  struct pl011_uart_dev_status_s status;
  struct pollfd pollfd = { 0 };
  struct termios termios;
  uint8_t tx[PL011_UART_DEV_MAX_XFER];
  uint8_t rx[PL011_UART_DEV_MAX_XFER];
  int modem_bits;
  int modem_request;

  test_modem_wait();
  test_ignbrk();
  test_istrip();
  test_crlf_map();
  reset();
  memset(&dev, 0, sizeof(dev));
  inode.i_private = &dev;
  file.f_inode = &inode;
  second.f_inode = &inode;
  assert(pl011_uart_dev_signal(&dev, false) == -ENODEV);
  for (unsigned int i = 0; i < sizeof(tx); i++) tx[i] = (uint8_t)i;

  assert(pl011_uart_dev_register(NULL, "/dev/ttyS2", &g_ops) == -EINVAL);
  assert(pl011_uart_dev_register(&dev, NULL, &g_ops) == -EINVAL);
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", NULL) == -EINVAL);
  assert(pl011_uart_dev_register(&dev, "dev/ttyS2", &g_ops) == -EINVAL);
  assert(pl011_uart_dev_register(&dev, "/dev/", &g_ops) == -EINVAL);
  assert(pl011_uart_dev_register(&dev, "/dev/a/b", &g_ops) == -EINVAL);
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2/", &g_ops) == -EINVAL);
  struct pl011_uart_dev_ops_s bad = g_ops;
  bad.configure = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.configure_format = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.write_ready = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.write_byte = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.write_wait = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.write_cancel = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.read = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.flush = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.set_break = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.modem_wait = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.modem_cancel = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.discard = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.restore = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.recover = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  bad = g_ops; bad.ready = NULL;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &bad) == -EINVAL);
  g_register_error = -EIO;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &g_ops) == -EIO &&
         dev.identity == NULL && !dev.registered);
  g_register_error = 1;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &g_ops) == -EIO &&
         dev.identity == NULL && !dev.registered);
  g_register_error = 0;
  g_semaphore_init_error = -ENOMEM;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &g_ops) == -ENOMEM &&
         dev.identity == NULL && !dev.registered &&
         g_registered_ops == NULL);
  g_semaphore_init_error = 0;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &g_ops) == 0);
  assert(g_registered_ops != NULL && g_registered_device == &dev &&
         g_registered_mode == 0666 &&
         strcmp(g_registered_path, "/dev/ttyS2") == 0);
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &g_ops) == -EBUSY);

  file.f_oflags = O_RDWR;
  assert(g_registered_ops->open(&file) == 0 && dev.opens == 1);
  g_wait_device = &dev;
  pollfd.events = POLLIN | POLLOUT;
  pollfd.revents = 0;
  assert(g_registered_ops->poll(&file, NULL, true) == -EINVAL);
  assert(g_registered_ops->poll(&file, &pollfd, true) == 0 &&
         pollfd.revents == POLLERR && !dev.fault && dev.poll == &pollfd &&
         pollfd.priv == &dev && g_model.ready_calls == 0);
  assert(g_registered_ops->poll(&file, &pollfd, false) == 0 &&
         dev.poll == NULL && pollfd.priv == NULL);
  assert(g_registered_ops->poll(&file, &pollfd, false) == -EINVAL);
  assert(pl011_uart_dev_unregister(&dev) == -EBUSY);
  second.f_oflags = O_RDWR;
  assert(g_registered_ops->open(&second) == -EBUSY && dev.opens == 1);
  file.f_oflags = O_RDWR | O_TRUNC;
  assert(g_registered_ops->open(&file) == -EINVAL);
  file.f_oflags = O_RDWR;

  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_STATUS,
           (unsigned long)&status) == 0 && status.opens == 1 &&
         !status.configured && !status.fault && status.baud_hz == 0);
  memset(&got, 0xaa, sizeof(got));
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_GET_CONFIG,
           (unsigned long)&got) == -EAGAIN);
  memset(&got, 0xaa, sizeof(got));
  assert(memcmp(&got, &(struct pl011_uart_dev_config_s){0}, sizeof(got)) != 0);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_STATUS, 0) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_GET_CONFIG,
           (unsigned long)&dev) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, 0x7777, 0) == -ENOTTY);
  assert(g_registered_ops->ioctl(&file, TIOCSBRK, 0) == -EAGAIN);
  assert(g_registered_ops->ioctl(&file, TIOCCBRK, 0) == 0);
  assert(g_registered_ops->ioctl(&file, TIOCSBRK, 1) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, TCSBRK, 0) == -EAGAIN);
  modem_bits = 0x55aa;
  assert(g_registered_ops->ioctl(&file, TIOCMGET, 0) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, TIOCMGET,
           (unsigned long)(UINTPTR_MAX - 1u)) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, TIOCMGET,
           (unsigned long)&dev) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, TIOCMGET,
           (unsigned long)&modem_bits) == -EAGAIN && modem_bits == 0x55aa);
  assert(g_registered_ops->ioctl(&file, TIOCMSET, 0) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)(UINTPTR_MAX - 1u)) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&dev) == -EINVAL);
  modem_request = TIOCM_RTS;
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&modem_request) == -EAGAIN);
  assert(g_registered_ops->ioctl(&file, TIOCMBIS,
           (unsigned long)&modem_request) == -EAGAIN);
  assert(g_registered_ops->ioctl(&file, TIOCMBIC,
           (unsigned long)&modem_request) == -EAGAIN);
  modem_request = TIOCM_DTR;
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&modem_request) == -ENOTSUP);
  assert(g_registered_ops->ioctl(&file, TIOCMBIS,
           (unsigned long)&modem_request) == -ENOTSUP);
  assert(g_registered_ops->ioctl(&file, TIOCMBIC,
           (unsigned long)&modem_request) == -ENOTSUP);
  modem_request = 0;
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&modem_request) == -EAGAIN);
  assert(g_registered_ops->ioctl(&file, TIOCMBIS,
           (unsigned long)&modem_request) == -EAGAIN);
  assert(g_registered_ops->ioctl(&file, TIOCMBIC,
           (unsigned long)&modem_request) == -EAGAIN);
  assert(!dev.fault && g_model.break_calls == 0);
  assert(g_model.modem_status_calls == 0 && g_model.set_rts_calls == 0);

  memset(&termios, 0, sizeof(termios));
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&termios) == 0);
  assert(termios.c_speed == PL011_UART_DEV_DEFAULT_BAUD_HZ &&
         termios.c_cflag == (CS8 | CREAD | CLOCAL | B115200) &&
         termios.c_cc[VMIN] == 1 && termios.c_cc[VTIME] == 0 &&
         termios.c_iflag == 0 && termios.c_oflag == 0 &&
         termios.c_lflag == 0);
  assert(g_registered_ops->ioctl(&file, TCGETS, 0) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&dev) == -EINVAL);
  struct termios badtermios = termios;
  badtermios.c_iflag = IGNBRK | BRKINT;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&badtermios) == -EINVAL);
  badtermios = termios;
  badtermios.c_oflag = 1u;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&badtermios) == -EINVAL);
  badtermios = termios;
  badtermios.c_lflag = 1u;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&badtermios) == -EINVAL);
  badtermios = termios;
  badtermios.c_cflag |= PARODD;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&badtermios) == -EINVAL);
  badtermios = termios;
  badtermios.c_cflag &= ~CREAD;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&badtermios) == -EINVAL);
  badtermios = termios;
  badtermios.c_cflag &= ~CLOCAL;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&badtermios) == -EINVAL);
  badtermios = termios;
  badtermios.c_cflag |= 1u << 20;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&badtermios) == -EINVAL);
  badtermios = termios;
  badtermios.c_cflag |= CCTS_OFLOW;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&badtermios) == -EINVAL);
  badtermios = termios;
  badtermios.c_speed = 0;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&badtermios) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&dev) == -EINVAL);
  assert(!dev.configured && g_model.configures == 0);

  badtermios = termios;
  badtermios.c_iflag = IGNBRK;
  cfg = config(115200u, true);
  cfg.baud_hz = 0;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == -EINVAL);
  cfg = config(115200u, true); cfg.timeout_us = 0;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == -EINVAL);
  cfg = config(115200u, true); cfg.timeout_us = 1000001u;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == -EINVAL);
  cfg = config(115200u, true); cfg.flow_control = 2u;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == -EINVAL);
  cfg = config(115200u, true); cfg.reserved[1] = 1u;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == -EINVAL);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&dev) == -EINVAL);
  cfg = config(115200u, false);
  g_model.configure_error = -ERANGE;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == -ERANGE && !dev.fault &&
         !dev.configured);
  g_model.configure_error = -EIO;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == -EIO && dev.fault && !dev.configured);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_GET_CONFIG,
           (unsigned long)&got) == -EUCLEAN);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0 &&
         !dev.fault && g_model.recovers == 1);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0 && dev.configured &&
         g_model.configured && g_model.baud_hz == 115200u &&
         !g_model.flow_control);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_GET_CONFIG,
           (unsigned long)&got) == 0 &&
         memcmp(&got, &cfg, sizeof(cfg)) == 0);
  modem_bits = 0x55aa;
  assert(g_registered_ops->ioctl(&file, TIOCMGET,
           (unsigned long)&modem_bits) == 0 && modem_bits == TIOCM_CTS &&
         g_model.modem_status_calls == 1u);
  modem_request = 0;
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&modem_request) == 0 && !g_model.modem_rts &&
         g_model.set_rts_calls == 1u);
  modem_request = TIOCM_RTS;
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&modem_request) == 0 && g_model.modem_rts &&
         g_model.set_rts_calls == 2u);
  assert(g_registered_ops->ioctl(&file, TIOCMGET,
           (unsigned long)&modem_bits) == 0 &&
         modem_bits == (TIOCM_CTS | TIOCM_RTS));
  assert(g_registered_ops->ioctl(&file, TIOCMBIC,
           (unsigned long)&modem_request) == 0 && !g_model.modem_rts);
  assert(g_registered_ops->ioctl(&file, TIOCMBIS,
           (unsigned long)&modem_request) == 0 && g_model.modem_rts);
  unsigned int rts_calls = g_model.set_rts_calls;
  modem_request = 0;
  assert(g_registered_ops->ioctl(&file, TIOCMBIS,
           (unsigned long)&modem_request) == 0 &&
         g_model.set_rts_calls == rts_calls);
  assert(g_registered_ops->ioctl(&file, TIOCMBIC,
           (unsigned long)&modem_request) == 0 &&
         g_model.set_rts_calls == rts_calls);
  modem_request = TIOCM_DTR | TIOCM_DSR | TIOCM_CAR | TIOCM_RNG | TIOCM_RTS;
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&modem_request) == -ENOTSUP &&
         g_registered_ops->ioctl(&file, TIOCMBIS,
           (unsigned long)&modem_request) == -ENOTSUP &&
         g_registered_ops->ioctl(&file, TIOCMBIC,
           (unsigned long)&modem_request) == -ENOTSUP &&
         g_model.set_rts_calls == rts_calls && !dev.fault);
  g_model.modem_known = false;
  g_model.modem_rts = true;
  assert(g_registered_ops->ioctl(&file, TIOCMGET,
           (unsigned long)&modem_bits) == 0 && modem_bits == TIOCM_CTS);
  g_model.modem_known = true;
  g_model.modem_rts = false;

  unsigned int modem_calls = g_model.modem_status_calls;
  g_model.modem_status_error = -EBUSY;
  modem_bits = 0x1234;
  assert(g_registered_ops->ioctl(&file, TIOCMGET,
           (unsigned long)&modem_bits) == -EBUSY && modem_bits == 0x1234 &&
         g_model.modem_status_calls == modem_calls + 1u && !dev.fault);
  modem_calls = g_model.modem_status_calls;
  g_model.modem_status_error = -ENOTSUP;
  assert(g_registered_ops->ioctl(&file, TIOCMGET,
           (unsigned long)&modem_bits) == -ENOTSUP &&
         g_model.modem_status_calls == modem_calls + 1u && !dev.fault);
  rts_calls = g_model.set_rts_calls;
  g_model.set_rts_error = -EBUSY;
  modem_request = TIOCM_RTS;
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&modem_request) == -EBUSY && !g_model.modem_rts &&
         g_model.set_rts_calls == rts_calls + 1u && !dev.fault);
  rts_calls = g_model.set_rts_calls;
  g_model.set_rts_error = -ENOTSUP;
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&modem_request) == -ENOTSUP &&
         g_model.set_rts_calls == rts_calls + 1u && !dev.fault);
  modem_calls = g_model.modem_status_calls;
  rts_calls = g_model.set_rts_calls;
  dev.ops.modem_status = NULL;
  assert(g_registered_ops->ioctl(&file, TIOCMGET,
           (unsigned long)&modem_bits) == -ENOTSUP && !dev.fault);
  dev.ops.modem_status = model_modem_status;
  dev.ops.set_rts = NULL;
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&modem_request) == -ENOTSUP && !dev.fault);
  dev.ops.set_rts = model_set_rts;
  assert(g_model.modem_status_calls == modem_calls &&
         g_model.set_rts_calls == rts_calls);
  pollfd.events = POLLIN | POLLOUT;
  pollfd.revents = POLLERR;
  g_poll_notify_calls = 0;
  assert(g_registered_ops->poll(&file, &pollfd, true) == 0 &&
         g_poll_notify_calls == 1 && pollfd.revents == POLLOUT &&
         dev.poll == &pollfd && pollfd.priv == &dev &&
         g_model.ready_calls == 1);
  assert(g_registered_ops->poll(&file, &pollfd, true) == -EBUSY &&
         dev.poll == &pollfd);
  assert(g_registered_ops->close(&file) == -EBUSY && dev.opens == 1 &&
         dev.poll == &pollfd);
  g_model.ready_state = 1;
  assert(pl011_uart_dev_signal(&dev, false) == 0);
  assert(g_poll_notify_calls == 2 && pollfd.revents == POLLIN);
  assert(pl011_uart_dev_signal(&dev, true) == 0);
  assert(g_poll_notify_calls == 3 && pollfd.revents == POLLERR);
  assert(g_registered_ops->poll(&file, &pollfd, false) == 0 &&
         dev.poll == NULL && pollfd.priv == NULL);
  dev.waiters = 1;
  dev.read_wait = 0;
  g_semaphore_count = 0;
  assert(pl011_uart_dev_signal(&dev, false) == 0 &&
         g_semaphore_count == 1 && dev.read_wait == 1);
  assert(pl011_uart_dev_signal(&dev, false) == 0 &&
         g_semaphore_count == 1 && dev.read_wait == 1);
  dev.waiters = 0;
  dev.read_wait = 0;
  g_semaphore_count = 0;
  g_model.ready_state = 0;
  g_model.ready_state = 1;
  pollfd.events = POLLIN | POLLOUT;
  pollfd.revents = POLLERR;
  g_poll_notify_calls = 0;
  assert(g_registered_ops->poll(&file, &pollfd, true) == 0 &&
         pollfd.revents == (POLLIN | POLLOUT) &&
         g_model.ready_calls == 2 && g_poll_notify_calls == 1);
  assert(g_registered_ops->poll(&file, &pollfd, false) == 0);
  dev.waiters = 1;
  assert(g_registered_ops->close(&file) == -EBUSY && dev.opens == 1);
  dev.waiters = 0;
  dev.write_waiters = 1;
  assert(g_registered_ops->close(&file) == -EBUSY && dev.opens == 1 &&
         g_registered_ops->ioctl(&file, PL011_UARTIOC_STATUS,
           (unsigned long)&status) == -EBUSY);
  dev.write_waiters = 0;
  dev.modem_waiters = 1;
  dev.modem_wait = 0;
  g_semaphore_count = 0;
  assert(g_registered_ops->close(&file) == -EBUSY && dev.opens == 1 &&
         g_registered_ops->ioctl(&file, PL011_UARTIOC_STATUS,
           (unsigned long)&status) == -EBUSY);
  assert(pl011_uart_dev_modem_signal(&dev) == 0 &&
         g_semaphore_count == 1 && dev.modem_wait == 1);
  assert(pl011_uart_dev_modem_signal(&dev) == 0 &&
         g_semaphore_count == 1 && dev.modem_wait == 1);
  dev.modem_waiters = 0;
  dev.modem_wait = 0;
  g_semaphore_count = 0;
  assert(pl011_uart_dev_modem_signal(&dev) == 0 &&
         g_semaphore_count == 0 && dev.modem_wait == 0);
  file.f_oflags = O_RDONLY;
  pollfd.revents = POLLERR;
  assert(g_registered_ops->poll(&file, &pollfd, true) == 0 &&
         pollfd.revents == POLLIN && g_model.ready_calls == 3);
  assert(g_registered_ops->poll(&file, &pollfd, false) == 0);
  file.f_oflags = O_WRONLY;
  pollfd.revents = POLLERR;
  assert(g_registered_ops->poll(&file, &pollfd, true) == 0 &&
         pollfd.revents == POLLOUT && g_model.ready_calls == 3);
  assert(g_registered_ops->poll(&file, &pollfd, false) == 0);
  g_model.tx_ready_state = 0;
  pollfd.revents = 0;
  assert(g_registered_ops->poll(&file, &pollfd, true) == 0 &&
         pollfd.revents == 0 && g_model.ready_calls == 3);
  assert(pl011_uart_dev_tx_signal(&dev) == 0 &&
         pollfd.revents == POLLOUT);
  assert(g_registered_ops->poll(&file, &pollfd, false) == 0);
  g_model.tx_ready_state = 1;
  file.f_oflags = O_RDWR;
  g_model.ready_state = 0;
  assert(file.f_pos == 0);

  assert(g_registered_ops->write(&file, (char *)tx, 17) == 17);
  assert(g_model.tx_count == 17 && memcmp(g_model.tx, tx, 17) == 0 &&
         file.f_pos == 17);
  assert(g_registered_ops->write(&file, (char *)tx, 0) == 0);
  file.f_oflags = O_RDONLY;
  assert(g_registered_ops->write(&file, (char *)tx, 0) == -EBADF);
  file.f_oflags = O_RDWR;
  assert(g_registered_ops->write(&file, NULL, 1) == -EINVAL);
  assert(g_registered_ops->write(&file, (char *)tx,
           PL011_UART_DEV_MAX_XFER + 1u) == -EINVAL);
  assert(g_registered_ops->write(&file, (char *)&dev, sizeof(dev)) == -EINVAL);
  file.f_pos = INT64_MAX;
  assert(g_registered_ops->write(&file, (char *)tx, 1) == -EOVERFLOW);
  file.f_pos = 0;

  g_model.write_error = -EIO;
  assert(g_registered_ops->write(&file, (char *)tx, 1) == -EIO && dev.fault);
  assert(g_registered_ops->write(&file, (char *)tx, 1) == -EUCLEAN);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);

  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_FLUSH, 0) == 0 &&
         g_model.flushes == 1);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_FLUSH, 1) == -EINVAL);
  g_model.flush_error = -EIO;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_FLUSH, 0) == -EIO &&
         dev.fault);
  assert(g_registered_ops->write(&file, (char *)tx, 1) == -EUCLEAN);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);

  cfg = config(230400u, true);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0 && g_model.restores == 1 &&
         g_model.configures == 6 && g_model.flow_control);

  g_model.tx_ready_state = 0;
  file.f_oflags = O_RDWR | O_NONBLOCK;
  unsigned int writes_before = g_model.writes;
  assert(g_registered_ops->write(&file, (char *)tx, 1) == -EAGAIN &&
         g_model.writes == writes_before && !dev.fault &&
         g_write_wait_calls == 0);
  file.f_oflags = O_RDWR;

  size_t tx_count_before = g_model.tx_count;
  g_model.tx_ready_state = 0;
  g_write_wake_after = 1;
  g_ticks = 1u;
  file.f_pos = 0;
  assert(g_registered_ops->write(&file, (char *)tx, 4) == 4);
  assert(g_model.tx_count == tx_count_before + 4u &&
         memcmp(g_model.tx + tx_count_before, tx, 4) == 0 &&
         file.f_pos == 4 && g_write_wait_calls == 1u &&
         dev.write_waiters == 0 && !g_lock_held && !dev.fault);

  tx_count_before = g_model.tx_count;
  g_model.tx_ready_state = 0;
  g_write_wake_after = 0;
  g_ticks = 1u;
  assert(g_registered_ops->write(&file, (char *)tx, 1) == -ETIMEDOUT);
  assert(g_model.tx_count == tx_count_before &&
         g_write_wait_calls == 2u && dev.write_waiters == 0 && !dev.fault);

  tx_count_before = g_model.tx_count;
  g_model.tx_ready_state = 1;
  g_model.tx_quota = 2;
  g_ticks = 1u;
  file.f_pos = 0;
  assert(g_registered_ops->write(&file, (char *)tx, 5) == 2);
  assert(g_model.tx_count == tx_count_before + 2u && file.f_pos == 2 &&
         g_write_wait_calls == 3u && !dev.fault);
  g_model.tx_quota = 0;
  g_model.tx_ready_state = 1;

  unsigned int arm_before = g_model.write_arm_calls;
  unsigned int cancel_before = g_model.write_cancel_calls;
  cfg.timeout_us = PL011_UART_DEV_DEFAULT_TIMEOUT_US;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  tx_count_before = g_model.tx_count;
  g_model.tx_ready_state = 0;
  g_model.write_arm_result = 1;
  g_write_event_wake = 1;
  g_ticks = 1u;
  file.f_pos = 0;
  assert(g_registered_ops->write(&file, (char *)tx, 3) == 3);
  assert(g_model.tx_count == tx_count_before + 3u &&
         memcmp(g_model.tx + tx_count_before, tx, 3) == 0 &&
         file.f_pos == 3 &&
         g_model.write_arm_calls == arm_before + 1u &&
         g_model.write_cancel_calls == cancel_before + 1u &&
         !g_model.write_armed &&
         dev.write_waiters == 0 && !dev.fault && !g_lock_held &&
         g_last_write_wait_ticks == USEC2TICK(1000000u));

  tx_count_before = g_model.tx_count;
  g_model.tx_ready_state = 0;
  g_write_event_wake = 0;
  g_ticks = 1u;
  assert(g_registered_ops->write(&file, (char *)tx, 1) == -ETIMEDOUT);
  assert(g_model.tx_count == tx_count_before &&
         g_model.write_arm_calls == arm_before + 2u &&
         g_model.write_cancel_calls == cancel_before + 2u &&
         !g_model.write_armed && dev.write_waiters == 0 && !dev.fault);
  g_model.write_arm_result = 0;
  g_model.tx_ready_state = 1;

  g_ticks = 1u;
  unsigned int breaks_before = g_model.break_calls;
  assert(g_registered_ops->ioctl(&file, TCSBRK, 0) == 0);
  assert(g_model.break_calls == breaks_before + 2u &&
         !g_model.break_active && g_ticks == 401u &&
         g_last_write_wait_ticks == USEC2TICK(400000u));
  assert(g_registered_ops->ioctl(&file, TCSBRKP, 5) == 0);
  assert(g_model.break_calls == breaks_before + 4u && !g_model.break_active &&
         g_ticks == 406u && g_last_write_wait_ticks == USEC2TICK(5000u));
  unsigned int breaks = g_model.break_calls;
  assert(g_registered_ops->ioctl(&file, TCSBRK, 60001) == -EINVAL &&
         g_model.break_calls == breaks);
  assert(g_registered_ops->ioctl(&file, TIOCSBRK, 0) == 0 &&
         g_model.break_active &&
         g_registered_ops->ioctl(&file, PL011_UARTIOC_FLUSH, 0) == -EBUSY &&
         !dev.fault);
  assert(g_registered_ops->ioctl(&file, TIOCCBRK, 0) == 0 &&
         !g_model.break_active);
  g_model.break_error = -EIO;
  assert(g_registered_ops->ioctl(&file, TIOCSBRK, 0) == -EIO && dev.fault);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0 &&
         !dev.fault);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);

  modem_calls = g_model.modem_status_calls;
  rts_calls = g_model.set_rts_calls;
  g_model.modem_status_error = -EIO;
  modem_bits = 0x55aa;
  assert(g_registered_ops->ioctl(&file, TIOCMGET,
           (unsigned long)&modem_bits) == -EIO && dev.fault &&
         modem_bits == 0x55aa && g_model.modem_status_calls == modem_calls + 1u);
  assert(g_registered_ops->ioctl(&file, TIOCMGET,
           (unsigned long)&modem_bits) == -EUCLEAN &&
         g_model.modem_status_calls == modem_calls + 1u);
  modem_request = TIOCM_RTS;
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&modem_request) == -EUCLEAN &&
         g_model.set_rts_calls == rts_calls);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0 &&
         !dev.fault);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  rts_calls = g_model.set_rts_calls;
  modem_calls = g_model.modem_status_calls;
  g_model.set_rts_error = -EIO;
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&modem_request) == -EIO && dev.fault &&
         g_model.set_rts_calls == rts_calls + 1u);
  assert(g_registered_ops->ioctl(&file, TIOCMSET,
           (unsigned long)&modem_request) == -EUCLEAN &&
         g_model.set_rts_calls == rts_calls + 1u);
  assert(g_registered_ops->ioctl(&file, TIOCMGET,
           (unsigned long)&modem_bits) == -EUCLEAN &&
         g_model.modem_status_calls == modem_calls);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0 &&
         !dev.fault);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);

  g_model.ready_state = 1;
  assert(g_registered_ops->read(&file, (char *)rx, 23) == 23);
  assert(memcmp(rx, g_model.rx, 23) == 0);
  file.f_oflags = O_WRONLY;
  assert(g_registered_ops->read(&file, (char *)rx, 0) == -EBADF);
  file.f_oflags = O_RDWR;
  assert(g_registered_ops->read(&file, NULL, 1) == -EINVAL);
  assert(g_registered_ops->read(&file, (char *)rx,
           PL011_UART_DEV_MAX_XFER + 1u) == -EINVAL);
  assert(g_registered_ops->read(&file, (char *)&dev, sizeof(dev)) == -EINVAL);

  g_wait_device = &dev;
  cfg.timeout_us = PL011_UART_DEV_DEFAULT_TIMEOUT_US;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  struct termios raw = raw_termios(1, 0);
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&raw) == 0);
  g_model.ready_limited = true;
  g_model.ready_bytes = 2;
  g_model.ready_state = 1;
  size_t rx_before = g_model.rx_offset;
  memset(rx, 0xaa, 5);
  assert(g_registered_ops->read(&file, (char *)rx, 5) == 2);
  assert(memcmp(rx, g_model.rx + rx_before, 2) == 0 && rx[2] == 0xaa);
  assert(g_model.rx_offset == rx_before + 2u && g_tickwait_calls == 0);

  raw = raw_termios(0, 0);
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&raw) == 0);
  g_model.ready_limited = false;
  g_model.ready_state = 0;
  memset(rx, 0xaa, 4);
  assert(g_registered_ops->read(&file, (char *)rx, 4) == 0);
  for (unsigned int i = 0; i < 4; i++) assert(rx[i] == 0xaa);
  assert(g_tickwait_calls == 0);

  raw = raw_termios(1, 0);
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&raw) == 0);
  g_model.ready_limited = true;
  g_model.ready_bytes = 3;
  g_model.ready_state = 1;
  rx_before = g_model.rx_offset;
  file.f_oflags = O_RDWR | O_NONBLOCK;
  assert(g_registered_ops->read(&file, (char *)rx, 5) == 3);
  assert(memcmp(rx, g_model.rx + rx_before, 3) == 0 &&
         g_tickwait_calls == 0);
  file.f_oflags = O_RDWR;

  raw = raw_termios(3, 0);
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&raw) == 0);
  g_model.ready_limited = true;
  g_model.ready_bytes = 2;
  g_model.ready_state = 1;
  g_wait_mode = 5;
  rx_before = g_model.rx_offset;
  assert(g_registered_ops->read(&file, (char *)rx, 5) == 4);
  assert(memcmp(rx, g_model.rx + rx_before, 4) == 0 &&
         g_tickwait_calls == 1 &&
         g_last_wait_ticks == USEC2TICK(1000000u));

  raw = raw_termios(0, 2);
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&raw) == 0);
  g_model.ready_limited = false;
  g_model.ready_state = 0;
  g_wait_mode = 3;
  memset(rx, 0xaa, 4);
  assert(g_registered_ops->read(&file, (char *)rx, 4) == 0);
  for (unsigned int i = 0; i < 4; i++) assert(rx[i] == 0xaa);
  assert(g_tickwait_calls == 2 &&
         g_last_wait_ticks == USEC2TICK(200000u));

  raw = raw_termios(3, 1);
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&raw) == 0);
  struct termios captured;
  memset(&captured, 0, sizeof(captured));
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&captured) == 0 &&
         captured.c_cc[VMIN] == 3 && captured.c_cc[VTIME] == 1);
  g_model.ready_limited = true;
  g_model.ready_bytes = 2;
  g_model.ready_state = 1;
  rx_before = g_model.rx_offset;
  assert(g_registered_ops->read(&file, (char *)rx, 5) == 2);
  assert(memcmp(rx, g_model.rx + rx_before, 2) == 0 &&
         g_tickwait_calls == 3 &&
         g_last_wait_ticks == USEC2TICK(100000u));

  g_model.ready_limited = true;
  g_model.ready_bytes = 2;
  g_model.ready_state = 1;
  g_wait_mode = 4;
  rx_before = g_model.rx_offset;
  assert(g_registered_ops->read(&file, (char *)rx, 5) == 2);
  assert(memcmp(rx, g_model.rx + rx_before, 2) == 0 &&
         g_tickwait_calls == 4 &&
         g_last_wait_ticks == USEC2TICK(100000u));

  raw = raw_termios(3, 1);
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&raw) == 0);
  g_model.ready_limited = false;
  g_model.ready_state = 0;
  g_wait_mode = 3;
  memset(rx, 0xaa, 4);
  assert(g_registered_ops->read(&file, (char *)rx, 4) == -ETIMEDOUT);
  for (unsigned int i = 0; i < 4; i++) assert(rx[i] == 0);
  assert(g_tickwait_calls == 5 &&
         g_last_wait_ticks == USEC2TICK(1000000u));

  raw = raw_termios(8, 0);
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&raw) == 0);
  g_model.ready_limited = false;
  g_model.ready_state = 1;
  g_wait_mode = 0;
  rx_before = g_model.rx_offset;
  assert(g_registered_ops->read(&file, (char *)rx, 3) == 3);
  assert(memcmp(rx, g_model.rx + rx_before, 3) == 0);
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&(struct termios){ 0 }) == -EINVAL);

  raw = raw_termios(1, 0);
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&raw) == 0);
  g_model.ready_limited = false;
  g_model.ready_state = 1;
  g_wait_mode = 0;
  g_tickwait_calls = 0;
  g_ticks = 1u;
  g_semaphore_count = 0;
  dev.read_wait = 0;
  g_model.ready_state = 0;
  file.f_oflags = O_RDWR | O_NONBLOCK;
  memset(rx, 0xaa, 8);
  assert(g_registered_ops->read(&file, (char *)rx, 8) == -EAGAIN);
  for (unsigned int i = 0; i < 8; i++) assert(rx[i] == 0);
  assert(g_tickwait_calls == 0 && !dev.fault && !g_lock_held);
  file.f_oflags = O_RDWR;

  g_ticks = 1u;
  g_wait_mode = 1;
  memset(rx, 0xaa, 8);
  file.f_pos = 0;
  rx_before = g_model.rx_offset;
  assert(g_registered_ops->read(&file, (char *)rx, 8) == 8);
  assert(memcmp(rx, g_model.rx + rx_before, 8) == 0 && file.f_pos == 8);
  assert(g_tickwait_calls == 1 && g_semaphore_count == 0 &&
         dev.waiters == 0 && !g_lock_held);

  g_model.ready_state = 0;
  g_wait_mode = 3;
  memset(rx, 0xaa, 8);
  assert(g_registered_ops->read(&file, (char *)rx, 8) == -ETIMEDOUT);
  for (unsigned int i = 0; i < 8; i++) assert(rx[i] == 0);
  assert(g_tickwait_calls == 2 && !dev.fault && dev.waiters == 0);

  g_wait_mode = 4;
  memset(rx, 0xaa, 8);
  assert(g_registered_ops->read(&file, (char *)rx, 8) == -EINTR);
  for (unsigned int i = 0; i < 8; i++) assert(rx[i] == 0);
  assert(g_tickwait_calls == 3 && !dev.fault && dev.waiters == 0);

  g_wait_mode = 2;
  memset(rx, 0xaa, 8);
  assert(g_registered_ops->read(&file, (char *)rx, 8) == -EUCLEAN);
  for (unsigned int i = 0; i < 8; i++) assert(rx[i] == 0);
  assert(dev.fault && g_tickwait_calls == 4 && dev.waiters == 0);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0 &&
         !dev.fault);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  g_model.ready_state = 1;
  g_wait_mode = 0;

  g_model.read_error = -ETIMEDOUT;
  memset(rx, 0xaa, 32);
  assert(g_registered_ops->read(&file, (char *)rx, 32) == -ETIMEDOUT);
  for (unsigned int i = 0; i < 32; i++) assert(rx[i] == 0);
  assert(!dev.fault);
  g_model.read_error = -EIO;
  memset(rx, 0xaa, 32);
  assert(g_registered_ops->read(&file, (char *)rx, 32) == -EIO);
  for (unsigned int i = 0; i < 32; i++) assert(rx[i] == 0);
  assert(!dev.fault);
  g_model.read_error = -EIO;
  g_model.read_error = -EIO;
  g_model.rx_error_mask = PL011_RX_ERROR_BREAK;
  assert(g_registered_ops->read(&file, (char *)rx, 1) == -EIO);
  g_model.read_error = -EUCLEAN;
  memset(rx, 0xaa, 32);
  assert(g_registered_ops->read(&file, (char *)rx, 32) == -EUCLEAN);
  for (unsigned int i = 0; i < 32; i++) assert(rx[i] == 0);
  assert(dev.fault);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_STATUS,
           (unsigned long)&status) == 0 && status.fault);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0 &&
         !dev.fault);

  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  g_model.ready_error = -EIO;
  pollfd.events = POLLIN;
  pollfd.revents = 0;
  g_poll_notify_calls = 0;
  assert(g_registered_ops->poll(&file, &pollfd, true) == 0 && dev.fault &&
         pollfd.revents == POLLERR && g_poll_notify_calls >= 1);
  assert(g_registered_ops->poll(&file, &pollfd, false) == 0);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0 &&
         !dev.fault);

  memset(&termios, 0, sizeof(termios));
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&termios) == 0 &&
         termios.c_speed == 230400u &&
         (termios.c_cflag & (CSIZE | CREAD | CLOCAL | CRTSCTS |
                             TEST_TERMIOS_CBAUD)) ==
           (CS8 | CREAD | CLOCAL | CRTSCTS | B230400));
  termios.c_speed = 9600u;
  termios.c_cflag = CS8 | CREAD | CLOCAL | B9600;
  unsigned int configuration_before = g_model.configures;
  assert(g_registered_ops->ioctl(&file, TCSETSW,
           (unsigned long)&termios) == 0);
  assert(g_model.configures == configuration_before + 1u &&
         g_model.baud_hz == 9600u && !g_model.flow_control &&
         dev.config.timeout_us == PL011_UART_DEV_DEFAULT_TIMEOUT_US);
  struct termios applied;
  memset(&applied, 0, sizeof(applied));
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&applied) == 0 &&
         applied.c_speed == 9600u &&
         (applied.c_cflag & (CSIZE | CRTSCTS | TEST_TERMIOS_CBAUD)) ==
           (CS8 | B9600) && applied.c_cc[VMIN] == 1 &&
         applied.c_cc[VTIME] == 0);

  termios.c_speed = 19200u;
  termios.c_cflag = CS7 | PARENB | PARODD | CSTOPB | CREAD | CLOCAL |
                    B19200;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&termios) == 0);
  assert(g_model.data_bits == 7u && g_model.parity && g_model.odd &&
         g_model.two_stop && !g_model.stick);
  memset(&applied, 0, sizeof(applied));
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&applied) == 0 &&
         (applied.c_cflag & (CSIZE | CSTOPB | PARENB | PARODD)) ==
           (CS7 | CSTOPB | PARENB | PARODD));

  termios.c_cflag = CS5 | PARENB | CREAD | CLOCAL | B19200;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&termios) == 0);
  assert(g_model.data_bits == 5u && g_model.parity && !g_model.odd &&
         !g_model.two_stop);
  memset(&applied, 0, sizeof(applied));
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&applied) == 0 &&
         (applied.c_cflag & (CSIZE | CSTOPB | PARENB | PARODD)) ==
           (CS5 | PARENB));

  cfg = config(115200u, false);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  assert(g_model.data_bits == 8u && !g_model.parity && !g_model.odd &&
         !g_model.two_stop && !g_model.stick);

  applied.c_speed = 230400u;
  applied.c_cflag = CS8 | CREAD | CLOCAL | HUPCL | CRTSCTS | B230400;
  unsigned int discards_before = g_model.discards;
  unsigned int flushes_before = g_model.flushes;
  assert(g_registered_ops->ioctl(&file, TCSETSF,
           (unsigned long)&applied) == 0);
  assert(g_model.discards == discards_before + 1u &&
         g_model.flushes == flushes_before + 1u &&
         g_model.baud_hz == 230400u && g_model.flow_control &&
         (dev.termios.c_cflag & HUPCL) != 0);

  applied.c_speed = 100000u;
  applied.c_cflag = CS8 | CREAD | CLOCAL;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&applied) == 0);
  memset(&termios, 0, sizeof(termios));
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&termios) == 0 &&
         termios.c_speed == 100000u &&
         (termios.c_cflag & TEST_TERMIOS_CBAUD) == TEST_TERMIOS_BOTHER);

  discards_before = g_model.discards;
  flushes_before = g_model.flushes;
  assert(g_registered_ops->ioctl(&file, TCFLSH, TCIFLUSH) == 0 &&
         g_model.discards == discards_before + 1u);
  assert(g_registered_ops->ioctl(&file, TCFLSH, TCOFLUSH) == 0 &&
         g_model.flushes == flushes_before + 1u);
  assert(g_registered_ops->ioctl(&file, TCFLSH, TCIOFLUSH) == 0 &&
         g_model.discards == discards_before + 2u &&
         g_model.flushes == flushes_before + 2u);
  assert(g_registered_ops->ioctl(&file, TCFLSH, TCIOFLUSH + 1u) == -EINVAL);
  flushes_before = g_model.flushes;
  assert(g_registered_ops->ioctl(&file, TCDRN, 0) == 0 &&
         g_model.flushes == flushes_before + 1u);
  assert(g_registered_ops->ioctl(&file, TCDRN, 1) == -EINVAL);

  g_model.discard_error = -EIO;
  assert(g_registered_ops->ioctl(&file, TCFLSH, TCIFLUSH) == -EIO &&
         dev.fault);
  memset(&applied, 0, sizeof(applied));
  assert(g_registered_ops->ioctl(&file, TCGETS,
           (unsigned long)&applied) == -EUCLEAN);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_RESTORE, 0) == 0 &&
         !dev.fault);
  g_model.configure_error = -EIO;
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&termios) == -EIO && dev.fault &&
         !dev.configured);
  assert(g_registered_ops->ioctl(&file, TCSETS,
           (unsigned long)&termios) == 0 && !dev.fault &&
         dev.configured && (dev.termios.c_cflag & CRTSCTS) == 0);

  assert(g_registered_ops->seek(&file, 0, SEEK_SET) == -ESPIPE);
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_SET_CONFIG,
           (unsigned long)&cfg) == 0);
  g_model.restore_error = -EIO;
  assert(g_registered_ops->close(&file) == -EUCLEAN && dev.opens == 1 &&
         dev.fault);
  assert(g_registered_ops->close(&file) == 0 && dev.opens == 0 &&
         !dev.configured && !dev.fault && g_model.recovers >= 2);

  g_unregister_result = -EBUSY;
  assert(pl011_uart_dev_unregister(&dev) == -EBUSY && dev.registered);
  g_unregister_result = 1;
  assert(pl011_uart_dev_unregister(&dev) == -EIO && dev.registered);
  g_unregister_result = 0;
  assert(pl011_uart_dev_unregister(&dev) == 0 && dev.identity == NULL &&
         g_registered_ops == NULL);
  assert(pl011_uart_dev_unregister(&dev) == -ENODEV);

  reset();
  memset(&dev, 0, sizeof(dev));
  inode.i_private = &dev;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &g_ops) == 0);
  file.f_oflags = O_RDWR;
  assert(g_registered_ops->open(&file) == 0);
  assert(pl011_uart_dev_recover_close(&dev) == -EBUSY && dev.registered);
  assert(g_registered_ops->close(&file) == 0);
  assert(pl011_uart_dev_recover_close(&dev) == 0 &&
         dev.identity == NULL && g_registered_ops == NULL);

  reset();
  memset(&dev, 0, sizeof(dev));
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &g_ops) == 0);
  dev.configured = true;
  dev.fault = true;
  g_interrupt = true;
  assert(pl011_uart_dev_recover_close(&dev) == -EPERM &&
         dev.registered && g_registered_ops != NULL);
  g_interrupt = false;
  g_fail_lock = true;
  assert(pl011_uart_dev_recover_close(&dev) == -EIO &&
         dev.registered && g_registered_ops != NULL);
  g_fail_lock = false;
  assert(pl011_uart_dev_recover_close(&dev) == 0 &&
         dev.identity == NULL && g_registered_ops == NULL &&
         g_model.restores == 0 && g_model.recovers == 0);

  reset();
  memset(&dev, 0, sizeof(dev));
  inode.i_private = &dev;
  assert(pl011_uart_dev_register(&dev, "/dev/ttyS2", &g_ops) == 0);
  file.f_oflags = O_RDWR;
  g_interrupt = true;
  assert(g_registered_ops->open(&file) == -EPERM);
  g_interrupt = false;
  assert(g_registered_ops->open(&file) == 0);
  g_interrupt = true;
  assert(g_registered_ops->ioctl(&file, PL011_UARTIOC_STATUS,
           (unsigned long)&status) == -EPERM);
  assert(g_registered_ops->write(&file, (char *)tx, 1) == -EPERM);
  assert(g_registered_ops->read(&file, (char *)rx, 1) == -EPERM);
  assert(g_registered_ops->close(&file) == -EPERM);
  assert(pl011_uart_dev_unregister(&dev) == -EPERM);
  g_interrupt = false;
  assert(g_registered_ops->close(&file) == 0);

  g_fail_lock = true;
  assert(g_registered_ops->open(&file) == -EIO && dev.opens == 0);
  g_fail_lock = false;
  g_fail_unlock = true;
  assert(g_registered_ops->open(&file) == -EUCLEAN && dev.opens == 1 &&
         dev.fault);
  g_fail_unlock = false;
  g_lock_held = false;
  assert(pl011_uart_dev_unregister(&dev) == -EBUSY);

  puts("PL011 exclusive UART character device tests passed.");
  return 0;
}
