/****************************************************************************
 * drivers/mmc/sdhci_sdio.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Polled SDHCI SDIO identification and CMD52 byte access. Register layout
 * cross-checked against Linux v6.12 drivers/mmc/host/sdhci.c and
 * sdhci-iproc.c (GPL-2.0+). This is an independent Apache-2.0 implementation.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/string.h"

#include "sdhci_sdio.h"

#define SDHCI_BLOCK             0x04u
#define SDHCI_ARGUMENT          0x08u
#define SDHCI_COMMAND           0x0cu
#define SDHCI_RESPONSE          0x10u
#define SDHCI_DATA              0x20u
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
#define SDHCI_INT_ERROR         (1u << 15)
#define SDHCI_INT_CMD_TIMEOUT   (1u << 16)
#define SDHCI_INT_DATA_TIMEOUT  (1u << 20)
#define SDHCI_STATUS_ERRORS     0xffff8000u
#define SDHCI_ERROR_MASK        (SDHCI_INT_ERROR | 0xffff0000u)
#define SDHCI_PRESENT_INHIBIT   3u

#define SDHCI_RESP_NONE         0x00u
#define SDHCI_RESP_LONG         0x09u
#define SDHCI_RESP_SHORT        0x1au
#define SDHCI_RESP_BUSY         0x1bu
#define SDHCI_RESP_OCR          0x02u

#define SDHCI_POLL_US           10u
#define SDHCI_IO_TIMEOUT_US     1000000u
#define SDHCI_INIT_CLOCK_HZ     400000u
#define SDHCI_R5_ERROR_MASK     0x0000cb00u
#define SDHCI_R5_DATA_MASK      0x000000ffu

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

  for (elapsed = 0; elapsed < timeout_us; elapsed += SDHCI_POLL_US)
    {
      status = sdhci_read(host, SDHCI_STATUS);
      host->last_status = status;
      if ((status & SDHCI_ERROR_MASK) != 0)
        {
          return (status & (SDHCI_INT_CMD_TIMEOUT |
                            SDHCI_INT_DATA_TIMEOUT)) != 0 ?
                 -ETIMEDOUT : -EIO;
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

  sdhci_write(host, SDHCI_CONTROL1,
              sdhci_read(host, SDHCI_CONTROL1) | (1u << 24));
  ret = sdhci_wait_register(host, SDHCI_CONTROL1, 1u << 24, 0,
                            SDHCI_IO_TIMEOUT_US);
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

static int sdhci_send_command(struct sdhci_sdio_host_s *host,
                              unsigned int command, uint32_t argument,
                              uint32_t flags, uint32_t *response)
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

  sdhci_write(host, SDHCI_STATUS, 0xffffffffu);
  sdhci_write(host, SDHCI_ARGUMENT, argument);
  encoded = ((command << 8) | flags) << 16;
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

  if ((flags & 3u) == 3u)
    {
      return sdhci_wait_interrupt(host, SDHCI_INT_TRANSFER,
                                  SDHCI_IO_TIMEOUT_US);
    }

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
  for (attempt = 0; attempt < 100u; attempt++)
    {
      ret = sdhci_send_command(host, 5, 0, SDHCI_RESP_OCR, response);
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
