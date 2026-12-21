/****************************************************************************
 * drivers/pwm/bcm2711_pwm.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independent BCM2711 PWM implementation from the ARM Peripherals manual
 * chapter 8 register semantics. Linux v6.12 pwm-bcm2835.c was consulted for
 * capability comparison only; no GPL implementation was copied.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "bcm2711_pwm.h"

#define CONTROL 0x00u
#define STATUS 0x04u
#define DMAC 0x08u
#define RANGE(c) (0x10u + (c) * 0x10u)
#define DATA(c)  (0x14u + (c) * 0x10u)
#define ENABLE_BITS 0x0101u
#define STATUS_KNOWN 0x000007ffu
#define STATUS_QUIESCENT 0x00000002u /* FIFO empty, not full, no flags. */
#define STATUS_ERRORS 0x0000013cu

static int normal(int ret) { return ret > 0 ? -EIO : ret; }
static bool valid(struct bcm2711_pwm_s *c)
{ return c != NULL && c->identity == c; }
static bool wraps(const void *p, size_t size)
{ return (uintptr_t)p > UINTPTR_MAX - size; }
static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static int read_reg(struct bcm2711_pwm_s *c, unsigned int offset,
                     uint32_t *value)
{
  return normal(c->ops.read(c->ops.context, offset, value));
}

static int write_reg(struct bcm2711_pwm_s *c, unsigned int offset,
                      uint32_t value)
{
  int ret = normal(c->ops.write(c->ops.context, offset, value));
  /* A failed write may already have changed the peripheral. Always order it
   * before verification or an explicit restore reads/writes.
   */
  c->ops.barrier(c->ops.context);
  return ret;
}

static int write_verify(struct bcm2711_pwm_s *c, unsigned int offset,
                        uint32_t value)
{
  int ret = write_reg(c, offset, value);
  uint32_t observed;
  if (ret == 0)
    {
      ret = read_reg(c, offset, &observed);
      if (ret == 0 && observed != value)
        {
          ret = -EIO;
        }
    }
  return ret;
}

static int status_quiescent(struct bcm2711_pwm_s *c)
{
  uint32_t status;
  int ret = read_reg(c, STATUS, &status);
  if (ret == 0 &&
      ((status & STATUS_KNOWN) != STATUS_QUIESCENT || status != STATUS_QUIESCENT))
    {
      ret = -EBUSY;
    }
  return ret;
}

static int read_snapshot(struct bcm2711_pwm_s *c, uint32_t *control,
                          uint32_t *dmac, uint32_t range[2], uint32_t data[2])
{
  int ret = read_reg(c, CONTROL, control);
  if (ret == 0)
    {
      ret = read_reg(c, DMAC, dmac);
    }
  for (unsigned int i = 0; ret == 0 && i < 2; i++)
    {
      ret = read_reg(c, RANGE(i), &range[i]);
      if (ret == 0)
        {
          ret = read_reg(c, DATA(i), &data[i]);
        }
    }
  if (ret == 0)
    {
      ret = status_quiescent(c);
    }
  if (ret == 0 && ((*control & ~0xffffu) || (*control & 0x40u) ||
                   (*control & ENABLE_BITS) || *dmac & 0x7fff0000u ||
                   (*dmac & 0x80000000u) || range[0] < 2 || range[1] < 2))
    {
      ret = -EBUSY;
    }
  return ret;
}

static int verify_state(struct bcm2711_pwm_s *c)
{
  uint32_t control = 0, dmac = 0, range[2] = {0, 0}, data[2] = {0, 0};
  int ret = read_reg(c, CONTROL, &control);
  if (ret == 0)
    {
      ret = read_reg(c, DMAC, &dmac);
    }
  for (unsigned int i = 0; ret == 0 && i < 2; i++)
    {
      ret = read_reg(c, RANGE(i), &range[i]);
      if (ret == 0)
        {
          ret = read_reg(c, DATA(i), &data[i]);
        }
    }
  uint32_t status = 0;
  if (ret == 0)
    {
      ret = read_reg(c, STATUS, &status);
    }
  if (ret == 0 &&
      (control != c->current_control || dmac != c->original_dmac ||
       range[0] != c->current_range[0] || range[1] != c->current_range[1] ||
       data[0] != c->current_data[0] || data[1] != c->current_data[1] ||
       (status & STATUS_ERRORS) ||
       (status & ~STATUS_KNOWN) || !(status & 0x2) || (status & 0x1)))
    {
      ret = -EUCLEAN;
    }
  return ret;
}

