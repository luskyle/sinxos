/****************************************************************************
 * drivers/mmc/sdhci_sdio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * SDHCI SDIO identification, CMD52 byte access and CMD53 PIO data transfers,
 * with polled or blocking IRQ completion. Register layout checked against
 * Linux v6.12
 * drivers/mmc/host/sdhci.c, sdhci-iproc.c (GPL-2.0+) and sdio_ops.c.
 * This is an independent Apache-2.0 implementation.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "sdhci_sdio.h"

#define SDHCI_BLOCK             0x04u
#define SDHCI_ARGUMENT          0x08u
#define SDHCI_COMMAND           0x0cu
#define SDHCI_RESPONSE          0x10u
#define SDHCI_BUFFER            0x20u
#define SDHCI_PRESENT_STATE     0x24u
#define SDHCI_CONTROL0          0x28u
#define SDHCI_CONTROL1          0x2cu
#define SDHCI_STATUS            0x30u
#define SDHCI_STATUS_ENABLE     0x34u
#define SDHCI_SIGNAL_ENABLE     0x38u
#define SDHCI_CAPABILITIES      0x40u
#define SDHCI_VERSION           0xfcu

#define SDHCI_INT_COMMAND       (1u << 0)
#define SDHCI_INT_TRANSFER      (1u << 1)
#define SDHCI_INT_SPACE         (1u << 4)
#define SDHCI_INT_AVAILABLE     (1u << 5)
#define SDHCI_INT_ERROR         (1u << 15)
#define SDHCI_INT_CMD_TIMEOUT   (1u << 16)
#define SDHCI_INT_DATA_TIMEOUT  (1u << 20)
#define SDHCI_INT_CARD_INT      (1u << 8)
#define SDHCI_STATUS_ERRORS     0xffff8000u
#define SDHCI_ERROR_MASK        (SDHCI_INT_ERROR | 0xffff0000u)

#define SDIO_CCCR_IENX          0x04u
#define SDIO_CCCR_INTX          0x05u
#define SDHCI_PRESENT_INHIBIT   3u
#define SDHCI_PRESENT_SPACE     0x00000400u
#define SDHCI_PRESENT_AVAILABLE 0x00000800u

#define SDHCI_RESP_NONE         0x00u
#define SDHCI_RESP_LONG         0x09u
#define SDHCI_RESP_SHORT        0x1au
#define SDHCI_RESP_BUSY         0x1bu
#define SDHCI_RESP_OCR          0x02u
#define SDHCI_CMD_DATA          0x20u

#define SDHCI_TRNS_COUNT        (1u << 1)
#define SDHCI_TRNS_READ         (1u << 4)
#define SDHCI_TRNS_MULTI        (1u << 5)

#define SDHCI_RESET_ALL         0x01u
#define SDHCI_RESET_CMD         0x02u
#define SDHCI_RESET_DATA        0x04u

#define SDHCI_POLL_US           10u
#define SDHCI_IO_TIMEOUT_US     1000000u
#define SDHCI_INIT_CLOCK_HZ     400000u
#define SDHCI_R5_ERROR_MASK     0x0000cb00u
#define SDHCI_R5_DATA_MASK      0x000000ffu
#define SDHCI_R5_RANGE          0x00000100u
#define SDHCI_R5_FUNCTION       0x00000200u
#define SDHCI_MAX_BYTE_COUNT    512u
#define SDHCI_MAX_BLOCK_COUNT   511u
#define SDIO_OCR_VOLTAGE_MASK   0x00ffff00u
#define SDIO_OCR_3V3_MASK       0x00300000u

static uint32_t sdhci_read(struct sdhci_sdio_host_s *host,
                           unsigned int offset)
{
  return host->ops.read(host->ops.context, offset);
}

static void sdhci_write(struct sdhci_sdio_host_s *host,
                        unsigned int offset, uint32_t value)
{
  host->ops.write(host->ops.context, offset, value);
}

static void sdhci_delay(struct sdhci_sdio_host_s *host,
                        unsigned int microseconds)
{
  host->ops.delay_us(host->ops.context, microseconds);
}

static int sdhci_status_error(uint32_t status)
{
  return (status & (SDHCI_INT_CMD_TIMEOUT | SDHCI_INT_DATA_TIMEOUT)) != 0 ?
         -ETIMEDOUT : -EIO;
}

int sdhci_sdio_enable_irq(struct sdhci_sdio_host_s *host,
                          const struct sdhci_sdio_event_ops_s *event)
{
  if (host == NULL || event == NULL || host->ops.read == NULL ||
      host->ops.write == NULL || host->version == 0 ||
      event->lock == NULL || event->unlock == NULL || event->wait == NULL ||
      event->notify == NULL || event->time_us == NULL)
    {
      return -EINVAL;
    }

  if (host->irq_enabled || sdhci_read(host, SDHCI_SIGNAL_ENABLE) != 0 ||
      (sdhci_read(host, SDHCI_PRESENT_STATE) & SDHCI_PRESENT_INHIBIT) != 0)
    {
      return -EBUSY;
    }

  host->event = *event;
  host->irq_error = 0;
  host->irq_count = 0;
  host->card_irq_count = 0;
  host->card_irq_pending = false;
  host->irq_waits = 0;
  host->irq_notified = false;
  host->card_irq_signal = 0;
  host->function_irq_enabled = false;
  host->irq_enabled = true;
  return 0;
}

void sdhci_sdio_disable_irq(struct sdhci_sdio_host_s *host)
{
  unsigned long flags;
  uint8_t enabled = 0;
  uint8_t flags8 = 0;
  int ret = 0;

  if (host != NULL && host->irq_enabled)
    {
      flags = host->event.lock(host->event.context);
      if (host->function_irq_enabled)
        {
          ret = sdhci_sdio_read_byte(host, 0, SDIO_CCCR_IENX,
                                    &enabled, &flags8);
          if (ret == 0 && flags8 != 0)
            {
              ret = -EIO;
            }
          if (ret == 0)
            {
              ret = sdhci_sdio_write_byte(host, 0, SDIO_CCCR_IENX, 0,
                                          &flags8);
              if (ret == 0 && flags8 != 0)
                {
                  ret = -EIO;
                }
              if (ret == 0)
                {
                  ret = sdhci_sdio_read_byte(host, 0, SDIO_CCCR_IENX,
                                             &enabled, &flags8);
                  if (ret == 0 && (flags8 != 0 || enabled != 0))
                    {
                      ret = -EIO;
                    }
                }
            }
          if (ret != 0)
            {
              host->irq_error = ret < 0 ? ret : -EIO;
            }
        }
      sdhci_write(host, SDHCI_SIGNAL_ENABLE, 0);
      sdhci_write(host, SDHCI_STATUS_ENABLE,
                  sdhci_read(host, SDHCI_STATUS_ENABLE) &
                  ~SDHCI_INT_CARD_INT);
      host->card_irq_signal = 0;
      host->function_irq_enabled = false;
      host->card_irq_pending = false;
      host->irq_enabled = false;
      host->event.unlock(host->event.context, flags);
    }
}

int sdhci_sdio_recover_close(struct sdhci_sdio_host_s *host)
{
  unsigned long flags;
  uint8_t enabled = 0;
  uint8_t flags8 = 0;
  uint32_t status_enable;
  uint32_t signal;
  int ret;

  if (host == NULL || !host->irq_enabled)
    {
      return host == NULL ? -EINVAL : 0;
    }

  flags = host->event.lock(host->event.context);
  ret = sdhci_sdio_read_byte(host, 0, SDIO_CCCR_IENX, &enabled, &flags8);
  if (ret == 0 && flags8 != 0)
    {
      ret = -EIO;
    }
  if (ret == 0 && enabled != 0)
    {
      ret = sdhci_sdio_write_byte(host, 0, SDIO_CCCR_IENX, 0, &flags8);
      if (ret == 0 && flags8 != 0)
        {
          ret = -EIO;
        }
      if (ret == 0)
        {
          ret = sdhci_sdio_read_byte(host, 0, SDIO_CCCR_IENX,
                                    &enabled, &flags8);
          if (ret == 0 && (flags8 != 0 || enabled != 0))
            {
              ret = -EIO;
            }
        }
    }
  if (ret == 0)
    {
      sdhci_write(host, SDHCI_SIGNAL_ENABLE, 0);
      signal = sdhci_read(host, SDHCI_SIGNAL_ENABLE);
      status_enable = sdhci_read(host, SDHCI_STATUS_ENABLE) &
                      ~SDHCI_INT_CARD_INT;
      sdhci_write(host, SDHCI_STATUS_ENABLE, status_enable);
      status_enable = sdhci_read(host, SDHCI_STATUS_ENABLE);
      if ((signal & SDHCI_INT_CARD_INT) != 0 ||
          (status_enable & SDHCI_INT_CARD_INT) != 0)
        {
          ret = -EIO;
        }
    }
  if (ret == 0)
    {
      host->card_irq_signal = 0;
      host->function_irq_enabled = false;
      host->card_irq_pending = false;
      host->irq_enabled = false;
    }
  else if (ret > 0)
    {
      ret = -EIO;
    }
  host->event.unlock(host->event.context, flags);
  return ret;
}

int sdhci_sdio_interrupt(struct sdhci_sdio_host_s *host)
{
  unsigned long flags;
  uint32_t status;
  uint32_t signal;
  uint32_t card;
  uint32_t masked;
  bool notify = false;
  bool function_notify = false;
  int ret = 0;

  if (host == NULL || !host->irq_enabled)
    {
      return 0;
    }

  flags = host->event.lock(host->event.context);
  status = sdhci_read(host, SDHCI_STATUS);
  signal = sdhci_read(host, SDHCI_SIGNAL_ENABLE);
  card = status & signal & SDHCI_INT_CARD_INT;
  status &= signal & ~SDHCI_INT_CARD_INT;
  masked = signal;
  if (status != 0)
    {
      /* Preserve W1C status until the waiting task consumes it. Masking
       * prevents a level interrupt storm and keeps coalesced events intact.
       */

      masked &= SDHCI_INT_CARD_INT;
      host->irq_count++;
      notify = true;
    }

  if (card != 0)
    {
      /* CARD_INT is level generated until the function driver clears its
       * device source. Mask the host signal here so the level cannot storm;
       * function_irq_ack re-arms it only after the caller consumed the
       * device interrupt. */
      masked &= ~SDHCI_INT_CARD_INT;
      host->card_irq_pending = true;
      host->card_irq_count++;
      notify = true;
      function_notify = true;
    }

  if (masked != signal)
    {
      sdhci_write(host, SDHCI_SIGNAL_ENABLE, masked);
    }

  if (notify && !host->irq_notified)
    {
      host->irq_notified = true;
      ret = host->event.notify(host->event.context);
      if (ret < 0)
        {
          host->irq_error = ret;
        }
    }
  if (function_notify && host->event.function_notify != NULL)
    {
      ret = host->event.function_notify(host->event.context);
      if (ret < 0 && host->irq_error == 0)
        {
          host->irq_error = ret;
        }
    }

  host->event.unlock(host->event.context, flags);
  return ret;
}

