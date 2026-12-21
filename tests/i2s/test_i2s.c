/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sinxos/arch/irq.h"
#include "drivers/i2s/bcm2835_i2s.h"

enum { CS_A, FIFO_A, MODE_A, RXC_A, TXC_A, DREQ_A, INTEN_A, INTSTC_A, GRAY };
#define CS_SYNC (1u << 24)
#define CS_TXE (1u << 21)
#define CS_RXD (1u << 20)
#define CS_RXERR (1u << 16)
#define CS_TXERR (1u << 15)
#define CS_DMAEN (1u << 9)
#define CS_RXCLR (1u << 4)
#define CS_TXCLR (1u << 3)
#define CS_TXON (1u << 2)
#define CS_RXON (1u << 1)
#define CS_EN 1u
#define CS_CONTROL_MASK (0x020003ffu)

static uint32_t regs[9], original[9];
static uint32_t fifo[64];
static unsigned int fifo_count, reads, writes;
static bool txe, rxd, txerr, rxerr, frozen, interrupt, sync_stuck;
static bool drop_enable;
static unsigned int sync_delay, desired_sync, tx_wait_reads, rx_wait_reads;
static int fail_read, fail_write, fail_at;
static uint64_t now_us;

bool up_interrupt_context(void)
{
  return interrupt;
}

static int model_read(void *context, unsigned int offset, uint32_t *value)
{
  (void)context;
  reads++;
  if (offset == (unsigned int)fail_read ||
      (fail_at && reads == (unsigned int)fail_at))
    {
      return -EIO;
    }
  assert(offset <= GRAY * 4);
  *value = regs[offset / 4];
  if (offset == CS_A * 4)
    {
      if (txe && tx_wait_reads == 0)
        {
          *value |= CS_TXE;
        }
      else if (tx_wait_reads)
        {
          tx_wait_reads--;
        }
      if (rxd && rx_wait_reads == 0)
        {
          *value |= CS_RXD;
        }
      else if (rx_wait_reads)
        {
          rx_wait_reads--;
        }
      if (txerr)
        {
          *value |= CS_TXERR;
        }
      if (rxerr)
        {
          *value |= CS_RXERR;
        }
      if (sync_delay && !sync_stuck)
        {
          sync_delay--;
          if (sync_delay == 0)
            {
              *value = (regs[CS_A] & ~CS_SYNC) | desired_sync;
              regs[CS_A] = *value;
            }
        }
    }
  else if (offset == FIFO_A * 4)
    {
      assert(rxd && fifo_count);
      *value = fifo[0];
      memmove(fifo, fifo + 1, --fifo_count * sizeof(fifo[0]));
      rxd = fifo_count != 0;
    }
  return 0;
}

static int model_write(void *context, unsigned int offset, uint32_t value)
{
  (void)context;
  writes++;
  if (offset == (unsigned int)fail_write)
    {
      return -EIO;
    }
  assert(offset <= GRAY * 4);
  if (offset == FIFO_A * 4)
    {
      assert((regs[CS_A] & CS_TXON) && fifo_count < 64);
      fifo[fifo_count++] = value;
    }
  else if (offset == CS_A * 4)
    {
      uint32_t control = value & CS_CONTROL_MASK;
      if (drop_enable)
        {
          control &= ~(CS_TXON | CS_RXON);
        }
      uint32_t sync = regs[CS_A] & CS_SYNC;
      if ((control & (CS_TXCLR | (CS_RXCLR << 0))) &&
          (value & CS_SYNC) != sync)
        {
          desired_sync = value & CS_SYNC;
          sync_delay = 2;
        }
      regs[CS_A] = control | sync;
    }
  else
    {
      regs[offset / 4] = value;
    }
  return 0;
}

static void model_barrier(void *context)
{
  (void)context;
}

static uint64_t model_now(void *context)
{
  (void)context;
  return now_us;
}

static void model_relax(void *context)
{
  (void)context;
  if (!frozen)
    {
      now_us++;
    }
}

static struct bcm2835_i2s_ops_s ops =
{
  model_read, model_write, model_barrier, model_now, model_relax, NULL
};

