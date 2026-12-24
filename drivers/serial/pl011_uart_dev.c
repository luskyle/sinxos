/****************************************************************************
 * drivers/serial/pl011_uart_dev.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/clock.h"
#include "sinxos/libs/serial/tioctl.h"
#include "sinxos/poll.h"
#include "sinxos/string.h"

#include "pl011_uart_dev.h"

#define PL011_TERMIOS_CBAUD 0010017u
#define PL011_TERMIOS_BOTHER 0010000u
#define PL011_SERIAL_COUNT_MAX 2147483647u

static struct pl011_uart_dev_s *device(struct file *file)
{
  if (file == NULL || file->f_inode == NULL)
    {
      return NULL;
    }
  struct pl011_uart_dev_s *dev = file->f_inode->i_private;
  return dev != NULL && dev->identity == dev && dev->registered ? dev : NULL;
}

static bool wraps(const void *pointer, size_t size)
{
  return (uintptr_t)pointer > UINTPTR_MAX - size;
}

static bool overlaps(const void *a, size_t asize,
                     const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static int serial_count(uint32_t value)
{
  return (int)(value > PL011_SERIAL_COUNT_MAX ?
               PL011_SERIAL_COUNT_MAX : value);
}

static int lock_device(struct pl011_uart_dev_s *dev)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  int ret = nxmutex_lock(&dev->lock);
  return ret < 0 ? ret : 0;
}

static int unlock_error(struct pl011_uart_dev_s *dev, int error)
{
  int ret = nxmutex_unlock(&dev->lock);
  if (ret < 0)
    {
      dev->fault = true;
      return -EUCLEAN;
    }
  return error;
}

int pl011_uart_dev_signal(struct pl011_uart_dev_s *dev, bool fault)
{
  if (dev == NULL || dev->identity != dev || !dev->registered)
    {
      return -ENODEV;
    }
  if (dev->poll != NULL)
    {
      poll_notify(&dev->poll, 1, fault ? POLLERR : POLLIN);
    }
  if (dev->waiters != 0)
    {
      int count;
      int ret = nxsem_get_value(&dev->read_wait, &count);
      if (ret < 0)
        {
          return ret;
        }
      if (count < 1)
        {
          ret = nxsem_post(&dev->read_wait);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  return 0;
}

int pl011_uart_dev_tx_signal(struct pl011_uart_dev_s *dev)
{
  if (dev == NULL || dev->identity != dev || !dev->registered)
    {
      return -ENODEV;
    }
  if (dev->poll != NULL)
    {
      poll_notify(&dev->poll, 1, POLLOUT);
    }
  if (dev->write_waiters != 0)
    {
      int count;
      int ret = nxsem_get_value(&dev->write_wait, &count);
      if (ret < 0)
        {
          return ret;
        }
      if (count < 1)
        {
          ret = nxsem_post(&dev->write_wait);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  return 0;
}

int pl011_uart_dev_modem_signal(struct pl011_uart_dev_s *dev)
{
  if (dev == NULL || dev->identity != dev || !dev->registered)
    {
      return -ENODEV;
    }
  if (dev->modem_waiters != 0)
    {
      int count;
      int ret = nxsem_get_value(&dev->modem_wait, &count);
      if (ret < 0)
        {
          return ret;
        }
      if (count < 1)
        {
          ret = nxsem_post(&dev->modem_wait);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  return 0;
}

static void fail_device(struct pl011_uart_dev_s *dev)
{
  dev->fault = true;
  pl011_uart_dev_signal(dev, true);
}

static pollevent_t ready_events(const struct pl011_uart_dev_s *dev,
                                int access, bool *lower_fault)
{
  *lower_fault = false;
  if (!dev->registered)
    {
      return POLLNVAL;
    }
  if (!dev->configured || dev->fault)
    {
      return POLLERR;
    }
  pollevent_t events = 0;
  if (access != O_RDONLY)
    {
      int ready = dev->ops.write_ready(dev->ops.context);
      if (ready < 0)
        {
          *lower_fault = true;
          return POLLERR;
        }
      if (ready > 0)
        {
          events |= POLLOUT;
        }
    }
  if (access != O_WRONLY)
    {
      int ready = dev->ops.ready(dev->ops.context);
      if (ready < 0)
        {
          *lower_fault = true;
          return POLLERR;
        }
      if (ready > 0)
        {
          events |= POLLIN;
        }
    }
  return events;
}

static bool valid_config(const struct pl011_uart_dev_config_s *config)
{
  return config != NULL && config->baud_hz != 0 &&
         config->timeout_us >= 1u && config->timeout_us <= 1000000u &&
         config->flow_control <= 1u && config->reserved[0] == 0 &&
         config->reserved[1] == 0 && config->reserved[2] == 0;
}

static tcflag_t termios_baud(tcflag_t flag)
{
  switch (flag)
    {
      case 50: return B50;
      case 75: return B75;
      case 110: return B110;
      case 134: return B134;
      case 150: return B150;
      case 200: return B200;
      case 300: return B300;
      case 600: return B600;
      case 1200: return B1200;
      case 1800: return B1800;
      case 2400: return B2400;
      case 4800: return B4800;
      case 9600: return B9600;
      case 19200: return B19200;
      case 38400: return B38400;
      case 57600: return B57600;
      case 115200: return B115200;
      case 230400: return B230400;
      case 460800: return B460800;
      case 500000: return B500000;
      case 576000: return B576000;
      case 921600: return B921600;
      case 1000000: return B1000000;
      case 1152000: return B1152000;
      case 1500000: return B1500000;
      case 2000000: return B2000000;
      case 2500000: return B2500000;
      case 3000000: return B3000000;
      case 3500000: return B3500000;
      case 4000000: return B4000000;
      default: return PL011_TERMIOS_BOTHER;
    }
}

static struct termios default_termios(void)
{
  struct termios result = { 0 };
  result.c_cflag = CS8 | CREAD | CLOCAL | B115200;
  result.c_cc[VMIN] = 1;
  result.c_cc[VTIME] = 0;
  result.c_speed = PL011_UART_DEV_DEFAULT_BAUD_HZ;
  return result;
}

static bool valid_termios(const struct termios *termios)
{
  tcflag_t allowed = CSIZE | CSTOPB | CREAD | PARENB | PARODD | CLOCAL |
                     HUPCL | CRTSCTS | PL011_TERMIOS_CBAUD;
  if (termios == NULL ||
      (termios->c_iflag & ~(IGNBRK | ISTRIP | INLCR | IGNCR | ICRNL)) != 0 ||
      termios->c_oflag != 0 ||
      termios->c_lflag != 0 || termios->c_speed == 0 ||
      termios->c_speed > UINT32_MAX ||
      (termios->c_cflag & ~allowed) != 0 ||
      (termios->c_cflag & (CREAD | CLOCAL)) != (CREAD | CLOCAL) ||
      ((termios->c_cflag & PARENB) == 0 &&
       (termios->c_cflag & PARODD) != 0))
    {
      return false;
    }
  tcflag_t flow = termios->c_cflag & CRTSCTS;
  return flow == 0 || flow == CRTSCTS;
}

static void record_termios(struct pl011_uart_dev_s *dev,
                           const struct termios *source, uint32_t baud_hz,
                           bool flow_control)
{
  struct termios result = default_termios();
  result.c_cflag = CREAD | CLOCAL | termios_baud(baud_hz);
  if (source != NULL)
    {
      result.c_iflag = source->c_iflag &
                       (IGNBRK | ISTRIP | INLCR | IGNCR | ICRNL);
      result.c_cflag |= source->c_cflag &
                        (CSIZE | CSTOPB | PARENB | PARODD | HUPCL | CRTSCTS);
    }
  else
    {
      result.c_cflag |= CS8;
    }
  if (source == NULL && flow_control)
    {
      result.c_cflag |= CRTSCTS;
    }
  if (source != NULL)
    {
      result.c_cc[VMIN] = source->c_cc[VMIN];
      result.c_cc[VTIME] = source->c_cc[VTIME];
    }
  result.c_speed = baud_hz;
  dev->termios = result;
}

static struct pl011_uart_format_s termios_format(
  const struct termios *termios)
{
  struct pl011_uart_format_s format = { 8u, false, false, false, false };
  tcflag_t size = termios->c_cflag & CSIZE;
  format.data_bits = size == CS5 ? 5u : size == CS6 ? 6u :
                     size == CS7 ? 7u : 8u;
  format.parity = (termios->c_cflag & PARENB) != 0;
  format.odd = format.parity && (termios->c_cflag & PARODD) != 0;
  format.two_stop = (termios->c_cflag & CSTOPB) != 0;
  return format;
}

static bool valid_path(const char *path)
{
  if (path == NULL || memcmp(path, "/dev/", 5) != 0)
    {
      return false;
    }
  size_t length = 0;
  while (length < PL011_UART_DEV_PATH_MAX && path[length] != 0)
    {
      if (length >= 5u && path[length] == '/')
        {
          return false;
        }
      length++;
    }
  return length > 5u && length < PL011_UART_DEV_PATH_MAX;
}

static int restore_stream(struct pl011_uart_dev_s *dev)
{
  if (!dev->configured && !dev->fault)
    {
      return 0;
    }
  int ret = dev->fault ? dev->ops.recover(dev->ops.context) :
                         dev->ops.restore(dev->ops.context);
  if (ret < 0)
    {
      fail_device(dev);
      return -EUCLEAN;
    }
  memset(&dev->config, 0, sizeof(dev->config));
  dev->configured = false;
  dev->fault = false;
  return 0;
}

static int configure_locked(struct pl011_uart_dev_s *dev, uint32_t baud_hz,
                            bool flow_control, uint32_t timeout_us,
                            const struct pl011_uart_format_s *format)
{
  int ret = restore_stream(dev);
  if (ret < 0)
    {
      return ret;
    }
  ret = format != NULL ?
        dev->ops.configure_format(dev->ops.context, baud_hz, flow_control,
                                  format) :
        dev->ops.configure(dev->ops.context, baud_hz, flow_control);
  if (ret < 0)
    {
      if (ret != -EINVAL && ret != -ERANGE && ret != -ENOTSUP &&
          ret != -EBUSY)
        {
          fail_device(dev);
        }
      return ret;
    }
  dev->config =
    (struct pl011_uart_dev_config_s)
      { baud_hz, timeout_us, flow_control ? 1u : 0u, { 0, 0, 0 } };
  dev->configured = true;
  return 0;
}

static int flush_locked(struct pl011_uart_dev_s *dev)
{
  if (dev->fault)
    {
      return -EUCLEAN;
    }
  if (!dev->configured)
    {
      return -EAGAIN;
    }
  int ret = dev->ops.flush(dev->ops.context, dev->config.timeout_us);
  if (ret < 0 && ret != -EBUSY)
    {
      fail_device(dev);
    }
  return ret;
}

static int discard_locked(struct pl011_uart_dev_s *dev)
{
  if (dev->fault)
    {
      return -EUCLEAN;
    }
  if (!dev->configured)
    {
      return -EAGAIN;
    }
  int ret = dev->ops.discard(dev->ops.context);
  if (ret < 0)
    {
      fail_device(dev);
    }
  return ret;
}

enum termios_change_e
{
  TERMIOS_NOW,
  TERMIOS_DRAIN,
  TERMIOS_FLUSH
};

static int termios_apply_locked(struct pl011_uart_dev_s *dev,
                                const struct termios *termios,
                                enum termios_change_e change)
{
  if (!valid_termios(termios))
    {
      return -EINVAL;
    }
  uint32_t timeout = dev->config.timeout_us != 0 ?
                     dev->config.timeout_us :
                     PL011_UART_DEV_DEFAULT_TIMEOUT_US;
  if (dev->configured && !dev->fault && change != TERMIOS_NOW)
    {
      int ret = change == TERMIOS_FLUSH ? discard_locked(dev) :
                                          flush_locked(dev);
      if (ret == 0 && change == TERMIOS_FLUSH)
        {
          ret = flush_locked(dev);
        }
      if (ret < 0)
        {
          return ret;
        }
    }
  bool flow = (termios->c_cflag & CRTSCTS) == CRTSCTS;
  struct pl011_uart_format_s format = termios_format(termios);
  int ret = configure_locked(dev, (uint32_t)termios->c_speed, flow, timeout,
                             &format);
  if (ret == 0)
    {
      record_termios(dev, termios, (uint32_t)termios->c_speed, flow);
    }
  return ret;
}

static int interface_open(struct file *file)
{
  struct pl011_uart_dev_s *dev = device(file);
  if (dev == NULL)
    {
      return -ENODEV;
    }
  int access = file->f_oflags & O_ACCMODE;
  if ((access != O_RDONLY && access != O_WRONLY && access != O_RDWR) ||
      (file->f_oflags & (O_TRUNC | O_APPEND)) != 0)
    {
      return -EINVAL;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->registered)
    {
      ret = -ENODEV;
    }
  else if (dev->opens != 0)
    {
      ret = -EBUSY;
    }
  else if (dev->fault)
    {
      ret = -EUCLEAN;
    }
  else
    {
      dev->opens = 1;
      file->f_pos = 0;
      ret = 0;
    }
  return unlock_error(dev, ret);
}

static int interface_close(struct file *file)
{
  struct pl011_uart_dev_s *dev = device(file);
  if (dev == NULL)
    {
      return -ENODEV;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens == 0)
    {
      ret = -EUCLEAN;
    }
  else if (dev->poll != NULL || dev->waiters != 0 ||
           dev->write_waiters != 0 || dev->modem_waiters != 0)
    {
      ret = -EBUSY;
    }
  else
    {
      ret = restore_stream(dev);
      if (ret == 0)
        {
          dev->opens = 0;
          file->f_pos = 0;
        }
    }
  return unlock_error(dev, ret);
}

static int modem_status_locked(struct pl011_uart_dev_s *dev,
                               struct pl011_uart_modem_s *modem)
{
  if (dev->fault)
    {
      return -EUCLEAN;
    }
  if (!dev->configured)
    {
      return -EAGAIN;
    }
  if (dev->ops.modem_status == NULL)
    {
      return -ENOTSUP;
    }
  memset(modem, 0, sizeof(*modem));
  int ret = dev->ops.modem_status(dev->ops.context, modem);
  if (ret < 0 && ret != -ENOTSUP && ret != -EBUSY)
    {
      fail_device(dev);
    }
  return ret;
}

/* Called with dev->lock held and returns with it held. The configured
 * timeout bounds an otherwise indefinite hardware line wait. */