static int sdhci_sdio_function_irq_state(struct sdhci_sdio_host_s *host,
                                         uint8_t *enabled)
{
  uint8_t flags = 0;
  int ret;

  if (host == NULL || enabled == NULL || !host->irq_enabled ||
      host->ops.read == NULL ||
      host->ops.write == NULL || sdhci_read(host, SDHCI_PRESENT_STATE) &
      SDHCI_PRESENT_INHIBIT)
    {
      return -EINVAL;
    }
  ret = sdhci_sdio_read_byte(host, 0, SDIO_CCCR_IENX, enabled, &flags);
  return ret < 0 ? ret : flags != 0 ? -EIO : 0;
}

int sdhci_sdio_enable_function_irq(struct sdhci_sdio_host_s *host,
                                   unsigned int function)
{
  uint8_t enabled = 0;
  uint8_t desired;
  uint8_t readback = 0;
  uint8_t flags = 0;
  uint32_t signal;
  unsigned long irq_flags;
  int ret;
  int cleanup;

  if (function == 0 || function > 7 ||
      sdhci_sdio_function_irq_state(host, &enabled) != 0)
    {
      return -EINVAL;
    }
  desired = enabled | 1u | (uint8_t)(1u << function);
  ret = sdhci_sdio_write_byte(host, 0, SDIO_CCCR_IENX, desired, &flags);
  if (ret < 0 || flags != 0)
    {
      return ret < 0 ? ret : -EIO;
    }
  ret = sdhci_sdio_read_byte(host, 0, SDIO_CCCR_IENX, &readback, &flags);
  if (ret < 0 || flags != 0 || readback != desired)
    {
      return ret < 0 ? ret : -EIO;
    }

  /* A pending card interrupt can fire as soon as CARD_INT is written to
   * SIGNAL_ENABLE. The handler masks CARD_INT and records card_irq_pending,
   * so the read-back check below must run with the host event lock held;
   * otherwise a valid enable races the handler and looks like a failure.
   */
  irq_flags = host->event.lock(host->event.context);
  signal = sdhci_read(host, SDHCI_SIGNAL_ENABLE);
  if ((signal & SDHCI_INT_CARD_INT) == 0)
    {
      uint32_t status_enable = sdhci_read(host, SDHCI_STATUS_ENABLE);

      sdhci_write(host, SDHCI_STATUS_ENABLE,
                  status_enable | SDHCI_INT_CARD_INT);
      sdhci_write(host, SDHCI_SIGNAL_ENABLE,
                  signal | SDHCI_INT_CARD_INT);
      if ((sdhci_read(host, SDHCI_STATUS_ENABLE) & SDHCI_INT_CARD_INT) == 0 ||
          (sdhci_read(host, SDHCI_SIGNAL_ENABLE) & SDHCI_INT_CARD_INT) == 0)
        {
          cleanup = sdhci_sdio_write_byte(host, 0, SDIO_CCCR_IENX,
                                           enabled, &flags);
          if (cleanup == 0 && flags == 0)
            {
              cleanup = sdhci_sdio_read_byte(host, 0, SDIO_CCCR_IENX,
                                             &readback, &flags);
            }
          host->event.unlock(host->event.context, irq_flags);
          return cleanup == 0 && flags == 0 && readback == enabled ?
                 -EIO : -EUCLEAN;
        }
    }
  host->card_irq_signal = SDHCI_INT_CARD_INT;
  host->function_irq_enabled = true;
  host->event.unlock(host->event.context, irq_flags);
  return 0;
}