static void reset(void)
{
  memset(regs, 0, sizeof(regs));
  regs[CS_A] = (1u << 25); /* STBY set; module disabled. */
  memcpy(original, regs, sizeof(regs));
  memset(fifo, 0, sizeof(fifo));
  fifo_count = reads = writes = 0;
  txe = rxd = txerr = rxerr = frozen = interrupt = sync_stuck = false;
  drop_enable = false;
  sync_delay = desired_sync = tx_wait_reads = rx_wait_reads = 0;
  fail_read = fail_write = fail_at = -1;
  now_us = 0;
}

static void initialized(struct bcm2835_i2s_s *dev)
{
  memset(dev, 0, sizeof(*dev));
  assert(bcm2835_i2s_initialize(dev, &ops) == 0 && dev->ready);
}

static void assert_restored(void)
{
  assert((regs[CS_A] & CS_CONTROL_MASK) ==
         (original[CS_A] & CS_CONTROL_MASK));
  for (unsigned int i = MODE_A; i <= GRAY; i++)
    {
      assert(regs[i] == original[i]);
    }
}

static void configure_and_stop(uint8_t bits, uint32_t rate,
                               enum bcm2835_i2s_direction_e direction)
{
  struct bcm2835_i2s_s dev;
  struct bcm2835_i2s_config_s config = {rate, bits, direction};
  uint32_t bclk;

  reset();
  initialized(&dev);
  assert(bcm2835_i2s_bit_clock(&config, &bclk) == 0);
  assert(bcm2835_i2s_apply(&dev, &config) == 0);
  assert(dev.active && dev.programmed && dev.bit_clock_hz == bclk);
  assert(regs[MODE_A] & (1u << 20)); /* I2S frame start falling edge. */
  assert(regs[RXC_A] == regs[TXC_A]);
  if (direction == BCM2835_I2S_TX)
    {
      assert((regs[CS_A] & CS_TXON) && !(regs[CS_A] & CS_RXON));
      assert(bcm2835_i2s_read(&dev, &bclk, 1, 100) == -EINVAL);
    }
  else
    {
      assert((regs[CS_A] & CS_RXON) && !(regs[CS_A] & CS_TXON));
      assert(bcm2835_i2s_write(&dev, &bclk, 1, 100) == -EINVAL);
    }
  assert(bcm2835_i2s_stop(&dev) == 0 && !dev.active && dev.programmed);
  assert(bcm2835_i2s_uninitialize(&dev) == -EBUSY);
  assert(bcm2835_i2s_restore(&dev) == 0 && !dev.programmed);
  assert_restored();
  assert(bcm2835_i2s_uninitialize(&dev) == 0);
  assert(bcm2835_i2s_uninitialize(&dev) == -ENODEV);
}

