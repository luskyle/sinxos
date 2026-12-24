/****************************************************************************
 * drivers/serial/pl011_uart_dev.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/mutex.h"
#include "sinxos/libs/semaphore.h"
#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/termios.h"

#include "pl011_uart.h"

#define PL011_UART_DEV_PATH_MAX 32u
#define PL011_UART_DEV_MAX_XFER 4096u
#define PL011_UART_DEV_DEFAULT_BAUD_HZ 115200u
#define PL011_UART_DEV_DEFAULT_TIMEOUT_US 1000000u

struct pollfd;

#define PL011_UARTIOC_SET_CONFIG 0x1440
#define PL011_UARTIOC_GET_CONFIG 0x1441
#define PL011_UARTIOC_RESTORE    0x1442
#define PL011_UARTIOC_STATUS     0x1443
#define PL011_UARTIOC_FLUSH      0x1444
#define PL011_UARTIOC_RX_ERRORS  0x1445

struct pl011_uart_dev_config_s
{
  uint32_t baud_hz;
  uint32_t timeout_us; /* 1..1000000. */
  uint8_t flow_control; /* 0 or 1. */
  uint8_t reserved[3]; /* Must be zero. */
};

struct pl011_uart_dev_status_s
{
  uint32_t baud_hz;
  uint32_t timeout_us;
  uint8_t flow_control;
  uint8_t configured;
  uint8_t fault;
  uint8_t opens;
  uint8_t reserved[4];
};

struct pl011_uart_dev_counters_s
{
  uint32_t cts;
  uint32_t rx;
  uint32_t frame;
  uint32_t overrun;
  uint32_t parity;
  uint32_t brk;
  uint32_t buf_overrun;
};

struct pl011_uart_dev_ops_s
{
  /* Lower-half calls are serialized by this device and must return zero or
   * a negative errno. flush is complete-or-fault and write_byte is one
   * nonblocking FIFO/CTS-permitted byte. read zeros its
   * caller range on error; -EUCLEAN means the lower hardware state requires
   * explicit recover, while timeout/line errors may be retried. restore
   * returns the lower transport to a healthy stopped state; recover does the
   * same after a fault and may fail while an external shared owner is not yet
   * repaired.
   */
  int (*configure)(void *context, uint32_t baud_hz, bool flow_control);
  int (*configure_format)(void *context, uint32_t baud_hz,
                          bool flow_control,
                          const struct pl011_uart_format_s *format);
  /* Nonblocking TX entry: write_ready reports FIFO/CTS permission as 1/0
   * or a negative fault; write_byte consumes one permitted byte and returns
   * -EAGAIN if no longer ready. The device supplies bounded waiting. */
  int (*write_ready)(void *context);
  int (*write_byte)(void *context, uint8_t byte);
  /* Arm/cancel a wake source for FIFO backpressure. 1 means armed, 0 means
   * the lower state cannot assert a FIFO-space event and the upper must use
   * bounded sleep-retry, negative is a fault. cancel is idempotent. */
  int (*write_wait)(void *context);
  int (*write_cancel)(void *context);
  int (*read)(void *context, uint8_t *bytes, size_t count,
              unsigned int timeout_us);
  int (*flush)(void *context, unsigned int timeout_us);
  int (*set_break)(void *context, bool enable);
  /* Optional modem-status/manual-RTS extensions. modem_status returns CTS
   * and whether manual RTS is observable; set_rts rejects automatic RTS flow
   * control with -EBUSY. Both reject two-pin routes with -ENOTSUP. */
  int (*modem_status)(void *context, struct pl011_uart_modem_s *modem);
  int (*set_rts)(void *context, bool asserted);
  /* Snapshot CTS and arm a future change. Returns 1 when armed, 0 when a
   * change occurred during the arm window and the caller must reread status,
   * or a negative errno. cancel is idempotent. counters reports cumulative
   * input-line and receive error counts; tx is supplied by this layer. */
  int (*modem_wait)(void *context, struct pl011_uart_modem_s *modem);
  int (*modem_cancel)(void *context);
  int (*modem_counters)(void *context,
                        struct pl011_uart_dev_counters_s *counters);
  int (*rx_errors)(void *context, uint32_t *mask);
  int (*rx_error_take)(void *context, uint32_t allowed_mask);
  int (*discard)(void *context);
  int (*restore)(void *context);
  int (*recover)(void *context);
  /* Positive when receive data is ready, zero when empty and negative when
   * the lower state is faulted. This query performs no blocking or I/O. */
  int (*ready)(void *context);
  void *context;
};