int sdhci_sdio_disable_function_irq(struct sdhci_sdio_host_s *host,
                                    unsigned int function)
{
  uint8_t enabled = 0;
  uint8_t desired;
  uint8_t readback = 0;
  uint8_t flags = 0;
  uint32_t signal;
  int ret;

  if (function == 0 || function > 7 ||
      sdhci_sdio_function_irq_state(host, &enabled) != 0)
    {
      return -EINVAL;
    }
  desired = enabled & ~(uint8_t)(1u << function);
  if ((desired & 0xfeu) == 0)
    {
      desired = 0;
    }
  ret = sdhci_sdio_write_byte(host, 0, SDIO_CCCR_IENX, desired, &flags);
  if (ret < 0 || flags != 0)
    {
      return ret < 0 ? ret : -EIO;
    }
  ret = sdhci_sdio_read_byte(host, 0, SDIO_CCCR_IENX, &readback, &flags);
  if (ret < 0 || flags != 0 || readback != desired)
    {
      return ret < 0 ? ret : -EIO;
    }

  signal = sdhci_read(host, SDHCI_SIGNAL_ENABLE);
  if ((desired & 0xfeu) == 0)
    {
      uint32_t status_enable = sdhci_read(host, SDHCI_STATUS_ENABLE);

      sdhci_write(host, SDHCI_STATUS_ENABLE,
                  status_enable & ~SDHCI_INT_CARD_INT);
      signal = sdhci_read(host, SDHCI_SIGNAL_ENABLE);
      sdhci_write(host, SDHCI_SIGNAL_ENABLE,
                  signal & ~SDHCI_INT_CARD_INT);
      if ((sdhci_read(host, SDHCI_STATUS_ENABLE) & SDHCI_INT_CARD_INT) != 0 ||
          (sdhci_read(host, SDHCI_SIGNAL_ENABLE) & SDHCI_INT_CARD_INT) != 0)
        {
          return -EUCLEAN;
        }
      host->card_irq_signal = 0;
      host->function_irq_enabled = false;
    }
  else
    {
      sdhci_write(host, SDHCI_STATUS_ENABLE,
                  sdhci_read(host, SDHCI_STATUS_ENABLE) |
                  SDHCI_INT_CARD_INT);
      sdhci_write(host, SDHCI_SIGNAL_ENABLE,
                  signal | SDHCI_INT_CARD_INT);
      host->card_irq_signal = SDHCI_INT_CARD_INT;
      host->function_irq_enabled = true;
    }
  return 0;
}

int sdhci_sdio_function_irq_pending(struct sdhci_sdio_host_s *host,
                                    uint8_t *pending)
{
  uint8_t flags = 0;
  int ret;

  if (host == NULL || pending == NULL || !host->irq_enabled ||
      host->ops.read == NULL ||
      host->ops.write == NULL || sdhci_read(host, SDHCI_PRESENT_STATE) &
      SDHCI_PRESENT_INHIBIT)
    {
      return -EINVAL;
    }
  ret = sdhci_sdio_read_byte(host, 0, SDIO_CCCR_INTX, pending, &flags);
  return ret < 0 ? ret : flags != 0 ? -EIO : 0;
}

