/****************************************************************************
 * drivers/i2s/bcm2835_i2s.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2835_i2s.h"

#define CS_A 0x00u
#define FIFO_A 0x04u
#define MODE_A 0x08u
#define RXC_A 0x0cu
#define TXC_A 0x10u
#define DREQ_A 0x14u
#define INTEN_A 0x18u
#define INTSTC_A 0x1cu
#define GRAY 0x20u

#define CS_STBY (1u << 25)
#define CS_SYNC (1u << 24)
#define CS_TXE (1u << 21)
#define CS_RXD (1u << 20)
#define CS_RXERR (1u << 16)
#define CS_TXERR (1u << 15)
#define CS_DMAEN (1u << 9)
#define CS_RXTHR(v) ((v) << 7)
#define CS_TXTHR(v) ((v) << 5)
#define CS_RXCLR (1u << 4)
#define CS_TXCLR (1u << 3)
#define CS_TXON (1u << 2)
#define CS_RXON (1u << 1)
#define CS_EN 1u
#define CS_CONTROL_MASK \
  (CS_STBY | CS_DMAEN | CS_RXTHR(3) | CS_TXTHR(3) | CS_RXCLR | \
   CS_TXCLR | CS_TXON | CS_RXON | CS_EN)
#define CS_STOP_MASK (CS_TXON | CS_RXON | CS_DMAEN | CS_TXCLR | CS_RXCLR)

#define MODE_FRXP (1u << 25)
#define MODE_FTXP (1u << 24)
#define MODE_CLKM (1u << 23)
#define MODE_CLKI (1u << 22)
#define MODE_FSM (1u << 21)
#define MODE_FSI (1u << 20)
#define MODE_FLEN(v) ((v) << 10)
#define MODE_FSLEN(v) (v)

#define CHWEX (1u << 15)
#define CHEN (1u << 14)
#define CHPOS(v) ((v) << 4)
#define CHWID(v) (v)
#define CH1(v) ((v) << 16)
#define CH2(v) (v)
#define CH1_POS(v) CH1(CHPOS(v))
#define CH2_POS(v) CH2(CHPOS(v))

#define DREQ_TX_PANIC(v) ((v) << 24)
#define DREQ_RX_PANIC(v) ((v) << 16)
#define DREQ_TX(v) ((v) << 8)
#define DREQ_RX(v) (v)

#define SYNC_TIMEOUT_US 10000u
#define POLL_LIMIT_BASE 1024u

static bool valid(const struct bcm2835_i2s_s *device)
{
  return device != NULL && device->identity == device && device->ready;
}

static int normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static int read_reg(struct bcm2835_i2s_s *device, unsigned int offset,
                    uint32_t *value)
{
  int ret = normal(device->ops.read(device->ops.context, offset, value));
  if (ret == 0)
    {
      device->ops.barrier(device->ops.context);
    }
  return ret;
}

static int write_reg(struct bcm2835_i2s_s *device, unsigned int offset,
                     uint32_t value)
{
  int ret = normal(device->ops.write(device->ops.context, offset, value));
  device->ops.barrier(device->ops.context);
  return ret;
}

static int write_verify(struct bcm2835_i2s_s *device, unsigned int offset,
                        uint32_t value)
{
  uint32_t observed;
  int ret = write_reg(device, offset, value);
  if (ret == 0)
    {
      ret = read_reg(device, offset, &observed);
      if (ret == 0 && observed != value)
        {
          ret = -EIO;
        }
    }
  return ret;
}

static int snapshot_matches(struct bcm2835_i2s_s *device)
{
  uint32_t value;
  int ret;
#define CHECK(offset, expected) do \
    { \
      ret = read_reg(device, offset, &value); \
      if (ret < 0) return ret; \
      if (value != (expected)) return -EUCLEAN; \
    } \
  while (false)

  ret = read_reg(device, CS_A, &value);
  if (ret < 0)
    {
      return ret;
    }
  if ((value & CS_CONTROL_MASK) !=
      (device->original_cs & CS_CONTROL_MASK))
    {
      return -EUCLEAN;
    }
  CHECK(MODE_A, device->original_mode);
  CHECK(RXC_A, device->original_rxc);
  CHECK(TXC_A, device->original_txc);
  CHECK(DREQ_A, device->original_dreq);
  CHECK(INTEN_A, device->original_inten);
  CHECK(GRAY, device->original_gray);
#undef CHECK
  return 0;
}

static int disarm(struct bcm2835_i2s_s *device)
{
  uint32_t cs;
  int ret = read_reg(device, CS_A, &cs);
  if (ret == 0)
    {
      ret = write_reg(device, CS_A, cs & ~CS_STOP_MASK);
    }
  if (ret == 0)
    {
      ret = read_reg(device, CS_A, &cs);
      if (ret == 0 && (cs & CS_STOP_MASK) != 0)
        {
          ret = -EIO;
        }
    }
  return ret;
}

int bcm2835_i2s_bit_clock(const struct bcm2835_i2s_config_s *config,
                          uint32_t *bit_clock_hz)
{
  uint64_t rate;

  if (config == NULL || bit_clock_hz == NULL ||
      config->sample_rate_hz < 8000 || config->sample_rate_hz > 384000 ||
      (config->direction != BCM2835_I2S_TX &&
       config->direction != BCM2835_I2S_RX) ||
      (config->data_bits != 16 && config->data_bits != 24 &&
       config->data_bits != 32))
    {
      return -EINVAL;
    }

  rate = (uint64_t)config->sample_rate_hz * config->data_bits * 2u;
  if (rate > UINT32_MAX)
    {
      return -ERANGE;
    }
  *bit_clock_hz = (uint32_t)rate;
  return 0;
}

int bcm2835_i2s_initialize(struct bcm2835_i2s_s *device,
                           const struct bcm2835_i2s_ops_s *ops)
{
  struct bcm2835_i2s_s result;
  int ret;

  if (device == NULL || ops == NULL || ops->read == NULL ||
      ops->write == NULL || ops->barrier == NULL || ops->now_us == NULL ||
      ops->relax == NULL)
    {
      return -EINVAL;
    }
  if (device->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&result, 0, sizeof(result));
  result.identity = &result;
  result.ops = *ops;
  ret = read_reg(&result, CS_A, &result.original_cs);
  if (ret == 0)
    {
      ret = read_reg(&result, MODE_A, &result.original_mode);
    }
  if (ret == 0)
    {
      ret = read_reg(&result, RXC_A, &result.original_rxc);
    }
  if (ret == 0)
    {
      ret = read_reg(&result, TXC_A, &result.original_txc);
    }
  if (ret == 0)
    {
      ret = read_reg(&result, DREQ_A, &result.original_dreq);
    }
  if (ret == 0)
    {
      ret = read_reg(&result, INTEN_A, &result.original_inten);
    }
  if (ret == 0)
    {
      ret = read_reg(&result, GRAY, &result.original_gray);
    }
  if (ret == 0 &&
      (result.original_inten != 0 ||
       (result.original_cs &
        (CS_EN | CS_RXON | CS_TXON | CS_DMAEN | CS_RXERR | CS_TXERR)) != 0))
    {
      ret = -EBUSY;
    }
  if (ret < 0)
    {
      return ret;
    }

  result.identity = device;
  result.ready = true;
  *device = result;
  return 0;
}

int bcm2835_i2s_apply(struct bcm2835_i2s_s *device,
                      const struct bcm2835_i2s_config_s *config)
{
  uint32_t bit_clock;
  uint32_t format;
  uint32_t rxc;
  uint32_t txc;
  uint32_t mode;
  uint32_t dreq;
  uint32_t base;
  uint32_t sync_before;
  uint32_t sync_after;
  uint32_t clear;
  uint32_t enable;
  uint64_t start;
  uint64_t now;
  unsigned int limit;
  unsigned int count;
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(device))
    {
      return -ENODEV;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }
  if (device->active || device->programmed || config == NULL)
    {
      return device->active || device->programmed ? -EBUSY : -EINVAL;
    }
  ret = bcm2835_i2s_bit_clock(config, &bit_clock);
  if (ret < 0)
    {
      return ret;
    }
  ret = snapshot_matches(device);
  if (ret < 0)
    {
      if (ret == -EUCLEAN)
        {
          device->fault = true;
        }
      return ret;
    }

  uint32_t frame = (uint32_t)config->data_bits * 2u;
  format = CHEN | CHWID((config->data_bits - 8u) & 0xfu);
  if (config->data_bits >= 24)
    {
      format |= CHWEX;
    }
  format = CH1(format) | CH2(format);
  rxc = format | CH1_POS(1) | CH2_POS(config->data_bits + 1u);
  txc = rxc;
  mode = MODE_FLEN(frame - 1u) | MODE_FSLEN(frame / 2u) |
         MODE_CLKI | MODE_FSI;
  if (config->data_bits <= 16)
    {
      mode |= MODE_FTXP | MODE_FRXP;
    }
  dreq = DREQ_TX_PANIC(0x10u) | DREQ_RX_PANIC(0x30u) |
         DREQ_TX(0x30u) | DREQ_RX(0x20u);
  device->applied_mode = mode;
  device->applied_rxc = rxc;
  device->applied_txc = txc;
  device->applied_dreq = dreq;
  device->programmed = true;
  device->controls_verified = false;
  device->applied_cs_valid = false;

  ret = write_verify(device, RXC_A, rxc);
  if (ret == 0)
    {
      ret = write_verify(device, TXC_A, txc);
    }
  if (ret == 0)
    {
      ret = write_verify(device, MODE_A, mode);
    }
  if (ret == 0)
    {
      ret = write_verify(device, DREQ_A, dreq);
    }
  if (ret == 0)
    {
      ret = write_verify(device, INTEN_A, 0);
    }
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }
  device->controls_verified = true;

  enable = config->direction == BCM2835_I2S_TX ? CS_TXON : CS_RXON;
  clear = config->direction == BCM2835_I2S_TX ? CS_TXCLR : CS_RXCLR;
  base = CS_EN | CS_STBY | CS_RXTHR(1) | CS_TXTHR(1);
  sync_before = device->original_cs & CS_SYNC;

  ret = write_reg(device, CS_A, base | clear |
                  (sync_before == 0 ? CS_SYNC : 0));
  if (ret == 0)
    {
      start = device->ops.now_us(device->ops.context);
      limit = SYNC_TIMEOUT_US * 2u + POLL_LIMIT_BASE;
      for (count = 0; count < limit; count++)
        {
          ret = read_reg(device, CS_A, &sync_after);
          if (ret < 0)
            {
              break;
            }
          if ((sync_after & CS_SYNC) != sync_before)
            {
              break;
            }
          now = device->ops.now_us(device->ops.context);
          if (now < start || now - start >= SYNC_TIMEOUT_US)
            {
              ret = -ETIMEDOUT;
              break;
            }
          device->ops.relax(device->ops.context);
        }
      if (ret == 0 && count == limit)
        {
          ret = -ETIMEDOUT;
        }
    }
  if (ret == 0)
    {
      ret = write_reg(device, CS_A,
                      base | enable | (sync_after & CS_SYNC));
    }
  if (ret == 0)
    {
      ret = read_reg(device, CS_A, &sync_after);
      if (ret == 0 &&
          (sync_after & (CS_EN | CS_STBY | CS_TXON | CS_RXON |
                         CS_DMAEN | CS_TXCLR | CS_RXCLR)) !=
          (CS_EN | CS_STBY | enable))
        {
          ret = -EIO;
        }
    }
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }

  device->config = *config;
  device->bit_clock_hz = bit_clock;
  device->applied_cs = sync_after & (CS_CONTROL_MASK | CS_SYNC);
  device->applied_cs_valid = true;
  device->active = true;
  return 0;
}

static int transfer_failure(struct bcm2835_i2s_s *device, int error)
{
  device->fault = true;
  return disarm(device) < 0 ? -EUCLEAN : error;
}

static int wait_fifo(struct bcm2835_i2s_s *device, uint32_t bit,
                     uint64_t start, unsigned int limit,
                     unsigned int timeout_us,
                     unsigned int *operations,
                     uint32_t *status)
{
  uint64_t now;
  int ret;

  for (unsigned int i = 0; i < limit; i++)
    {
      ret = read_reg(device, CS_A, status);
      if (ret < 0)
        {
          return ret;
        }
      if ((*status & (CS_TXERR | CS_RXERR)) != 0)
        {
          return -EIO;
        }
      now = device->ops.now_us(device->ops.context);
      if (now < start || now - start >= timeout_us ||
          *operations + i + 1u >= limit)
        {
          *operations += i + 1u;
          return -ETIMEDOUT;
        }
      if ((*status & bit) != 0)
        {
          *operations += i + 1u;
          return 0;
        }
      device->ops.relax(device->ops.context);
    }

  return -ETIMEDOUT;
}

int bcm2835_i2s_write(struct bcm2835_i2s_s *device, const uint32_t *words,
                      size_t count, unsigned int timeout_us)
{
  unsigned int operations = 0;
  unsigned int limit = timeout_us * 2u + POLL_LIMIT_BASE;
  uint64_t start;
  uint32_t status;
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(device))
    {
      return -ENODEV;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }
  if (!device->active || device->config.direction != BCM2835_I2S_TX ||
      words == NULL || count == 0 || count > SIZE_MAX / sizeof(*words) ||
      timeout_us == 0 || timeout_us > 1000000)
    {
      return -EINVAL;
    }
  start = device->ops.now_us(device->ops.context);

  for (size_t i = 0; i < count; i++)
    {
      ret = wait_fifo(device, CS_TXE, start, limit, timeout_us,
                      &operations, &status);
      if (ret == 0)
        {
          ret = write_reg(device, FIFO_A, words[i]);
        }
      if (ret < 0)
        {
          return transfer_failure(device,
                                  ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO);
        }
      if (device->ops.now_us(device->ops.context) < start ||
          device->ops.now_us(device->ops.context) - start >= timeout_us ||
          operations >= limit)
        {
          return transfer_failure(device, -ETIMEDOUT);
        }
    }
  ret = wait_fifo(device, CS_TXE, start, limit, timeout_us,
                  &operations, &status);
  return ret < 0 ? transfer_failure(device,
                                    ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO) : 0;
}

int bcm2835_i2s_read(struct bcm2835_i2s_s *device, uint32_t *words,
                     size_t count, unsigned int timeout_us)
{
  unsigned int operations = 0;
  unsigned int limit = timeout_us * 2u + POLL_LIMIT_BASE;
  uint64_t start;
  uint32_t status;
  uint32_t value;
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(device))
    {
      return -ENODEV;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }
  if (!device->active || device->config.direction != BCM2835_I2S_RX ||
      words == NULL || count == 0 || count > SIZE_MAX / sizeof(*words) ||
      timeout_us == 0 || timeout_us > 1000000)
    {
      return -EINVAL;
    }
  start = device->ops.now_us(device->ops.context);

  for (size_t i = 0; i < count; i++)
    {
      ret = wait_fifo(device, CS_RXD, start, limit, timeout_us,
                      &operations, &status);
      if (ret == 0)
        {
          ret = read_reg(device, FIFO_A, &value);
        }
      if (ret < 0)
        {
          memset(words, 0, count * sizeof(*words));
          return transfer_failure(device,
                                  ret == -ETIMEDOUT ? -ETIMEDOUT : -EIO);
        }
      words[i] = value;
      uint64_t now = device->ops.now_us(device->ops.context);
      if (now < start || now - start >= timeout_us || operations >= limit)
        {
          memset(words, 0, count * sizeof(*words));
          return transfer_failure(device, -ETIMEDOUT);
        }
    }
  return 0;
}

int bcm2835_i2s_stop(struct bcm2835_i2s_s *device)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(device))
    {
      return -ENODEV;
    }
  if (device->fault)
    {
      return -EUCLEAN;
    }
  if (!device->programmed || !device->active)
    {
      return 0;
    }
  if (disarm(device) < 0)
    {
      device->fault = true;
      return -EUCLEAN;
    }
  device->active = false;
  return 0;
}

int bcm2835_i2s_recover(struct bcm2835_i2s_s *device)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(device))
    {
      return -ENODEV;
    }
  if (device->programmed && disarm(device) < 0)
    {
      device->fault = true;
      return -EUCLEAN;
    }
  device->active = false;
  device->fault = false;
  return 0;
}

int bcm2835_i2s_restore(struct bcm2835_i2s_s *device)
{
  uint32_t observed;
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(device))
    {
      return -ENODEV;
    }
  if (device->fault || device->active)
    {
      return device->fault ? -EUCLEAN : -EBUSY;
    }
  if (!device->programmed)
    {
      return 0;
    }

  if (device->controls_verified)
    {
      ret = read_reg(device, MODE_A, &observed);
      if (ret == 0 && observed != device->applied_mode)
        {
          ret = -EUCLEAN;
        }
      if (ret == 0)
        {
          ret = read_reg(device, RXC_A, &observed);
          if (ret == 0 && observed != device->applied_rxc)
            {
              ret = -EUCLEAN;
            }
        }
      if (ret == 0)
        {
          ret = read_reg(device, TXC_A, &observed);
          if (ret == 0 && observed != device->applied_txc)
            {
              ret = -EUCLEAN;
            }
        }
      if (ret == 0)
        {
          ret = read_reg(device, DREQ_A, &observed);
          if (ret == 0 && observed != device->applied_dreq)
            {
              ret = -EUCLEAN;
            }
        }
      if (ret == 0)
        {
          ret = read_reg(device, INTEN_A, &observed);
          if (ret == 0 && observed != 0)
            {
              ret = -EUCLEAN;
            }
        }
      if (ret == 0)
        {
          ret = read_reg(device, GRAY, &observed);
          if (ret == 0 && observed != device->original_gray)
            {
              ret = -EUCLEAN;
            }
        }
      if (ret == 0)
        {
          ret = read_reg(device, CS_A, &observed);
          if (ret == 0 && (observed & CS_STOP_MASK) != 0)
            {
              ret = -EUCLEAN;
            }
        }
      if (ret == 0 && device->applied_cs_valid)
        {
          ret = read_reg(device, CS_A, &observed);
          if (ret == 0 &&
              (observed & CS_CONTROL_MASK) !=
              (device->applied_cs & ~CS_STOP_MASK & CS_CONTROL_MASK))
            {
              ret = -EUCLEAN;
            }
        }
    }
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }

  ret = write_verify(device, RXC_A, device->original_rxc);
  if (ret == 0)
    {
      ret = write_verify(device, TXC_A, device->original_txc);
    }
  if (ret == 0)
    {
      ret = write_verify(device, MODE_A, device->original_mode);
    }
  if (ret == 0)
    {
      ret = write_verify(device, DREQ_A, device->original_dreq);
    }
  if (ret == 0)
    {
      ret = write_verify(device, INTEN_A, device->original_inten);
    }
  if (ret == 0)
    {
      ret = write_verify(device, GRAY, device->original_gray);
    }
  if (ret == 0)
    {
      ret = write_reg(device, CS_A,
                      device->original_cs & (CS_CONTROL_MASK | CS_SYNC));
      if (ret == 0)
        {
          ret = read_reg(device, CS_A, &observed);
          if (ret == 0 &&
              (observed & CS_CONTROL_MASK) !=
              (device->original_cs & CS_CONTROL_MASK))
            {
              ret = -EIO;
            }
        }
    }
  if (ret < 0)
    {
      device->fault = true;
      return ret;
    }
  device->programmed = false;
  device->controls_verified = false;
  device->applied_cs_valid = false;
  return 0;
}

int bcm2835_i2s_uninitialize(struct bcm2835_i2s_s *device)
{
  if (!valid(device))
    {
      return -ENODEV;
    }
  if (device->active || device->fault || device->programmed)
    {
      return device->fault ? -EUCLEAN : -EBUSY;
    }
  memset(device, 0, sizeof(*device));
  return 0;
}