static int desired_control(const struct bcm2711_pwm_config_s *config)
{
  uint32_t result = 0;
  for (unsigned int i = 0; i < 2; i++)
    {
      uint32_t value = (config->channel[i].enabled ? 1u : 0u) |
        (config->channel[i].idle_high ? 1u << 3 : 0u) |
        (config->channel[i].inverted ? 1u << 4 : 0u);
      result |= value << (i * 8u);
    }
  return (int)result;
}

int bcm2711_pwm_initialize_ceiling(struct bcm2711_pwm_s *c,
                                   const struct bcm2711_pwm_ops_s *ops,
                                   uint32_t parent_ceiling_hz)
{
  if (c == NULL || ops == NULL || !ops->read || !ops->write ||
      !ops->barrier || !parent_ceiling_hz)
    {
      return -EINVAL;
    }
  if (c->identity != NULL)
    {
      return -EBUSY;
    }
  struct bcm2711_pwm_s candidate =
    {.ops = *ops, .parent_hz = parent_ceiling_hz, .parent_is_ceiling = true};
  int ret = read_snapshot(&candidate, &candidate.original_control,
                          &candidate.original_dmac, candidate.original_range,
                          candidate.original_data);
  if (ret != 0)
    {
      return ret;
    }
  candidate.current_control = candidate.original_control;
  candidate.current_range[0] = candidate.original_range[0];
  candidate.current_range[1] = candidate.original_range[1];
  candidate.current_data[0] = candidate.original_data[0];
  candidate.current_data[1] = candidate.original_data[1];
  *c = candidate;
  c->identity = c;
  return 0;
}

int bcm2711_pwm_initialize(struct bcm2711_pwm_s *c,
                           const struct bcm2711_pwm_ops_s *ops,
                           uint32_t parent_hz)
{
  if (c == NULL || ops == NULL || !ops->read || !ops->write ||
      !ops->barrier || !parent_hz)
    {
      return -EINVAL;
    }
  if (c->identity != NULL)
    {
      return -EBUSY;
    }
  struct bcm2711_pwm_s candidate =
    {.ops = *ops, .parent_hz = parent_hz, .parent_is_ceiling = false};
  int ret = read_snapshot(&candidate, &candidate.original_control,
                          &candidate.original_dmac, candidate.original_range,
                          candidate.original_data);
  if (ret != 0)
    {
      return ret;
    }
  candidate.current_control = candidate.original_control;
  candidate.current_range[0] = candidate.original_range[0];
  candidate.current_range[1] = candidate.original_range[1];
  candidate.current_data[0] = candidate.original_data[0];
  candidate.current_data[1] = candidate.original_data[1];
  *c = candidate;
  c->identity = c;
  return 0;
}

static int restore_locked(struct bcm2711_pwm_s *c)
{
  uint32_t stop = c->current_control & ~ENABLE_BITS;
  int ret = write_verify(c, CONTROL, stop);
  if (ret == 0)
    {
      ret = write_verify(c, DMAC, c->original_dmac);
    }
  for (unsigned int i = 0; ret == 0 && i < 2; i++)
    {
      ret = write_verify(c, RANGE(i), c->original_range[i]);
      if (ret == 0)
        {
          ret = write_verify(c, DATA(i), c->original_data[i]);
        }
    }
  if (ret == 0)
    {
      ret = write_verify(c, CONTROL, c->original_control);
    }
  uint32_t control = 0, dmac = 0, range[2] = {0, 0}, data[2] = {0, 0};
  if (ret == 0)
    {
      ret = read_snapshot(c, &control, &dmac, range, data);
    }
  if (ret == 0 &&
      (control != c->original_control || dmac != c->original_dmac ||
       range[0] != c->original_range[0] || range[1] != c->original_range[1] ||
       data[0] != c->original_data[0] || data[1] != c->original_data[1]))
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      c->current_control = c->original_control;
      c->current_range[0] = c->original_range[0];
      c->current_range[1] = c->original_range[1];
      c->current_data[0] = c->original_data[0];
      c->current_data[1] = c->original_data[1];
    }
  c->fault = ret != 0;
  return ret;
}