int sdhci_sdio_rearm_function_irq(struct sdhci_sdio_host_s *host)
{
  unsigned long flags;
  uint32_t signal;
  uint32_t enabled;
  uint32_t armed;

  if (host == NULL || !host->irq_enabled || !host->function_irq_enabled ||
      host->ops.read == NULL || host->ops.write == NULL ||
      host->card_irq_signal == 0)
    {
      return -EINVAL;
    }
  flags = host->event.lock(host->event.context);
  if (host->card_irq_pending == false)
    {
      host->event.unlock(host->event.context, flags);
      return 0;
    }

  signal = sdhci_read(host, SDHCI_SIGNAL_ENABLE);
  enabled = sdhci_read(host, SDHCI_STATUS_ENABLE);
  armed = signal | host->card_irq_signal;
  if ((enabled & SDHCI_INT_CARD_INT) != 0)
    {
      sdhci_write(host, SDHCI_SIGNAL_ENABLE, armed);
      if ((sdhci_read(host, SDHCI_SIGNAL_ENABLE) &
           SDHCI_INT_CARD_INT) != 0)
        {
          host->card_irq_pending = false;
          host->irq_notified = false;
        }
      else
        {
          host->event.unlock(host->event.context, flags);
          return -EUCLEAN;
        }
    }
  else
    {
      host->event.unlock(host->event.context, flags);
      return -EUCLEAN;
    }
  host->event.unlock(host->event.context, flags);
  return 0;
}

int sdhci_sdio_function_irq_ack(struct sdhci_sdio_host_s *host)
{
  if (host == NULL || host->card_irq_pending == false)
    {
      return -EINVAL;
    }
  return sdhci_sdio_rearm_function_irq(host);
}

static uint32_t sdhci_card_interrupt_mask(struct sdhci_sdio_host_s *host)
{
  return host->card_irq_pending ? 0 : host->card_irq_signal;
}

static void sdhci_arm_interrupt(struct sdhci_sdio_host_s *host,
                                uint32_t wanted)
{
  uint32_t mask = wanted |
                  (sdhci_read(host, SDHCI_STATUS_ENABLE) & SDHCI_ERROR_MASK) |
                  sdhci_card_interrupt_mask(host);

  sdhci_write(host, SDHCI_SIGNAL_ENABLE, mask);
}

static int sdhci_wait_event(struct sdhci_sdio_host_s *host,
                            uint32_t wanted, unsigned int timeout_us)
{
  uint64_t start = host->event.time_us(host->event.context);
  uint64_t elapsed;
  unsigned long flags;
  uint32_t status;
  int wake = 0;
  int ret;
  bool consumed = false;

  for (;;)
    {
      flags = host->event.lock(host->event.context);
      if (consumed)
        {
          host->irq_notified = false;
        }

      status = sdhci_read(host, SDHCI_STATUS);
      host->last_status = status;
      elapsed = host->event.time_us(host->event.context) - start;
      if (host->irq_error < 0)
        {
          ret = host->irq_error;
        }
      else if ((status & SDHCI_ERROR_MASK) != 0)
        {
          ret = sdhci_status_error(status);
        }
      else if ((status & wanted) != 0)
        {
          sdhci_write(host, SDHCI_STATUS, wanted);
          ret = 0;
        }
      else if (wake < 0)
        {
          ret = wake;
        }
      else if (elapsed >= timeout_us)
        {
          ret = -ETIMEDOUT;
        }
      else
        {
          sdhci_arm_interrupt(host, wanted);
          host->irq_waits++;
          host->event.unlock(host->event.context, flags);
          wake = host->event.wait(host->event.context,
                                  timeout_us - (unsigned int)elapsed);
          consumed = wake == 0;
          continue;
        }

      sdhci_write(host, SDHCI_SIGNAL_ENABLE,
                  sdhci_card_interrupt_mask(host));
      host->event.unlock(host->event.context, flags);
      return ret;
    }
}

int sdhci_sdio_wait_function_irq(struct sdhci_sdio_host_s *host,
                                 unsigned int timeout_us)
{
  uint64_t start;
  uint64_t elapsed;
  unsigned long flags;
  int wake = 0;
  int ret;

  if (host == NULL || !host->irq_enabled || !host->function_irq_enabled ||
      host->card_irq_signal == 0)
    {
      return -EINVAL;
    }
  start = host->event.time_us(host->event.context);
  for (;;)
    {
      flags = host->event.lock(host->event.context);
      if (host->irq_error < 0)
        {
          ret = host->irq_error;
        }
      else if (host->card_irq_pending)
        {
          host->irq_notified = false;
          ret = 0;
        }
      else
        {
          elapsed = host->event.time_us(host->event.context) - start;
          if (elapsed >= timeout_us)
            {
              ret = -ETIMEDOUT;
            }
          else
            {
              sdhci_arm_interrupt(host, 0);
              host->irq_waits++;
              host->event.unlock(host->event.context, flags);
              wake = host->event.wait(host->event.context,
                                      timeout_us - (unsigned int)elapsed);
              if (wake < 0)
                {
                  flags = host->event.lock(host->event.context);
                  sdhci_write(host, SDHCI_SIGNAL_ENABLE,
                              sdhci_card_interrupt_mask(host));
                  host->event.unlock(host->event.context, flags);
                  return wake;
                }
              if (wake == 0)
                {
                  flags = host->event.lock(host->event.context);
                  host->irq_notified = false;
                  host->event.unlock(host->event.context, flags);
                }
              continue;
            }
        }
      sdhci_write(host, SDHCI_SIGNAL_ENABLE,
                  sdhci_card_interrupt_mask(host));
      host->event.unlock(host->event.context, flags);
      return ret;
    }
}