int main(void)
{
  struct bcm2835_i2s_s dev;
  struct bcm2835_i2s_config_s config = {48000, 16, BCM2835_I2S_TX};
  uint32_t bclk;
  const uint32_t tx[2] = {0x12345678u, 0x9abcdef0u};
  uint32_t rx[2] = {0, 0};

  assert(bcm2835_i2s_bit_clock(NULL, &bclk) == -EINVAL);
  assert(bcm2835_i2s_bit_clock(&config, NULL) == -EINVAL);
  config.data_bits = 20;
  assert(bcm2835_i2s_bit_clock(&config, &bclk) == -EINVAL);
  config = (struct bcm2835_i2s_config_s){48000, 16, BCM2835_I2S_TX};
  assert(bcm2835_i2s_bit_clock(&config, &bclk) == 0 && bclk == 1536000);

  reset();
  memset(&dev, 0, sizeof(dev));
  assert(bcm2835_i2s_initialize(&dev, NULL) == -EINVAL);
  regs[CS_A] |= CS_EN;
  assert(bcm2835_i2s_initialize(&dev, &ops) == -EBUSY);
  assert(writes == 0);

  reset();
  initialized(&dev);
  txe = true;
  assert(bcm2835_i2s_apply(&dev, &config) == 0);
  assert(regs[TXC_A] == 0x40184118u && regs[RXC_A] == 0x40184118u);
  assert(regs[MODE_A] == 0x03507c10u);
  assert(regs[DREQ_A] == 0x10303020u && regs[INTEN_A] == 0);
  assert(bcm2835_i2s_apply(&dev, &config) == -EBUSY);
  assert(bcm2835_i2s_write(&dev, tx, SIZE_MAX / sizeof(*tx) + 1u,
                           1000) == -EINVAL);
  txe = true;
  assert(bcm2835_i2s_write(&dev, tx, 2, 1000) == 0);
  assert(fifo_count == 2 && fifo[0] == tx[0] && fifo[1] == tx[1]);
  interrupt = true;
  assert(bcm2835_i2s_write(&dev, tx, 1, 1000) == -EPERM);
  interrupt = false;
  assert(bcm2835_i2s_stop(&dev) == 0 &&
         (regs[CS_A] & (CS_TXON | CS_RXON)) == 0);
  assert(bcm2835_i2s_apply(&dev, &config) == -EBUSY);
  assert(bcm2835_i2s_restore(&dev) == 0 && !dev.programmed);

  configure_and_stop(16, 48000, BCM2835_I2S_TX);
  configure_and_stop(24, 96000, BCM2835_I2S_RX);
  configure_and_stop(32, 192000, BCM2835_I2S_TX);

  reset();
  initialized(&dev);
  config = (struct bcm2835_i2s_config_s){48000, 16, BCM2835_I2S_TX};
  assert(bcm2835_i2s_apply(&dev, &config) == 0);
  txe = true;
  tx_wait_reads = 1000000;
  frozen = true;
  assert(bcm2835_i2s_write(&dev, tx, 1, 100) == -ETIMEDOUT);
  assert(dev.fault && !(regs[CS_A] & CS_TXON));
  assert(bcm2835_i2s_write(&dev, tx, 1, 100) == -EUCLEAN);
  assert(bcm2835_i2s_stop(&dev) == -EUCLEAN);
  assert(bcm2835_i2s_recover(&dev) == 0 && !dev.fault && !dev.active);
  assert(bcm2835_i2s_restore(&dev) == 0);

  reset();
  initialized(&dev);
  config = (struct bcm2835_i2s_config_s){44100, 16, BCM2835_I2S_RX};
  assert(bcm2835_i2s_apply(&dev, &config) == 0);
  fifo[0] = 0xdeadbeefu; fifo[1] = 0xcafebabeu; fifo_count = 2; rxd = true;
  assert(bcm2835_i2s_read(&dev, rx, 2, 1000) == 0);
  assert(rx[0] == 0xdeadbeefu && rx[1] == 0xcafebabeu && !rxd);
  assert(bcm2835_i2s_stop(&dev) == 0);
  txerr = true;
  rxerr = true;
  assert(bcm2835_i2s_restore(&dev) == 0);

  reset();
  initialized(&dev);
  config = (struct bcm2835_i2s_config_s){44100, 16, BCM2835_I2S_RX};
  assert(bcm2835_i2s_apply(&dev, &config) == 0);
  rx[0] = 0xaaaaaaaau;
  rx_wait_reads = 1000000;
  frozen = true;
  assert(bcm2835_i2s_read(&dev, rx, 1, 100) == -ETIMEDOUT);
  assert(rx[0] == 0 && dev.fault);
  assert(bcm2835_i2s_recover(&dev) == 0);
  assert((regs[CS_A] & (CS_TXON | CS_RXON)) == 0);
  assert(bcm2835_i2s_restore(&dev) == 0);

  reset();
  initialized(&dev);
  config = (struct bcm2835_i2s_config_s){48000, 32, BCM2835_I2S_TX};
  regs[MODE_A] ^= 1u;
  int before_writes = (int)writes;
  assert(bcm2835_i2s_apply(&dev, &config) == -EUCLEAN);
  assert(dev.fault && (int)writes == before_writes);
  assert(bcm2835_i2s_recover(&dev) == 0 && !dev.fault);
  assert((int)writes == before_writes);
  assert(bcm2835_i2s_uninitialize(&dev) == 0);

  reset();
  initialized(&dev);
  config = (struct bcm2835_i2s_config_s){48000, 16, BCM2835_I2S_TX};
  frozen = true;
  sync_stuck = true;
  assert(bcm2835_i2s_apply(&dev, &config) == -ETIMEDOUT);
  assert(dev.fault && dev.programmed);
  assert(bcm2835_i2s_recover(&dev) == 0);
  assert(bcm2835_i2s_restore(&dev) == 0);
  assert_restored();

  reset();
  initialized(&dev);
  config = (struct bcm2835_i2s_config_s){48000, 16, BCM2835_I2S_TX};
  drop_enable = true;
  assert(bcm2835_i2s_apply(&dev, &config) == -EIO);
  assert(dev.fault && !(regs[CS_A] & CS_TXON));
  assert(bcm2835_i2s_recover(&dev) == 0);
  assert(bcm2835_i2s_restore(&dev) == 0);
  drop_enable = false;

  reset();
  initialized(&dev);
  config = (struct bcm2835_i2s_config_s){48000, 16, BCM2835_I2S_TX};
  fail_write = RXC_A * 4;
  assert(bcm2835_i2s_apply(&dev, &config) == -EIO);
  assert(dev.fault && dev.programmed && !dev.controls_verified &&
         !dev.applied_cs_valid);
  fail_write = -1;
  assert(bcm2835_i2s_recover(&dev) == 0);
  assert(bcm2835_i2s_restore(&dev) == 0);
  assert_restored();
  assert(bcm2835_i2s_uninitialize(&dev) == 0);

  reset();
  initialized(&dev);
  config = (struct bcm2835_i2s_config_s){48000, 24, BCM2835_I2S_TX};
  fail_write = MODE_A * 4;
  assert(bcm2835_i2s_apply(&dev, &config) == -EIO);
  assert(dev.fault && dev.programmed && !dev.controls_verified &&
         regs[RXC_A] != original[RXC_A]);
  fail_write = -1;
  assert(bcm2835_i2s_recover(&dev) == 0);
  assert(bcm2835_i2s_restore(&dev) == 0);
  assert_restored();
  assert(bcm2835_i2s_uninitialize(&dev) == 0);

  reset();
  initialized(&dev);
  config = (struct bcm2835_i2s_config_s){48000, 16, BCM2835_I2S_TX};
  assert(bcm2835_i2s_apply(&dev, &config) == 0);
  txe = true;
  fail_write = FIFO_A * 4;
  assert(bcm2835_i2s_write(&dev, tx, 1, 1000) == -EIO);
  assert(dev.fault);
  fail_write = CS_A * 4;
  assert(bcm2835_i2s_write(&dev, tx, 1, 1000) == -EUCLEAN);
  fail_write = -1;
  assert(bcm2835_i2s_recover(&dev) == 0);
  assert(bcm2835_i2s_restore(&dev) == 0);

  reset();
  initialized(&dev);
  config = (struct bcm2835_i2s_config_s){48000, 16, BCM2835_I2S_TX};
  assert(bcm2835_i2s_apply(&dev, &config) == 0);
  assert(bcm2835_i2s_stop(&dev) == 0);
  regs[MODE_A] ^= 1u;
  int drift_writes = (int)writes;
  assert(bcm2835_i2s_restore(&dev) == -EUCLEAN && dev.fault);
  assert((int)writes == drift_writes);
  assert(bcm2835_i2s_recover(&dev) == 0);
  /* External drift stays untouched until its owner resolves it. */
  assert(bcm2835_i2s_uninitialize(&dev) == -EBUSY);

  reset();
  initialized(&dev);
  config = (struct bcm2835_i2s_config_s){48000, 16, BCM2835_I2S_TX};
  assert(bcm2835_i2s_apply(&dev, &config) == 0);
  assert(bcm2835_i2s_stop(&dev) == 0);
  regs[CS_A] ^= CS_EN;
  drift_writes = (int)writes;
  assert(bcm2835_i2s_restore(&dev) == -EUCLEAN && dev.fault);
  assert((int)writes == drift_writes);

  reset();
  initialized(&dev);
  config = (struct bcm2835_i2s_config_s){48000, 16, BCM2835_I2S_TX};
  assert(bcm2835_i2s_apply(&dev, &config) == 0);
  regs[CS_A] |= CS_DMAEN;
  assert(bcm2835_i2s_stop(&dev) == 0);
  assert((regs[CS_A] & (CS_DMAEN | CS_TXON | CS_RXON)) == 0);
  assert(bcm2835_i2s_restore(&dev) == 0);
  assert_restored();
  assert(bcm2835_i2s_uninitialize(&dev) == 0);

  puts("BCM2835 I2S core tests passed.");
  return 0;
}