struct pl011_uart_dev_s
{
  struct pl011_uart_dev_s *identity;
  struct pl011_uart_dev_ops_s ops;
  mutex_t lock;
  sem_t read_wait;
  sem_t write_wait;
  sem_t modem_wait;
  struct pollfd *poll;
  char path[PL011_UART_DEV_PATH_MAX];
  struct pl011_uart_dev_config_s config;
  struct termios termios;
  unsigned int opens;
  uint32_t tx_count;
  volatile unsigned int waiters;
  volatile unsigned int write_waiters;
  volatile unsigned int modem_waiters;
  bool registered;
  bool configured;
  bool fault;
};

int pl011_uart_dev_register(struct pl011_uart_dev_s *dev, const char *path,
                            const struct pl011_uart_dev_ops_s *ops);
int pl011_uart_dev_unregister(struct pl011_uart_dev_s *dev);
/* Owner-only removal after the lower transport has been quiesced/recovered
 * externally. Requires no open file, ignores upper configured/fault state and
 * never calls a lower callback. Failure retains the registered object. */
int pl011_uart_dev_recover_close(struct pl011_uart_dev_s *dev);

/* IRQ-safe readiness/fault wakeup from the lower owner. The caller must keep
 * the device registered while invoking this hook. Data uses POLLIN; an error
 * uses POLLERR. The hook does not lock, call lower operations or change
 * device state. A blocking reader is posted through read_wait when present;
 * returning an error lets the lower owner retain its fault for recovery. */
int pl011_uart_dev_signal(struct pl011_uart_dev_s *dev, bool fault);
/* IRQ-safe FIFO-space/CTS wakeup from the lower TX interrupt path. It posts
 * write_wait and polls POLLOUT without locking or calling lower callbacks. */
int pl011_uart_dev_tx_signal(struct pl011_uart_dev_s *dev);
/* IRQ-safe modem-line-change wakeup from the shared CTS interrupt path. It
 * posts modem_wait without locking or calling lower callbacks. */
int pl011_uart_dev_modem_signal(struct pl011_uart_dev_s *dev);

/* 0666 exclusive UART character device. SET_CONFIG is explicit and accepts a
 * complete 8N1 + optional flow configuration plus timeout 1..1000000us; an
 * existing stream is restored before reconfiguration. Reads/writes are
 * bounded to 4096 bytes and raw (no line editing). Writes query FIFO/CTS
 * permission per byte and wait with one-tick sleeps until the configured
 * deadline; EAGAIN/timeout may return a partial count without fault. Hardware,
 * flush and configuration faults latch FAULT until RESTORE/recover or close
 * retry succeeds. A read
 * rejects and zeros the complete caller range; only -EUCLEAN latches device
 * FAULT so timeout/framing/overrun errors remain retryable. seek is ESPIPE.
 * poll reports read/write readiness for configured sessions and error before
 * configuration or after FAULT. A blocking read waits for readiness with the
 * configured bounded timeout; O_NONBLOCK rejects an empty lower ready query.
 * Raw termios exposes 5..8 data bits, even/odd parity, 1/2 stop bits,
 * optional symmetric CRTSCTS, noncanonical
 * VMIN/VTIME partial reads and bounded write/flush/drain through TCGETS/
 * TCSETS(and W/F)/TCFLSH/TCDRN, TIOCSBRK/TIOCCBRK and bounded TCSBRK/TCSBRKP;
 * TIOCMGET reports CTS and manual RTS when observable, and TIOCMSET/BIC/BIS
 * control only manual RTS when the four-pin route is present and automatic
 * flow control is off. TIOCMIWAIT accepts CTS, bounded by the configured
 * timeout, and TIOCGICOUNT reports CTS changes, PL011 receive/error counts and
 * bytes accepted for transmit. Unsupported modem bits are rejected. Line discipline
 * flags remain rejected. A full-FIFO writer arms the shared TX interrupt and wakes on
 * FIFO space; a flow-controlled CTS-low writer arms the PL011 modem-status
 * interrupt. States that cannot produce either event retain the bounded
 * one-tick retry. No TX mixing or DMA is exposed yet.
 */