static int sdhci_wait_register(struct sdhci_sdio_host_s *host,
                               unsigned int offset, uint32_t mask,
                               uint32_t expected, unsigned int timeout_us)
{
  unsigned int elapsed;

  for (elapsed = 0; elapsed < timeout_us; elapsed += SDHCI_POLL_US)
    {
      if ((sdhci_read(host, offset) & mask) == expected)
        {
          return 0;
        }

      sdhci_delay(host, SDHCI_POLL_US);
    }

  return -ETIMEDOUT;
}

static int sdhci_wait_interrupt(struct sdhci_sdio_host_s *host,
                                uint32_t wanted, unsigned int timeout_us)
{
  unsigned int elapsed;
  uint32_t status;

  if (host->irq_enabled)
    {
      return sdhci_wait_event(host, wanted, timeout_us);
    }

  for (elapsed = 0; elapsed < timeout_us; elapsed += SDHCI_POLL_US)
    {
      status = sdhci_read(host, SDHCI_STATUS);
      host->last_status = status;
      if ((status & SDHCI_ERROR_MASK) != 0)
        {
          return sdhci_status_error(status);
        }

      if ((status & wanted) != 0)
        {
          sdhci_write(host, SDHCI_STATUS, wanted);
          return 0;
        }

      sdhci_delay(host, SDHCI_POLL_US);
    }

  return -ETIMEDOUT;
}

static int sdhci_wait_present(struct sdhci_sdio_host_s *host,
                              uint32_t mask, unsigned int timeout_us)
{
  unsigned int elapsed;
  uint32_t status;

  if (host->irq_enabled)
    {
      return sdhci_wait_event(host, mask == SDHCI_PRESENT_AVAILABLE ?
                              SDHCI_INT_AVAILABLE : SDHCI_INT_SPACE,
                              timeout_us);
    }

  for (elapsed = 0; elapsed < timeout_us; elapsed += SDHCI_POLL_US)
    {
      status = sdhci_read(host, SDHCI_STATUS);
      host->last_status = status;
      if ((status & SDHCI_ERROR_MASK) != 0)
        {
          return sdhci_status_error(status);
        }

      if ((sdhci_read(host, SDHCI_PRESENT_STATE) & mask) != 0)
        {
          return 0;
        }

      sdhci_delay(host, SDHCI_POLL_US);
    }

  return -ETIMEDOUT;
}

static int sdhci_reset(struct sdhci_sdio_host_s *host, uint32_t reset)
{
  uint32_t control;
  uint32_t mask;

  mask = reset << 24;
  control = sdhci_read(host, SDHCI_CONTROL1) & 0x00ffffffu;
  sdhci_write(host, SDHCI_CONTROL1, control | mask);
  return sdhci_wait_register(host, SDHCI_CONTROL1, mask, 0,
                             SDHCI_IO_TIMEOUT_US);
}

static int sdhci_recover_data(struct sdhci_sdio_host_s *host, int error)
{
  int ret;

  ret = sdhci_reset(host, SDHCI_RESET_CMD | SDHCI_RESET_DATA);
  if (ret < 0)
    {
      host->last_data_stage = SDHCI_SDIO_STAGE_RECOVER;
      return -EUCLEAN;
    }

  sdhci_write(host, SDHCI_STATUS, 0xffffffffu);
  return error;
}

static int sdhci_set_clock(struct sdhci_sdio_host_s *host,
                           uint32_t target_hz)
{
  uint32_t divisor;
  uint32_t encoded;
  uint32_t clock;
  int ret;

  if (target_hz == 0 || host->base_clock_hz < target_hz)
    {
      return -EINVAL;
    }

  divisor = (host->base_clock_hz + target_hz - 1u) / target_hz;
  divisor = (divisor + 1u) & ~1u;
  if (divisor > 2046u || divisor == 0 ||
      host->base_clock_hz / divisor < target_hz / 2u)
    {
      return -ENOTSUP;
    }

  encoded = divisor / 2u;
  clock = ((encoded & 0xffu) << 8) | ((encoded & 0x300u) >> 2);
  clock |= 1u | (0x0eu << 16);
  sdhci_write(host, SDHCI_CONTROL1, clock);
  ret = sdhci_wait_register(host, SDHCI_CONTROL1, 2u, 2u,
                            SDHCI_IO_TIMEOUT_US);
  if (ret < 0)
    {
      return ret;
    }

  sdhci_write(host, SDHCI_CONTROL1, clock | 4u);
  sdhci_delay(host, 1000);
  return 0;
}

static int sdhci_host_initialize(struct sdhci_sdio_host_s *host,
                                 const struct sdhci_sdio_config_s *config)
{
  uint32_t base_hz;
  int ret;

  host->version = sdhci_read(host, SDHCI_VERSION);
  host->capabilities = config != NULL && config->capabilities != 0 ?
                       config->capabilities :
                       sdhci_read(host, SDHCI_CAPABILITIES);
  base_hz = config != NULL && config->base_clock_hz != 0 ?
            config->base_clock_hz :
            ((host->capabilities >> 8) & 0xffu) * 1000000u;
  host->base_clock_hz = base_hz;
  if (((host->version >> 16) & 0xffu) < 2u ||
      (host->capabilities & (1u << 24)) == 0 ||
      base_hz < SDHCI_INIT_CLOCK_HZ)
    {
      return -ENOTSUP;
    }

  ret = sdhci_reset(host, SDHCI_RESET_ALL);
  if (ret < 0)
    {
      return ret;
    }

  sdhci_write(host, SDHCI_SIGNAL_ENABLE, 0);
  sdhci_write(host, SDHCI_STATUS_ENABLE, 0x07ff0033u);
  sdhci_write(host, SDHCI_STATUS, 0xffffffffu);
  sdhci_write(host, SDHCI_CONTROL0, 0x00000f00u);
  sdhci_delay(host, 10000);
  return sdhci_set_clock(host, SDHCI_INIT_CLOCK_HZ);
}

