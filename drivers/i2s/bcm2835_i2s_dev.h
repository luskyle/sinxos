/****************************************************************************
 * drivers/i2s/bcm2835_i2s_dev.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/libs/mutex.h"
#include "bcm2835_i2s.h"

#define BCM2835_I2S_DEV_PATH_MAX 32u
#define BCM2835_I2S_DEV_MAX_XFER 4096u
#define BCM2835_I2SIOC_SET_FORMAT 0x1430
#define BCM2835_I2SIOC_GET_FORMAT 0x1431
#define BCM2835_I2SIOC_RESTORE    0x1432
#define BCM2835_I2SIOC_STATUS     0x1433

struct bcm2835_i2s_dev_format_s
{
  uint32_t sample_rate_hz;
  uint32_t timeout_us;
  uint8_t data_bits;
  uint8_t direction;
  uint8_t reserved[2]; /* Must be zero. */
};

struct bcm2835_i2s_dev_status_s
{
  uint32_t sample_rate_hz;
  uint32_t timeout_us;
  uint8_t data_bits;
  uint8_t direction;
  uint8_t configured;
  uint8_t fault;
  uint8_t opens;
  uint8_t reserved[3];
};

struct bcm2835_i2s_dev_ops_s
{
  int (*configure)(void *context, const struct bcm2835_i2s_config_s *config);
  int (*write)(void *context, const uint32_t *words, size_t count,
               unsigned int timeout_us);
  int (*read)(void *context, uint32_t *words, size_t count,
              unsigned int timeout_us);
  /* Healthy stream stop/restore, leaving the underlying transport open.
   * recover is only called after a fault to repair/restore as required by
   * the owner and must either return a usable restored transport or fail.
   */
  int (*restore)(void *context);
  int (*recover)(void *context);
  void *context;
};

struct bcm2835_i2s_dev_s
{
  struct bcm2835_i2s_dev_s *identity;
  struct bcm2835_i2s_dev_ops_s ops;
  mutex_t lock;
  char path[BCM2835_I2S_DEV_PATH_MAX];
  struct bcm2835_i2s_dev_format_s format;
  unsigned int opens;
  bool registered;
  bool configured;
  bool fault;
};

int bcm2835_i2s_dev_register(struct bcm2835_i2s_dev_s *dev,
                             const char *path,
                             const struct bcm2835_i2s_dev_ops_s *ops);
int bcm2835_i2s_dev_unregister(struct bcm2835_i2s_dev_s *dev);

/* 0666 exclusive stream device. SET_FORMAT requires a complete format and
 * timeout 1..1000000us; it stops a previous valid stream before reconfiguring.
 * Raw reads/writes are exact multiples of one 32-bit FIFO word up to 4096 bytes
 * and must match configured direction. Any hardware error latches FAULT and
 * rejects further data/reconfiguration until RESTORE/recover or close retry
 * succeeds. RX failure clears the whole caller range; TX never replays data.
 * seek is ESPIPE; ALSA, mixing, DMA, async buffers and mmap are not exposed.
 */