static int wait_modem_change_locked(struct pl011_uart_dev_s *dev,
                                    uint32_t mask, bool *lock_held)
{
  if (mask == 0)
    {
      return -EINVAL;
    }
  if ((mask & ~TIOCM_CTS) != 0)
    {
      return -ENOTSUP;
    }
  if (dev->fault)
    {
      return -EUCLEAN;
    }
  if (!dev->configured)
    {
      return -EAGAIN;
    }
  if (dev->ops.modem_wait == NULL || dev->ops.modem_cancel == NULL)
    {
      return -ENOTSUP;
    }

  struct pl011_uart_modem_s initial;
  int ret = modem_status_locked(dev, &initial);
  if (ret < 0)
    {
      return ret;
    }
  int baseline = initial.cts ? TIOCM_CTS : 0;
  uint32_t total = USEC2TICK(dev->config.timeout_us);
  if (total == 0)
    {
      total = 1;
    }
  clock_t start = clock_systime_ticks();
  unsigned int immediate = 0;

  for (;;)
    {
      int waited = 0;
      bool timed_out = false;
      uint32_t elapsed = (uint32_t)(clock_systime_ticks() - start);
      if (elapsed >= total)
        {
          return -ETIMEDOUT;
        }

      struct pl011_uart_modem_s snapshot;
      dev->modem_waiters++;
      ret = dev->ops.modem_wait(dev->ops.context, &snapshot);
      if (ret < 0)
        {
          dev->modem_waiters--;
          if (ret != -ENOTSUP && ret != -EBUSY)
            {
              fail_device(dev);
            }
          return ret;
        }
      if (ret > 1)
        {
          dev->modem_waiters--;
          fail_device(dev);
          return -EIO;
        }
      if ((snapshot.cts ? TIOCM_CTS : 0) != baseline)
        {
          if (ret == 1)
            {
              int cancel = dev->ops.modem_cancel(dev->ops.context);
              dev->modem_waiters--;
              if (cancel < 0)
                {
                  fail_device(dev);
                  return cancel;
                }
            }
          else
            {
              dev->modem_waiters--;
            }
          return 0;
        }
      if (ret == 0)
        {
          dev->modem_waiters--;
          if (++immediate >= 1024u)
            {
              return -EIO;
            }
        }
      else if (ret == 1)
        {
          ret = unlock_error(dev, 0);
          if (ret < 0)
            {
              (void)dev->ops.modem_cancel(dev->ops.context);
              dev->modem_waiters--;
              return ret;
            }
          waited = nxsem_tickwait(&dev->modem_wait, total - elapsed);
          ret = lock_device(dev);
          if (ret < 0)
            {
              (void)dev->ops.modem_cancel(dev->ops.context);
              dev->modem_waiters--;
              *lock_held = false;
              return ret;
            }
          int cancel = dev->ops.modem_cancel(dev->ops.context);
          dev->modem_waiters--;
          if (cancel < 0)
            {
              fail_device(dev);
              return cancel;
            }
          if (waited < 0 && waited != -ETIMEDOUT)
            {
              return waited;
            }
          timed_out = waited == -ETIMEDOUT;
          immediate = 0;
        }

      struct pl011_uart_modem_s current;
      ret = modem_status_locked(dev, &current);
      if (ret < 0)
        {
          return ret;
        }
      if ((current.cts ? TIOCM_CTS : 0) != baseline)
        {
          return 0;
        }
      if (timed_out)
        {
          return -ETIMEDOUT;
        }
    }
}