static int sdhci_send_command_mode(struct sdhci_sdio_host_s *host,
                                   unsigned int command, uint32_t argument,
                                   uint32_t flags, uint32_t mode,
                                   uint32_t *response)
{
  uint32_t encoded;
  unsigned int i;
  int ret;

  ret = sdhci_wait_register(host, SDHCI_PRESENT_STATE,
                            SDHCI_PRESENT_INHIBIT, 0,
                            SDHCI_IO_TIMEOUT_US);
  if (ret < 0)
    {
      return ret;
    }

  if (host->irq_enabled && host->irq_error < 0)
    {
      return host->irq_error;
    }

  sdhci_write(host, SDHCI_STATUS, 0xffffffffu);
  sdhci_write(host, SDHCI_ARGUMENT, argument);
  if (host->irq_enabled)
    {
      unsigned long irq_flags = host->event.lock(host->event.context);

      sdhci_arm_interrupt(host, SDHCI_INT_COMMAND);
      host->event.unlock(host->event.context, irq_flags);
    }

  encoded = (((command << 8) | flags) << 16) | (mode & 0xffffu);
  sdhci_write(host, SDHCI_COMMAND, encoded);
  ret = sdhci_wait_interrupt(host, SDHCI_INT_COMMAND,
                             SDHCI_IO_TIMEOUT_US);
  if (ret < 0)
    {
      return ret;
    }

  if (response != NULL)
    {
      for (i = 0; i < 4; i++)
        {
          response[i] = sdhci_read(host, SDHCI_RESPONSE + i * 4u);
        }

      host->last_response = response[0];
    }

  return 0;
}

static int sdhci_send_command(struct sdhci_sdio_host_s *host,
                              unsigned int command, uint32_t argument,
                              uint32_t flags, uint32_t *response)
{
  int ret;

  ret = sdhci_send_command_mode(host, command, argument, flags, 0,
                                response);
  if (ret < 0)
    {
      return ret;
    }

  if ((flags & 3u) == 3u)
    {
      return sdhci_wait_interrupt(host, SDHCI_INT_TRANSFER,
                                  SDHCI_IO_TIMEOUT_US);
    }

  return 0;
}

static unsigned int sdhci_max_block_size(struct sdhci_sdio_host_s *host)
{
  return 512u << ((host->capabilities >> 16) & 3u);
}

static int sdhci_read_pio(struct sdhci_sdio_host_s *host, uint8_t *buffer,
                          unsigned int block_size, unsigned int blocks)
{
  unsigned int block;
  unsigned int offset;
  int ret;

  for (block = 0; block < blocks; block++)
    {
      ret = sdhci_wait_present(host, SDHCI_PRESENT_AVAILABLE,
                               SDHCI_IO_TIMEOUT_US);
      if (ret < 0)
        {
          return ret;
        }

      for (offset = 0; offset < block_size; offset += 4u)
        {
          uint32_t word = sdhci_read(host, SDHCI_BUFFER);
          unsigned int chunk = block_size - offset;
          unsigned int i;

          if (chunk > 4u)
            {
              chunk = 4u;
            }

          for (i = 0; i < chunk; i++)
            {
              buffer[offset + i] = (uint8_t)(word >> (i * 8u));
            }
        }

      buffer += block_size;
    }

  return 0;
}

static int sdhci_write_pio(struct sdhci_sdio_host_s *host,
                           const uint8_t *buffer, unsigned int block_size,
                           unsigned int blocks)
{
  unsigned int block;
  unsigned int offset;
  int ret;

  for (block = 0; block < blocks; block++)
    {
      ret = sdhci_wait_present(host, SDHCI_PRESENT_SPACE,
                               SDHCI_IO_TIMEOUT_US);
      if (ret < 0)
        {
          return ret;
        }

      for (offset = 0; offset < block_size; offset += 4u)
        {
          uint32_t word = 0;
          unsigned int chunk = block_size - offset;
          unsigned int i;

          if (chunk > 4u)
            {
              chunk = 4u;
            }

          for (i = 0; i < chunk; i++)
            {
              word |= (uint32_t)buffer[offset + i] << (i * 8u);
            }

          sdhci_write(host, SDHCI_BUFFER, word);
        }

      buffer += block_size;
    }

  return 0;
}

