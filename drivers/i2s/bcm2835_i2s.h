/****************************************************************************
 * drivers/i2s/bcm2835_i2s.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

enum bcm2835_i2s_direction_e
{
  BCM2835_I2S_TX = 1,
  BCM2835_I2S_RX = 2
};

struct bcm2835_i2s_ops_s
{
  int (*read)(void *context, unsigned int offset, uint32_t *value);
  int (*write)(void *context, unsigned int offset, uint32_t value);
  void (*barrier)(void *context);
  uint64_t (*now_us)(void *context);
  void (*relax)(void *context);
  void *context;
};

struct bcm2835_i2s_config_s
{
  uint32_t sample_rate_hz; /* 8000..384000. */
  uint8_t data_bits;       /* 16, 24 or 32; two channels, I2S format. */
  enum bcm2835_i2s_direction_e direction;
};

struct bcm2835_i2s_s
{
  struct bcm2835_i2s_s *identity;
  struct bcm2835_i2s_ops_s ops;
  struct bcm2835_i2s_config_s config;
  uint32_t original_cs;
  uint32_t original_mode;
  uint32_t original_rxc;
  uint32_t original_txc;
  uint32_t original_dreq;
  uint32_t original_inten;
  uint32_t original_gray;
  uint32_t applied_mode;
  uint32_t applied_rxc;
  uint32_t applied_txc;
  uint32_t applied_dreq;
  uint32_t applied_cs;
  uint32_t bit_clock_hz;
  bool ready;
  bool active;
  bool programmed;
  bool controls_verified;
  bool applied_cs_valid;
  bool fault;
};

/* Pure BCLK = sample_rate * 2 slots * data_bits. The platform MUST supply this
 * exact continuous PCM clock before apply and throughout the active session;
 * the core never calls a firmware clock provider or assumes an instantaneous
 * rate snapshot is a lease.
 */
int bcm2835_i2s_bit_clock(const struct bcm2835_i2s_config_s *config,
                          uint32_t *bit_clock_hz);

/* initialize only reads all eight registers. The original CS_A must be
 * completely disabled (EN/TX/RX/DMA/error clear) and INTEN_A must be zero;
 * STBY polarity and module reset state are preserved for restore. apply
 * rechecks the complete snapshot, programs master-mode I2S for one direction,
 * clears the selected FIFO, and enables it. The PCM clock must be running.
 * There is no slave, TDM, frame-packed 32-bit slot, DMA or IRQ mode yet.
 */
int bcm2835_i2s_initialize(struct bcm2835_i2s_s *device,
                           const struct bcm2835_i2s_ops_s *ops);
int bcm2835_i2s_apply(struct bcm2835_i2s_s *device,
                      const struct bcm2835_i2s_config_s *config);
/* TX writes exactly count FIFO words and waits for TXE; RX reads exactly count
 * words after RXD. timeout_us is 1..1000000, absolute, and operation bounded.
 * Faults attempt to stop the selected direction, latch FAULT and require
 * explicit recover before another apply or restore. No word is imagined
 * completed on timeout.
 */
int bcm2835_i2s_write(struct bcm2835_i2s_s *device, const uint32_t *words,
                      size_t count, unsigned int timeout_us);
int bcm2835_i2s_read(struct bcm2835_i2s_s *device, uint32_t *words,
                     size_t count, unsigned int timeout_us);
/* stop disables the active direction and verifies it is off without restoring
 * other registers; recover does the same without first requiring !fault.
 * restore requires a healthy stopped device, restores all writable registers
 * and verifies the complete snapshot; FIFO contents are intentionally lost.
 */
int bcm2835_i2s_stop(struct bcm2835_i2s_s *device);
int bcm2835_i2s_recover(struct bcm2835_i2s_s *device);
int bcm2835_i2s_restore(struct bcm2835_i2s_s *device);
int bcm2835_i2s_uninitialize(struct bcm2835_i2s_s *device);