static int interface_ioctl(struct file *file, int command,
                           unsigned long argument)
{
  struct pl011_uart_dev_s *dev = device(file);
  if (dev == NULL)
    {
      return -ENODEV;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  bool lock_held = true;
  if (!dev->registered || dev->opens == 0)
    {
      ret = -ENODEV;
      goto out;
    }
  if (dev->write_waiters != 0 || dev->modem_waiters != 0)
    {
      ret = -EBUSY;
      goto out;
    }
  switch (command)
    {
      case PL011_UARTIOC_SET_CONFIG:
        {
          struct pl011_uart_dev_config_s config;
          if (argument == 0 ||
              wraps((void *)(uintptr_t)argument, sizeof(config)) ||
              overlaps((void *)(uintptr_t)argument, sizeof(config), dev,
                       sizeof(*dev)) ||
              !valid_config((void *)(uintptr_t)argument))
            {
              ret = -EINVAL;
              break;
            }
          memcpy(&config, (void *)(uintptr_t)argument, sizeof(config));
          ret = configure_locked(dev, config.baud_hz,
                                 config.flow_control != 0, config.timeout_us,
                                 NULL);
          if (ret == 0)
            {
              record_termios(dev, NULL, config.baud_hz,
                             config.flow_control != 0);
              file->f_pos = 0;
            }
        }
        break;

      case PL011_UARTIOC_GET_CONFIG:
        if (argument == 0 ||
            wraps((void *)(uintptr_t)argument, sizeof(dev->config)) ||
            overlaps((void *)(uintptr_t)argument, sizeof(dev->config), dev,
                     sizeof(*dev)))
          {
            ret = -EINVAL;
          }
        else if (dev->fault)
          {
            ret = -EUCLEAN;
          }
        else if (!dev->configured)
          {
            ret = -EAGAIN;
          }
        else
          {
            memcpy((void *)(uintptr_t)argument, &dev->config,
                   sizeof(dev->config));
            ret = 0;
          }
        break;

      case PL011_UARTIOC_RESTORE:
        if (argument != 0)
          {
            ret = -EINVAL;
          }
        else
          {
            ret = restore_stream(dev);
            file->f_pos = 0;
          }
        break;

      case PL011_UARTIOC_STATUS:
        if (argument == 0 ||
            wraps((void *)(uintptr_t)argument, sizeof(
                    struct pl011_uart_dev_status_s)) ||
            overlaps((void *)(uintptr_t)argument,
                     sizeof(struct pl011_uart_dev_status_s), dev,
                     sizeof(*dev)))
          {
            ret = -EINVAL;
          }
        else
          {
            struct pl011_uart_dev_status_s status;
            memset(&status, 0, sizeof(status));
            status.baud_hz = dev->config.baud_hz;
            status.timeout_us = dev->config.timeout_us;
            status.flow_control = dev->config.flow_control;
            status.configured = dev->configured;
            status.fault = dev->fault;
            status.opens = (uint8_t)dev->opens;
            memcpy((void *)(uintptr_t)argument, &status, sizeof(status));
            ret = 0;
          }
        break;

      case PL011_UARTIOC_FLUSH:
        if (argument != 0 || !dev->configured || dev->fault)
          {
            ret = argument != 0 ? -EINVAL :
                  dev->fault ? -EUCLEAN : -EAGAIN;
          }
        else
          {
            ret = flush_locked(dev);
          }
        break;

      case PL011_UARTIOC_RX_ERRORS:
        {
          uint32_t *mask = (uint32_t *)(uintptr_t)argument;
          if (mask == NULL || wraps(mask, sizeof(*mask)) ||
              overlaps(mask, sizeof(*mask), dev, sizeof(*dev)))
            {
              ret = -EINVAL;
            }
          else if (dev->fault)
            {
              ret = -EUCLEAN;
            }
          else if (!dev->configured)
            {
              ret = -EAGAIN;
            }
          else if (dev->ops.rx_errors == NULL)
            {
              ret = -ENOTSUP;
            }
          else
            {
              ret = dev->ops.rx_errors(dev->ops.context, mask);
              if (ret < 0 && ret != -ENOTSUP && ret != -EBUSY)
                {
                  fail_device(dev);
                }
            }
        }
        break;

      case TCGETS:
        if (argument == 0 ||
            wraps((void *)(uintptr_t)argument, sizeof(dev->termios)) ||
            overlaps((void *)(uintptr_t)argument, sizeof(dev->termios), dev,
                     sizeof(*dev)))
          {
            ret = -EINVAL;
          }
        else if (dev->fault)
          {
            ret = -EUCLEAN;
          }
        else
          {
            memcpy((void *)(uintptr_t)argument, &dev->termios,
                   sizeof(dev->termios));
            ret = 0;
          }
        break;

      case TCSETS:
      case TCSETSW:
      case TCSETSF:
        {
          struct termios termios;
          if (argument == 0 ||
              wraps((void *)(uintptr_t)argument, sizeof(termios)) ||
              overlaps((void *)(uintptr_t)argument, sizeof(termios), dev,
                       sizeof(*dev)) ||
              !valid_termios((const void *)(uintptr_t)argument))
            {
              ret = -EINVAL;
              break;
            }
          memcpy(&termios, (void *)(uintptr_t)argument, sizeof(termios));
          enum termios_change_e change = command == TCSETSF ?
                                         TERMIOS_FLUSH : command == TCSETSW ?
                                         TERMIOS_DRAIN : TERMIOS_NOW;
          ret = termios_apply_locked(dev, &termios, change);
          if (ret == 0)
            {
              file->f_pos = 0;
            }
        }
        break;

      case TCFLSH:
        if (argument > TCIOFLUSH)
          {
            ret = -EINVAL;
          }
        else if (argument == TCIFLUSH)
          {
            ret = discard_locked(dev);
          }
        else if (argument == TCOFLUSH)
          {
            ret = flush_locked(dev);
          }
        else
          {
            ret = discard_locked(dev);
            if (ret == 0)
              {
                ret = flush_locked(dev);
              }
          }
        break;

      case TCDRN:
        if (argument != 0)
          {
            ret = -EINVAL;
          }
        else if (dev->fault)
          {
            ret = -EUCLEAN;
          }
        else if (!dev->configured)
          {
            ret = 0;
          }
        else
          {
            ret = flush_locked(dev);
          }
        break;

      case TIOCSBRK:
      case TIOCCBRK:
        if (argument != 0)
          {
            ret = -EINVAL;
          }
        else if (!dev->configured)
          {
            ret = dev->fault ? -EUCLEAN :
                  command == TIOCCBRK ? 0 : -EAGAIN;
          }
        else
          {
            ret = dev->ops.set_break(dev->ops.context,
                                     command == TIOCSBRK);
            if (ret < 0 && ret != -EBUSY)
              {
                fail_device(dev);
              }
          }
        break;

      case TIOCMGET:
        {
          int *bits = (int *)(uintptr_t)argument;
          struct pl011_uart_modem_s modem;
          if (bits == NULL ||
              wraps(bits, sizeof(*bits)) ||
              overlaps(bits, sizeof(*bits), dev, sizeof(*dev)))
            {
              ret = -EINVAL;
            }
          else
            {
              ret = modem_status_locked(dev, &modem);
              if (ret == 0)
                {
                  *bits = (modem.cts ? TIOCM_CTS : 0) |
                          (modem.rts_known && modem.rts ?
                           TIOCM_RTS : 0);
                }
            }
        }
        break;

      case TIOCMIWAIT:
        ret = wait_modem_change_locked(dev, (uint32_t)argument, &lock_held);
        break;

      case TIOCGICOUNT:
        {
          struct serial_icounter_struct *counters =
            (struct serial_icounter_struct *)(uintptr_t)argument;
          struct pl011_uart_dev_counters_s lower;
          if (counters == NULL ||
              wraps(counters, sizeof(*counters)) ||
              overlaps(counters, sizeof(*counters), dev, sizeof(*dev)))
            {
              ret = -EINVAL;
            }
          else if (dev->fault)
            {
              ret = -EUCLEAN;
            }
          else if (!dev->configured)
            {
              ret = -EAGAIN;
            }
          else if (dev->ops.modem_counters == NULL)
            {
              ret = -ENOTSUP;
            }
          else
            {
              memset(&lower, 0, sizeof(lower));
              ret = dev->ops.modem_counters(dev->ops.context, &lower);
              if (ret < 0 && ret != -ENOTSUP && ret != -EBUSY)
                {
                  fail_device(dev);
                }
              else if (ret == 0)
                {
                  struct serial_icounter_struct output = { 0 };
                  output.cts = serial_count(lower.cts);
                  output.rx = serial_count(lower.rx);
                  output.tx = serial_count(dev->tx_count);
                  output.frame = serial_count(lower.frame);
                  output.overrun = serial_count(lower.overrun);
                  output.parity = serial_count(lower.parity);
                  output.brk = serial_count(lower.brk);
                  output.buf_overrun = serial_count(lower.buf_overrun);
                  memcpy(counters, &output, sizeof(output));
                }
            }
        }
        break;

      case TIOCMSET:
      case TIOCMBIC:
      case TIOCMBIS:
        {
          const int *request = (const int *)(uintptr_t)argument;
          bool asserted = false;
          bool change = false;
          if (request == NULL ||
              wraps(request, sizeof(*request)) ||
              overlaps(request, sizeof(*request), dev, sizeof(*dev)))
            {
              ret = -EINVAL;
              break;
            }
          int bits = *request;
          if ((bits & ~TIOCM_RTS) != 0)
            {
              ret = -ENOTSUP;
              break;
            }
          if (command == TIOCMSET)
            {
              asserted = (bits & TIOCM_RTS) != 0;
              change = true;
            }
          else if ((bits & TIOCM_RTS) != 0)
            {
              asserted = command == TIOCMBIS;
              change = true;
            }
          if (!change)
            {
              ret = dev->fault ? -EUCLEAN :
                    !dev->configured ? -EAGAIN : 0;
              break;
            }
          if (dev->fault)
            {
              ret = -EUCLEAN;
            }
          else if (!dev->configured)
            {
              ret = -EAGAIN;
            }
          else if (dev->ops.set_rts == NULL)
            {
              ret = -ENOTSUP;
            }
          else
            {
              ret = dev->ops.set_rts(dev->ops.context, asserted);
              if (ret < 0 && ret != -ENOTSUP && ret != -EBUSY)
                {
                  fail_device(dev);
                }
            }
        }
        break;

      case TCSBRK:
      case TCSBRKP:
        {
          unsigned long duration_ms = argument == 0 ? 400ul : argument;
          if (duration_ms > 60000ul)
            {
              ret = -EINVAL;
              break;
            }
          ret = flush_locked(dev);
          if (ret < 0)
            {
              break;
            }
          ret = dev->ops.set_break(dev->ops.context, true);
          if (ret < 0)
            {
              fail_device(dev);
              break;
            }

          uint32_t total = USEC2TICK((uint32_t)duration_ms * 1000u);
          if (total == 0)
            {
              total = 1;
            }
          dev->write_waiters++;
          ret = unlock_error(dev, 0);
          if (ret < 0)
            {
              dev->write_waiters--;
              (void)dev->ops.set_break(dev->ops.context, false);
              fail_device(dev);
              break;
            }
          clock_t start = clock_systime_ticks();
          int waited = 0;
          for (;;)
            {
              uint32_t elapsed =
                (uint32_t)(clock_systime_ticks() - start);
              if (elapsed >= total)
                {
                  break;
                }
              waited = nxsem_tickwait(&dev->write_wait, total - elapsed);
              if (waited < 0)
                {
                  break;
                }
            }
          ret = lock_device(dev);
          if (ret < 0)
            {
              dev->write_waiters--;
              (void)dev->ops.set_break(dev->ops.context, false);
              fail_device(dev);
              break;
            }
          dev->write_waiters--;
          int stop = dev->ops.set_break(dev->ops.context, false);
          if (stop < 0)
            {
              fail_device(dev);
              ret = stop;
            }
          else
            {
              ret = waited < 0 && waited != -ETIMEDOUT ? waited : 0;
            }
        }
        break;

      default:
        ret = -ENOTTY;
        break;
    }

out:
  return lock_held ? unlock_error(dev, ret) : ret;
}

static uint32_t ticks_remaining(clock_t start, uint32_t total);

static ssize_t write_raw_locked(struct pl011_uart_dev_s *dev,
                                struct file *file, const uint8_t *buffer,
                                size_t length)
{
  uint32_t outer = USEC2TICK(dev->config.timeout_us);
  if (outer == 0)
    {
      outer = 1;
    }
  clock_t start = clock_systime_ticks();
  bool nonblock = (file->f_oflags & O_NONBLOCK) != 0;
  unsigned int attempts = 0;
  size_t count = 0;

  while (count < length)
    {
      if (dev->fault)
        {
          return count != 0 ? (ssize_t)count : -EUCLEAN;
        }
      int ready = dev->ops.write_ready(dev->ops.context);
      if (ready < 0)
        {
          fail_device(dev);
          return count != 0 ? (ssize_t)count : ready;
        }
      if (ready > 0)
        {
          int ret = dev->ops.write_byte(dev->ops.context, buffer[count]);
          if (ret == 0)
            {
              if (dev->tx_count != UINT32_MAX)
                {
                  dev->tx_count++;
                }
              count++;
              continue;
            }
          if (ret != -EAGAIN)
            {
              if (ret == -EUCLEAN || ret == -EIO)
                {
                  fail_device(dev);
                }
              return count != 0 ? (ssize_t)count : ret;
            }
        }

      if (nonblock)
        {
          return count != 0 ? (ssize_t)count : -EAGAIN;
        }
      uint32_t remaining = ticks_remaining(start, outer);
      if (remaining == 0 || ++attempts >= outer * 2u + 1024u)
        {
          return count != 0 ? (ssize_t)count : -ETIMEDOUT;
        }

      dev->write_waiters++;
      int armed = dev->ops.write_wait(dev->ops.context);
      if (armed < 0)
        {
          dev->write_waiters--;
          fail_device(dev);
          return count != 0 ? (ssize_t)count : armed;
        }
      int ret = unlock_error(dev, 0);
      if (ret < 0)
        {
          if (armed > 0)
            {
              (void)dev->ops.write_cancel(dev->ops.context);
            }
          dev->write_waiters--;
          return count != 0 ? (ssize_t)count : ret;
        }
      int waited = nxsem_tickwait(&dev->write_wait,
                                  armed > 0 ? remaining : 1);
      ret = lock_device(dev);
      if (ret < 0)
        {
          if (armed > 0)
            {
              (void)dev->ops.write_cancel(dev->ops.context);
            }
          dev->write_waiters--;
          return count != 0 ? (ssize_t)count : ret;
        }
      if (armed > 0)
        {
          int cancel = dev->ops.write_cancel(dev->ops.context);
          if (cancel < 0)
            {
              dev->write_waiters--;
              fail_device(dev);
              return count != 0 ? (ssize_t)count : cancel;
            }
        }
      dev->write_waiters--;
      if (waited < 0 && waited != -ETIMEDOUT)
        {
          return count != 0 ? (ssize_t)count : waited;
        }
    }
  return (ssize_t)count;
}

static ssize_t interface_write(struct file *file, const char *buffer,
                               size_t length)
{
  struct pl011_uart_dev_s *dev = device(file);
  if (dev == NULL)
    {
      return -ENODEV;
    }
  if ((file->f_oflags & O_ACCMODE) == O_RDONLY)
    {
      return -EBADF;
    }
  if (length == 0)
    {
      return 0;
    }
  if (buffer == NULL || length > PL011_UART_DEV_MAX_XFER ||
      wraps(buffer, length) || overlaps(buffer, length, dev, sizeof(*dev)))
    {
      return -EINVAL;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->configured || dev->fault)
    {
      ret = dev->fault ? -EUCLEAN : -EAGAIN;
    }
  else if (file->f_pos < 0 || (uint64_t)file->f_pos > INT64_MAX - length)
    {
      ret = -EOVERFLOW;
    }
  else
    {
      ret = (int)write_raw_locked(dev, file, (const uint8_t *)buffer, length);
      if (ret < 0)
        {
          return unlock_error(dev, ret);
        }
      else
        {
          file->f_pos += (off_t)ret;
        }
    }
  return unlock_error(dev, ret);
}

/* Called with dev->lock held. The lock is released only while waiting and
 * reacquired before every normal return. A positive result means lower RX is
 * ready; negative results preserve timeout, signal and lower fault outcomes. */
static int wait_readable(struct pl011_uart_dev_s *dev, uint32_t total,
                         bool nonblock)
{
  if (total == 0)
    {
      total = 1;
    }
  clock_t start = clock_systime_ticks();
  for (;;)
    {
      int ready = dev->ops.ready(dev->ops.context);
      if (ready != 0)
        {
          return ready;
        }
      if (nonblock)
        {
          return -EAGAIN;
        }

      uint32_t elapsed = (uint32_t)(clock_systime_ticks() - start);
      if (elapsed >= total)
        {
          return -ETIMEDOUT;
        }

      dev->waiters++;
      ready = dev->ops.ready(dev->ops.context);
      if (ready != 0)
        {
          dev->waiters--;
          return ready;
        }

      int ret = unlock_error(dev, 0);
      if (ret < 0)
        {
          dev->waiters--;
          return ret;
        }
      int waited = nxsem_tickwait(&dev->read_wait, total - elapsed);
      ret = lock_device(dev);
      if (ret < 0)
        {
          dev->waiters--;
          return ret;
        }
      dev->waiters--;
      if (waited < 0)
        {
          return waited;
        }
    }
}

static uint32_t ticks_remaining(clock_t start, uint32_t total)
{
  uint32_t elapsed = (uint32_t)(clock_systime_ticks() - start);
  return elapsed >= total ? 0 : total - elapsed;
}

/* Return a short raw read count, zero for an expired VMIN=0 timer, or a
 * negative errno. VMIN/VTIME follow non-canonical terminal semantics; the
 * configured timeout remains an outer safety bound so a stuck peer cannot
 * sleep a reader indefinitely. */
static ssize_t read_raw_locked(struct pl011_uart_dev_s *dev, struct file *file,
                               uint8_t *buffer, size_t length)
{
  uint8_t vmin = dev->termios.c_cc[VMIN];
  uint8_t vtime = dev->termios.c_cc[VTIME];
  size_t threshold = vmin == 0 ? 0 : vmin;
  if (threshold > length)
    {
      threshold = length;
    }
  bool nonblock = (file->f_oflags & O_NONBLOCK) != 0;
  bool instant_zero = vmin == 0 && vtime == 0;
  uint32_t outer = USEC2TICK(dev->config.timeout_us);
  if (outer == 0)
    {
      outer = 1;
    }
  uint32_t timer_total = vtime == 0 ? 0 :
                         USEC2TICK((uint32_t)vtime * 100000u);
  if (vtime != 0 && timer_total == 0)
    {
      timer_total = 1;
    }
  clock_t start = clock_systime_ticks();
  clock_t timer_start = start;
  size_t count = 0;

  while (count < length)
    {
      if (dev->fault)
        {
          return -EUCLEAN;
        }
      int ready = dev->ops.ready(dev->ops.context);
      if (ready < 0)
        {
          fail_device(dev);
          return -EUCLEAN;
        }
      if (ready > 0)
        {
          uint8_t byte = 0;
          int ret = dev->ops.read(dev->ops.context, &byte, 1,
                                  dev->config.timeout_us);
          if (ret < 0)
            {
              if (ret == -EUCLEAN)
                {
                  fail_device(dev);
                  return -EUCLEAN;
                }
              if (ret == -EIO && (dev->termios.c_iflag & IGNBRK) != 0 &&
                  dev->ops.rx_error_take != NULL)
                {
                  int take = dev->ops.rx_error_take(dev->ops.context,
                                                    PL011_RX_ERROR_BREAK);
                  if (take == 0)
                    {
                      continue;
                    }
                  if (take == -EUCLEAN)
                    {
                      fail_device(dev);
                      return -EUCLEAN;
                    }
                }
              if (ret == -ETIMEDOUT && count != 0)
                {
                  return (ssize_t)count;
                }
              return ret;
            }
          if ((dev->termios.c_iflag & IGNCR) != 0 && byte == '\r')
            {
              continue;
            }
          byte = (dev->termios.c_iflag & ICRNL) != 0 && byte == '\r' ?
                 '\n' : byte;
          byte = (dev->termios.c_iflag & INLCR) != 0 && byte == '\n' ?
                 '\r' : byte;
          buffer[count++] = (dev->termios.c_iflag & ISTRIP) != 0 ?
                            (uint8_t)(byte & 0x7fu) : byte;
          if (vtime != 0)
            {
              timer_start = clock_systime_ticks();
            }
          continue;
        }

      if (count != 0 && (count >= threshold || vmin == 0))
        {
          return (ssize_t)count;
        }
      if (instant_zero)
        {
          return (ssize_t)count;
        }
      if (nonblock)
        {
          return count != 0 ? (ssize_t)count : -EAGAIN;
        }

      uint32_t remaining = ticks_remaining(start, outer);
      if (remaining == 0)
        {
          if (count != 0)
            {
              return (ssize_t)count;
            }
          return vmin == 0 ? 0 : -ETIMEDOUT;
        }
      uint32_t waiting = remaining;
      if (vtime != 0 && (vmin == 0 || count != 0))
        {
          uint32_t interbyte = ticks_remaining(timer_start, timer_total);
          if (interbyte == 0)
            {
              return count != 0 ? (ssize_t)count : 0;
            }
          if (interbyte < waiting)
            {
              waiting = interbyte;
            }
        }

      int waited = wait_readable(dev, waiting, false);
      if (waited < 0)
        {
          if (waited == -EUCLEAN || waited == -EIO)
            {
              fail_device(dev);
              return -EUCLEAN;
            }
          if (waited == -ETIMEDOUT)
            {
              if (count != 0)
                {
                  return (ssize_t)count;
                }
              return vmin == 0 ? 0 : -ETIMEDOUT;
            }
          if (waited == -EINTR && count != 0)
            {
              return (ssize_t)count;
            }
          return waited;
        }
    }
  return (ssize_t)count;
}

static ssize_t interface_read(struct file *file, char *buffer, size_t length)
{
  struct pl011_uart_dev_s *dev = device(file);
  if (dev == NULL)
    {
      return -ENODEV;
    }
  if ((file->f_oflags & O_ACCMODE) == O_WRONLY)
    {
      return -EBADF;
    }
  if (length == 0)
    {
      return 0;
    }
  if (buffer == NULL || length > PL011_UART_DEV_MAX_XFER ||
      wraps(buffer, length) || overlaps(buffer, length, dev, sizeof(*dev)))
    {
      return -EINVAL;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (!dev->configured || dev->fault)
    {
      ret = dev->fault ? -EUCLEAN : -EAGAIN;
    }
  else if (file->f_pos < 0 || (uint64_t)file->f_pos > INT64_MAX - length)
    {
      ret = -EOVERFLOW;
    }
  else
    {
      ret = (int)read_raw_locked(dev, file, (uint8_t *)buffer, length);
      if (ret < 0)
        {
          memset(buffer, 0, length);
        }
      else
        {
          file->f_pos += (off_t)ret;
        }
    }
  return unlock_error(dev, ret);
}

static off_t interface_seek(struct file *file, off_t offset, int whence)
{
  (void)offset;
  (void)whence;
  return device(file) == NULL ? -ENODEV : -ESPIPE;
}

static int interface_poll(struct file *file, struct pollfd *fds, bool setup)
{
  struct pl011_uart_dev_s *dev = device(file);
  if (dev == NULL)
    {
      return -ENODEV;
    }
  if (fds == NULL)
    {
      return -EINVAL;
    }
  int access = file->f_oflags & O_ACCMODE;
  if (access != O_RDONLY && access != O_WRONLY && access != O_RDWR)
    {
      return -EBADF;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens == 0)
    {
      ret = -ENODEV;
    }
  else if (setup)
    {
      if (dev->poll != NULL || fds->priv != NULL)
        {
          ret = -EBUSY;
        }
      else
        {
          dev->poll = fds;
          fds->priv = dev;
          bool lower_fault;
          pollevent_t events = ready_events(dev, access, &lower_fault);
          if (lower_fault)
            {
              fail_device(dev);
            }
          poll_notify(&dev->poll, 1, events);
          ret = 0;
        }
    }
  else if (dev->poll != fds || fds->priv != dev)
    {
      ret = -EINVAL;
    }
  else
    {
      dev->poll = NULL;
      fds->priv = NULL;
      ret = 0;
    }
  return unlock_error(dev, ret);
}

static const struct file_operations g_pl011_uart_dev_fops =
{
  .open = interface_open,
  .close = interface_close,
  .read = interface_read,
  .write = interface_write,
  .seek = interface_seek,
  .ioctl = interface_ioctl,
  .poll = interface_poll,
};

int pl011_uart_dev_register(struct pl011_uart_dev_s *dev, const char *path,
                            const struct pl011_uart_dev_ops_s *ops)
{
  if (dev == NULL || !valid_path(path) || ops == NULL ||
      ops->configure == NULL || ops->configure_format == NULL ||
      ops->write_ready == NULL ||
      ops->write_byte == NULL || ops->write_wait == NULL ||
      ops->write_cancel == NULL || ops->read == NULL || ops->flush == NULL ||
      ops->set_break == NULL || ops->discard == NULL ||
      ops->restore == NULL || ops->recover == NULL || ops->ready == NULL)
    {
      return -EINVAL;
    }
  if ((ops->modem_wait == NULL) != (ops->modem_cancel == NULL))
    {
      return -EINVAL;
    }
  if (wraps(ops, sizeof(*ops)) ||
      overlaps(ops, sizeof(*ops), dev, sizeof(*dev)) ||
      overlaps(path, strlen(path) + 1u, dev, sizeof(*dev)))
    {
      return -EINVAL;
    }
  if (dev->identity != NULL)
    {
      return -EBUSY;
    }
  memset(dev, 0, sizeof(*dev));
  dev->termios = default_termios();
  memcpy(dev->path, path, strlen(path) + 1u);
  int ret = nxmutex_init(&dev->lock);
  if (ret < 0)
    {
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  dev->ops = *ops;
  dev->identity = dev;
  dev->registered = true;
  ret = nxsem_init(&dev->read_wait, 0, 0);
  if (ret < 0)
    {
      (void)nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  ret = nxsem_init(&dev->write_wait, 0, 0);
  if (ret < 0)
    {
      (void)nxsem_destroy(&dev->read_wait);
      (void)nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  ret = nxsem_init(&dev->modem_wait, 0, 0);
  if (ret < 0)
    {
      (void)nxsem_destroy(&dev->write_wait);
      (void)nxsem_destroy(&dev->read_wait);
      (void)nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  ret = register_driver(dev->path, &g_pl011_uart_dev_fops, 0666, dev);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret < 0)
    {
      (void)nxsem_destroy(&dev->modem_wait);
      (void)nxsem_destroy(&dev->write_wait);
      (void)nxsem_destroy(&dev->read_wait);
      (void)nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
      return ret;
    }
  return 0;
}

int pl011_uart_dev_unregister(struct pl011_uart_dev_s *dev)
{
  if (dev == NULL || dev->identity != dev || !dev->registered)
    {
      return -ENODEV;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens != 0 || dev->poll != NULL || dev->waiters != 0 ||
      dev->write_waiters != 0 || dev->modem_waiters != 0 ||
      dev->configured || dev->fault)
    {
      ret = -EBUSY;
    }
  else
    {
      ret = unregister_driver(dev->path);
      if (ret == 0)
        {
          dev->registered = false;
        }
      else if (ret > 0)
        {
          ret = -EIO;
        }
    }
  ret = unlock_error(dev, ret);
  if (ret == 0)
    {
      (void)nxsem_destroy(&dev->modem_wait);
      (void)nxsem_destroy(&dev->write_wait);
      (void)nxsem_destroy(&dev->read_wait);
      (void)nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
    }
  return ret;
}

int pl011_uart_dev_recover_close(struct pl011_uart_dev_s *dev)
{
  if (dev == NULL || dev->identity != dev || !dev->registered)
    {
      return -ENODEV;
    }
  int ret = lock_device(dev);
  if (ret < 0)
    {
      return ret;
    }
  if (dev->opens != 0 || dev->poll != NULL || dev->waiters != 0 ||
      dev->write_waiters != 0 || dev->modem_waiters != 0)
    {
      ret = -EBUSY;
    }
  else
    {
      ret = unregister_driver(dev->path);
      if (ret == 0)
        {
          dev->registered = false;
        }
      else if (ret > 0)
        {
          ret = -EIO;
        }
    }
  ret = unlock_error(dev, ret);
  if (ret == 0)
    {
      (void)nxsem_destroy(&dev->modem_wait);
      (void)nxsem_destroy(&dev->write_wait);
      (void)nxsem_destroy(&dev->read_wait);
      (void)nxmutex_destroy(&dev->lock);
      memset(dev, 0, sizeof(*dev));
    }
  return ret;
}