static int sdhci_sdio_extended(struct sdhci_sdio_host_s *host, bool write,
                               unsigned int function, uint32_t address,
                               void *buffer, size_t length,
                               size_t block_size, bool increment_address,
                               uint8_t *flags)
{
  uint32_t response[4];
  uint32_t max_block;
  uint32_t blocks;
  uint32_t blk_size;
  size_t block_count;
  uint32_t argument;
  uint32_t mode = SDHCI_TRNS_COUNT;
  uint32_t r5;
  int ret;

  if (host == NULL || buffer == NULL || function > 7u ||
      (address & ~0x1ffffu) != 0 || length == 0)
    {
      return -EINVAL;
    }

  host->last_data_stage = SDHCI_SDIO_STAGE_IDLE;

  max_block = sdhci_max_block_size(host);
  if (block_size == 0)
    {
      if (length > SDHCI_MAX_BYTE_COUNT || length > max_block)
        {
          return -EINVAL;
        }

      blk_size = (uint32_t)length;
      blocks = 1;
      argument = blk_size == SDHCI_MAX_BYTE_COUNT ? 0 : blk_size;
    }
  else
    {
      if (block_size > max_block)
        {
          return -ENOTSUP;
        }

      if ((length % block_size) != 0)
        {
          return -EINVAL;
        }

      block_count = length / block_size;
      if (block_count == 0 || block_count > SDHCI_MAX_BLOCK_COUNT)
        {
          return -EINVAL;
        }

      blocks = (uint32_t)block_count;
      blk_size = (uint32_t)block_size;
      argument = (1u << 27) | blocks;
    }

  argument |= (function << 28) | (address << 9);
  if (increment_address)
    {
      argument |= 1u << 26;
    }

  if (write)
    {
      argument |= 1u << 31;
    }
  else
    {
      mode |= SDHCI_TRNS_READ;
    }

  if (blocks > 1u)
    {
      mode |= SDHCI_TRNS_MULTI;
    }

  sdhci_write(host, SDHCI_BLOCK, (blocks << 16) | blk_size);
  host->last_data_stage = SDHCI_SDIO_STAGE_COMMAND;
  ret = sdhci_send_command_mode(host, 53, argument,
                                SDHCI_RESP_SHORT | SDHCI_CMD_DATA,
                                mode, response);
  if (ret < 0)
    {
      return sdhci_recover_data(host, ret);
    }

  r5 = response[0];
  if (r5 == UINT32_MAX)
    {
      return sdhci_recover_data(host, -EIO);
    }

  if ((r5 & SDHCI_R5_ERROR_MASK) != 0)
    {
      int error;

      if (flags != NULL)
        {
          *flags = (uint8_t)((r5 & SDHCI_R5_ERROR_MASK) >> 8);
        }

      if ((r5 & SDHCI_R5_FUNCTION) != 0)
        {
          error = -EINVAL;
        }
      else if ((r5 & SDHCI_R5_RANGE) != 0)
        {
          error = -ERANGE;
        }
      else
        {
          error = -EIO;
        }

      return sdhci_recover_data(host, error);
    }

  host->last_data_stage = SDHCI_SDIO_STAGE_DATA;
  if (write)
    {
      ret = sdhci_write_pio(host, buffer, blk_size, blocks);
    }
  else
    {
      ret = sdhci_read_pio(host, buffer, blk_size, blocks);
    }

  if (ret < 0)
    {
      return sdhci_recover_data(host, ret);
    }

  host->last_data_stage = SDHCI_SDIO_STAGE_COMPLETE;
  ret = sdhci_wait_interrupt(host, SDHCI_INT_TRANSFER,
                             SDHCI_IO_TIMEOUT_US);
  if (ret < 0)
    {
      return sdhci_recover_data(host, ret);
    }

  r5 = response[0];
  if (flags != NULL)
    {
      *flags = (uint8_t)((r5 & SDHCI_R5_ERROR_MASK) >> 8);
    }

  if ((r5 & SDHCI_R5_FUNCTION) != 0)
    {
      return -EINVAL;
    }

  if ((r5 & SDHCI_R5_RANGE) != 0)
    {
      return -ERANGE;
    }

  if ((r5 & SDHCI_R5_ERROR_MASK) != 0)
    {
      return -EIO;
    }

  host->last_data_stage = SDHCI_SDIO_STAGE_DONE;
  return 0;
}

int sdhci_sdio_read_byte(struct sdhci_sdio_host_s *host,
                         unsigned int function, uint32_t address,
                         uint8_t *value, uint8_t *flags)
{
  uint32_t response[4];
  uint32_t argument;
  int ret;

  if (host == NULL || value == NULL || function > 7u ||
      (address & ~0x1ffffu) != 0)
    {
      return -EINVAL;
    }

  argument = (function << 28) | (address << 9);
  ret = sdhci_send_command(host, 52, argument, SDHCI_RESP_SHORT,
                           response);
  if (ret < 0)
    {
      return ret;
    }

  if (response[0] == UINT32_MAX)
    {
      return -EIO;
    }

  *value = (uint8_t)(response[0] & SDHCI_R5_DATA_MASK);
  if (flags != NULL)
    {
      *flags = (uint8_t)((response[0] & SDHCI_R5_ERROR_MASK) >> 8);
    }

  return 0;
}

int sdhci_sdio_write_byte(struct sdhci_sdio_host_s *host,
                          unsigned int function, uint32_t address,
                          uint8_t value, uint8_t *flags)
{
  uint32_t response[4];
  uint32_t argument;
  int ret;

  if (host == NULL || function > 7u || (address & ~0x1ffffu) != 0)
    {
      return -EINVAL;
    }

  argument = (1u << 31) | (function << 28) | (address << 9) | value;
  ret = sdhci_send_command(host, 52, argument, SDHCI_RESP_SHORT,
                           response);
  if (ret < 0)
    {
      return ret;
    }

  if (response[0] == UINT32_MAX)
    {
      return -EIO;
    }

  if (flags != NULL)
    {
      *flags = (uint8_t)((response[0] & SDHCI_R5_ERROR_MASK) >> 8);
    }

  return 0;
}

int sdhci_sdio_read_extended(struct sdhci_sdio_host_s *host,
                             unsigned int function, uint32_t address,
                             void *buffer, size_t length, size_t block_size,
                             bool increment_address, uint8_t *flags)
{
  return sdhci_sdio_extended(host, false, function, address, buffer, length,
                             block_size, increment_address, flags);
}