int bcm2711_pwm_apply(struct bcm2711_pwm_s *c,
                      const struct bcm2711_pwm_config_s *config)
{
  if (!valid(c) || config == NULL || wraps(config, sizeof(*config)) ||
      overlaps(config, sizeof(*config), c, sizeof(*c)))
    {
      return valid(c) ? -EINVAL : -ENODEV;
    }
  if (c->active)
    {
      return -EBUSY;
    }
  if (c->fault)
    {
      return -EUCLEAN;
    }
  for (unsigned int i = 0; i < 2; i++)
    {
      if (config->channel[i].range < 2 ||
          config->channel[i].duty > config->channel[i].range)
        {
          return -EINVAL;
        }
    }
  c->active = true;
  int ret = verify_state(c);
  if (ret != 0)
    {
      c->fault = ret == -EUCLEAN;
      c->active = false;
      return ret;
    }
  uint32_t control = (uint32_t)desired_control(config);
  uint32_t stop = c->current_control & ~ENABLE_BITS;
  if (c->current_control & ENABLE_BITS)
    {
      ret = write_verify(c, CONTROL, stop);
    }
  for (unsigned int i = 0; ret == 0 && i < 2; i++)
    {
      ret = write_verify(c, RANGE(i), config->channel[i].range);
      if (ret == 0)
        {
          ret = write_verify(c, DATA(i), config->channel[i].duty);
        }
    }
  if (ret == 0 && c->current_control != control)
    {
      ret = write_verify(c, CONTROL, control);
    }
  if (ret == 0)
    {
      uint32_t status;
      ret = read_reg(c, STATUS, &status);
      if (ret == 0 && ((status & STATUS_ERRORS) ||
                       (status & ~STATUS_KNOWN) || !(status & 0x2) ||
                       (status & 0x1)))
        {
          ret = -EIO;
        }
    }
  if (ret == 0)
    {
      c->current_control = control;
      c->current_range[0] = config->channel[0].range;
      c->current_range[1] = config->channel[1].range;
      c->current_data[0] = config->channel[0].duty;
      c->current_data[1] = config->channel[1].duty;
      c->active = false;
      return 0;
    }
  int cleanup = restore_locked(c);
  c->active = false;
  return cleanup == 0 ? ret : -EUCLEAN;
}

int bcm2711_pwm_restore(struct bcm2711_pwm_s *c)
{
  if (!valid(c))
    {
      return -ENODEV;
    }
  if (c->active)
    {
      return -EBUSY;
    }
  c->active = true;
  int ret = restore_locked(c);
  c->active = false;
  return ret == 0 ? 0 : -EUCLEAN;
}

int bcm2711_pwm_recover(struct bcm2711_pwm_s *c)
{
  if (!valid(c))
    {
      return -ENODEV;
    }
  if (c->active)
    {
      return -EBUSY;
    }
  c->active = true;
  int ret = restore_locked(c);
  c->active = false;
  return ret == 0 ? 0 : -EUCLEAN;
}

int bcm2711_pwm_uninitialize(struct bcm2711_pwm_s *c)
{
  if (!valid(c))
    {
      return -ENODEV;
    }
  if (c->active)
    {
      return -EBUSY;
    }
  if (c->fault)
    {
      return -EUCLEAN;
    }
  if (c->current_control != c->original_control ||
      c->current_range[0] != c->original_range[0] ||
      c->current_range[1] != c->original_range[1] ||
      c->current_data[0] != c->original_data[0] ||
      c->current_data[1] != c->original_data[1])
    {
      return -EBUSY; /* Caller must restore before relinquishing pins. */
    }
  uint32_t control = 0, dmac = 0, range[2] = {0, 0}, data[2] = {0, 0};
  int ret = read_snapshot(c, &control, &dmac, range, data);
  if (ret == 0 &&
      (control != c->original_control || dmac != c->original_dmac ||
       range[0] != c->original_range[0] || range[1] != c->original_range[1] ||
       data[0] != c->original_data[0] || data[1] != c->original_data[1]))
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      memset(c, 0, sizeof(*c));
    }
  else
    {
      c->fault = true;
    }
  return ret;
}