int sdhci_sdio_set_bus_width(struct sdhci_sdio_host_s *host,
                              unsigned int width)
{
  uint32_t control;
  uint32_t requested;
  uint8_t interface;
  uint8_t capabilities;
  uint8_t readback = 0;
  uint8_t flags = 0;
  uint8_t desired;
  int original;
  int ret;

  if (host == NULL || host->ops.read == NULL || host->ops.write == NULL ||
      host->ops.delay_us == NULL || (width != 1u && width != 4u))
    {
      return -EINVAL;
    }

  ret = sdhci_sdio_read_byte(host, 0, 7u, &interface, &flags);
  if (ret < 0 || flags != 0)
    {
      return ret < 0 ? ret : -EIO;
    }

  control = sdhci_read(host, SDHCI_CONTROL0);
  if ((interface & 3u) != ((control & 2u) != 0 ? 2u : 0u))
    {
      return -EUCLEAN;
    }

  if (width == 4u)
    {
      ret = sdhci_sdio_read_byte(host, 0, 8u, &capabilities, &flags);
      if (ret < 0 || flags != 0)
        {
          return ret < 0 ? ret : -EIO;
        }

      if ((capabilities & 0x40u) != 0 && (capabilities & 0x80u) == 0)
        {
          return -ENOTSUP;
        }
    }

  desired = (interface & (uint8_t)~3u) | (width == 4u ? 2u : 0u);
  requested = (control & ~2u) | (width == 4u ? 2u : 0u);
  if (desired == interface)
    {
      return 0;
    }

  ret = sdhci_sdio_write_byte(host, 0, 7u, desired, &flags);
  if (ret == 0 && flags == 0)
    {
      sdhci_write(host, SDHCI_CONTROL0, requested);
      ret = sdhci_sdio_read_byte(host, 0, 7u, &readback, &flags);
      if (ret == 0 && flags == 0 && readback == desired &&
          sdhci_read(host, SDHCI_CONTROL0) == requested)
        {
          return 0;
        }
    }

  original = ret < 0 ? ret : -EIO;
  sdhci_write(host, SDHCI_CONTROL0, control);
  ret = sdhci_sdio_write_byte(host, 0, 7u, interface, &flags);
  if (ret < 0 || flags != 0)
    {
      return -EUCLEAN;
    }

  ret = sdhci_sdio_read_byte(host, 0, 7u, &readback, &flags);
  if (ret < 0 || flags != 0 || readback != interface ||
      sdhci_read(host, SDHCI_CONTROL0) != control)
    {
      return -EUCLEAN;
    }

  return original;
}

int sdhci_sdio_write_extended(struct sdhci_sdio_host_s *host,
                              unsigned int function, uint32_t address,
                              const void *buffer, size_t length,
                              size_t block_size, bool increment_address,
                              uint8_t *flags)
{
  return sdhci_sdio_extended(host, true, function, address,
                             (void *)(uintptr_t)buffer, length, block_size,
                             increment_address, flags);
}

int sdhci_sdio_initialize(struct sdhci_sdio_host_s *host,
                          const struct sdhci_sdio_ops_s *ops,
                          const struct sdhci_sdio_config_s *config,
                          struct sdhci_sdio_info_s *info)
{
  uint32_t response[4];
  uint8_t flags;
  unsigned int attempt;
  unsigned int i;
  int ret;

  if (host == NULL || ops == NULL || info == NULL ||
      ops->read == NULL || ops->write == NULL || ops->delay_us == NULL)
    {
      return -EINVAL;
    }

  memset(host, 0, sizeof(*host));
  memset(info, 0, sizeof(*info));
  host->ops = *ops;
  info->stage = 1;
  ret = sdhci_host_initialize(host, config);
  if (ret < 0)
    {
      return ret;
    }

  info->stage = 2;
  ret = sdhci_send_command(host, 0, 0, SDHCI_RESP_NONE, NULL);
  if (ret < 0)
    {
      return ret;
    }

  info->stage = 3;
  ret = sdhci_send_command(host, 5, 0, SDHCI_RESP_OCR, response);
  if (ret < 0)
    {
      return ret;
    }

  if ((response[0] & SDIO_OCR_3V3_MASK) == 0)
    {
      return -ENOTSUP;
    }

  for (attempt = 0; attempt < 100u; attempt++)
    {
      ret = sdhci_send_command(host, 5,
                               response[0] & SDIO_OCR_VOLTAGE_MASK,
                               SDHCI_RESP_OCR, response);
      if (ret < 0)
        {
          return ret == -ETIMEDOUT && attempt != 0 ? -ENODEV : ret;
        }

      info->ocr = response[0];
      if ((info->ocr & (1u << 31)) != 0)
        {
          break;
        }

      sdhci_delay(host, 10000);
    }

  if (attempt == 100u)
    {
      return -ETIMEDOUT;
    }

  info->function_count = (info->ocr >> 28) & 7u;
  info->stage = 4;
  ret = sdhci_send_command(host, 3, 0, SDHCI_RESP_SHORT, response);
  if (ret < 0)
    {
      return ret;
    }

  info->rca = response[0] & 0xffff0000u;
  if (info->rca == 0)
    {
      return -EIO;
    }

  info->stage = 5;
  ret = sdhci_send_command(host, 7, info->rca, SDHCI_RESP_BUSY, NULL);
  if (ret < 0)
    {
      return ret;
    }

  info->stage = 6;
  for (i = 0; i < sizeof(info->cccr); i++)
    {
      uint8_t value;

      ret = sdhci_sdio_read_byte(host, 0, i, &value, &flags);
      if (ret < 0)
        {
          return ret;
        }

      if (flags != 0)
        {
          return -EIO;
        }

      info->cccr[i] = value;
    }

  info->cis_pointer = (uint32_t)info->cccr[9] |
                      ((uint32_t)info->cccr[10] << 8) |
                      ((uint32_t)info->cccr[11] << 16);
  info->stage = 7;
  if (info->cis_pointer != 0)
    {
      for (i = 0; i < sizeof(info->cis); i++)
        {
          ret = sdhci_sdio_read_byte(host, 0,
                                     info->cis_pointer + i,
                                     &info->cis[i], &flags);
          if (ret < 0)
            {
              return ret;
            }

          if (flags != 0)
            {
              return -EIO;
            }
        }
    }

  info->stage = 8;
  if (info->function_count > 0)
    {
      for (i = 0; i < sizeof(info->fbr); i++)
        {
          ret = sdhci_sdio_read_byte(host, 0, 0x100u + i,
                                     &info->fbr[i], &flags);
          if (ret < 0)
            {
              return ret;
            }

          if (flags != 0)
            {
              return -EIO;
            }
        }
    }

  return 0;
}
