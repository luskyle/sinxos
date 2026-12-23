/****************************************************************************
 * drivers/spi/bcm2711_spi_master.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/sched.h"
#include "sinxos/string.h"
#include "bcm2711_spi_internal.h"
#include "bcm2711_spi_master.h"

struct plan_s
{
  struct spi_trans_s transfer;
  size_t offset;
};

static int normal(int ret) { return ret > 0 ? -EIO : ret; }
static bool valid(struct bcm2711_spi_master_s *m)
{ return m != NULL && m->identity == m && m->mutex_ready; }

static int give(struct bcm2711_spi_master_s *m, int error)
{
  m->error = error;
  /* Do not let an awakened waiter enter before unlock uncertainty is visible.
   * This driver is restricted to one CPU; IRQ callers are rejected in take.
   */
  (void)sched_lock();
  int sync = normal(nxmutex_unlock(&m->mutex));
  if (sync != 0) { m->sync_error = sync; m->lock_fault = true; }
  (void)sched_unlock();
  return sync == 0 ? error : -EUCLEAN;
}

static int take(struct bcm2711_spi_master_s *m)
{
  if (up_interrupt_context()) { return -EPERM; }
  if (!valid(m)) { return -ENODEV; }
  if (m->lock_fault) { return -EUCLEAN; }
  if (nxmutex_is_hold(&m->mutex)) { return -EDEADLK; }
  int ret = normal(nxmutex_timedlock(&m->mutex, m->mutex_timeout_ms));
  if (ret == 0 && m->lock_fault) { return give(m, -EUCLEAN); }
  return ret;
}

static int read_reg(void *arg, unsigned int offset, uint32_t *value)
{
  struct bcm2711_spi_master_s *m = arg;
  return m->clock_tracking && m->clock_fault ? -EIO :
         m->io.read(m->io.context, offset, value);
}

static int write_reg(void *arg, unsigned int offset, uint32_t value)
{
  struct bcm2711_spi_master_s *m = arg;
  return m->clock_tracking && m->clock_fault ? -EIO :
         m->io.write(m->io.context, offset, value);
}

static void barrier(void *arg)
{
  struct bcm2711_spi_master_s *m = arg;
  m->io.barrier(m->io.context);
}

static uint64_t now_us(void *arg)
{
  struct bcm2711_spi_master_s *m = arg;
  uint64_t now = m->io.now_us(m->io.context);
  if (m->clock_tracking && now < m->clock_last) { m->clock_fault = true; }
  m->clock_last = now;
  return now;
}

static void relax(void *arg)
{
  struct bcm2711_spi_master_s *m = arg;
  m->io.relax(m->io.context);
}

static bool wraps(const void *p, size_t size)
{ return (uintptr_t)p > UINTPTR_MAX - size; }

/* Both intervals must have already passed wraps(). */
static bool overlaps(const void *a, size_t asize, const void *b, size_t bsize)
{
  return (uintptr_t)a < (uintptr_t)b + bsize &&
         (uintptr_t)b < (uintptr_t)a + asize;
}

static int plan(struct bcm2711_spi_master_s *m, const struct spi_sequence_s *s,
                struct spi_sequence_s *seq, struct plan_s *p, size_t *total,
                unsigned int *cs)
{
  if (s == NULL || wraps(s, sizeof(*s)) ||
      overlaps(s, sizeof(*s), m, sizeof(*m))) { return -EINVAL; }
  *seq = *s;
  if (seq->ntrans == 0 || seq->trans == NULL) { return -EINVAL; }
  if (seq->ntrans > BCM2711_SPI_MAX_TRANSFERS) { return -E2BIG; }
  size_t descriptors = seq->ntrans * sizeof(*seq->trans);
  if (wraps(seq->trans, descriptors)) { return -EOVERFLOW; }
  if (overlaps(seq->trans, descriptors, m, sizeof(*m))) { return -EINVAL; }
  if (seq->nbits != 8 || seq->mode > 3) { return -ENOTSUP; }
#ifdef CONFIG_SPI_DELAY_CONTROL
  if (seq->a || seq->b || seq->c || seq->i) { return -ENOTSUP; }
#endif
  unsigned int device;
  for (device = 0; device < m->device_count; device++)
    { if (m->devices[device].id == seq->dev) { break; } }
  if (device == m->device_count) { return -ENODEV; }
  const struct bcm2711_spi_device_s *d = &m->devices[device];
  if (seq->mode != d->mode) { return -ENOTSUP; }
  if (!seq->frequency) { return -EINVAL; }
  if (seq->frequency > d->maximum_frequency) { return -ERANGE; }
  *cs = d->chip_select;
  size_t bytes = 0;
  uint64_t delays = 0u;
  for (unsigned int i = 0; i < seq->ntrans; i++)
    {
      p[i].transfer = seq->trans[i];
      p[i].offset = bytes;
      const struct spi_trans_s *t = &p[i].transfer;
      if (!t->nwords) { return -EINVAL; }
      if (t->nwords > BCM2711_SPI_MAX_BYTES - bytes) { return -E2BIG; }
      if (t->delay && !t->deselect) { return -ENOTSUP; }
      if (t->delay)
        {
          if (t->delay > m->timeout_us ||
              delays > m->timeout_us - t->delay)
            {
              return -ETIMEDOUT;
            }
          delays += t->delay;
        }
#ifdef CONFIG_SPI_CMDDATA
      if (t->cmd) { return -ENOTSUP; }
#endif
#ifdef CONFIG_SPI_HWFEATURES
      if (t->hwfeat) { return -ENOTSUP; }
#endif
      if ((t->txbuffer && wraps(t->txbuffer, t->nwords)) ||
          (t->rxbuffer && wraps(t->rxbuffer, t->nwords))) { return -EOVERFLOW; }
      if ((t->txbuffer && overlaps(t->txbuffer, t->nwords, m, sizeof(*m))) ||
          (t->rxbuffer && (overlaps(t->rxbuffer, t->nwords, m, sizeof(*m)) ||
                          overlaps(t->rxbuffer, t->nwords, s, sizeof(*s)) ||
                          overlaps(t->rxbuffer, t->nwords, seq->trans,
                                   descriptors)))) { return -EINVAL; }
      bytes += t->nwords;
    }
  if (!p[seq->ntrans - 1].transfer.deselect) { return -ENOTSUP; }
  /* Every group shares these settings. Validate its maximum length now;
   * actual group lengths are positive and <=bytes, with staged buffers.
   */
  struct bcm2711_spi_transfer_s wire =
    {.length = bytes, .frequency = seq->frequency, .mode = seq->mode,
     .chip_select = *cs};
  uint32_t divider;
  int ret = bcm2711_spi_validate(&m->core, &wire, &divider);
  if (ret == 0) { *total = bytes; }
  return ret;
}

static void scatter(const struct plan_s *p, unsigned int first,
                     unsigned int end, const uint8_t *rx, size_t received)
{
  for (unsigned int i = first; i <= end && received; i++)
    {
      size_t n = received < p[i].transfer.nwords ?
                 received : p[i].transfer.nwords;
      if (p[i].transfer.rxbuffer) { memcpy(p[i].transfer.rxbuffer, rx, n); }
      rx += n;
      received -= n;
    }
}

static int wait_after(struct bcm2711_spi_master_s *m, uint64_t began,
                      uint32_t delay)
{
  uint64_t now = now_us(m);
  uint64_t target;
  unsigned int polls = 0u;

  if (m->clock_fault || now < began)
    {
      return -EIO;
    }
  if (delay == 0u)
    {
      return 0;
    }
  if (delay > m->timeout_us || now - began > m->timeout_us ||
      delay > m->timeout_us - (uint32_t)(now - began) ||
      delay > UINT64_MAX - now)
    {
      return -ETIMEDOUT;
    }
  target = now + delay;
  while (now < target)
    {
      if (++polls > m->timeout_us)
        {
          return -ETIMEDOUT;
        }
      relax(m);
      now = now_us(m);
      if (m->clock_fault || now < began)
        {
          return -EIO;
        }
      if (now - began >= m->timeout_us)
        {
          return -ETIMEDOUT;
        }
    }
  return 0;
}

int bcm2711_spi_master_transfer(struct bcm2711_spi_master_s *m,
                               const struct spi_sequence_s *s)
{
  int ret = take(m);
  if (ret != 0) { return ret; }
  if (!m->ready || m->core.fault)
    { return give(m, m->ready ? -EUCLEAN : -ENODEV); }
  memset(&m->last, 0, sizeof(m->last));
  uint64_t began = now_us(m);
  m->clock_fault = false;
  m->clock_tracking = true;
  struct spi_sequence_s seq;
  struct plan_s p[BCM2711_SPI_MAX_TRANSFERS];
  size_t bytes = 0;
  unsigned int cs = 0;
  ret = plan(m, s, &seq, p, &bytes, &cs);
  uint8_t *tx = NULL, *rx = NULL;
  if (ret == 0)
    {
      tx = kmm_malloc(bytes);
      if (tx != NULL) { rx = kmm_malloc(bytes); }
      if (tx == NULL || rx == NULL) { ret = -ENOMEM; }
    }
  if (ret == 0)
    for (unsigned int i = 0; i < seq.ntrans; i++)
      {
        const struct spi_trans_s *t = &p[i].transfer;
        if (t->txbuffer) { memcpy(tx + p[i].offset, t->txbuffer, t->nwords); }
        else { memset(tx + p[i].offset, 0xff, t->nwords); }
      }
  unsigned int first = 0;
  while (ret == 0 && first < seq.ntrans)
    {
      uint64_t now = now_us(m);
      if (m->clock_fault) { ret = -EIO; break; }
      uint64_t elapsed = now - began;
      if (elapsed >= m->timeout_us) { ret = -ETIMEDOUT; break; }
      unsigned int end = first;
      while (!p[end].transfer.deselect) { end++; }
      size_t offset = p[first].offset;
      size_t length = p[end].offset + p[end].transfer.nwords - offset;
      struct bcm2711_spi_transfer_s wire =
        {.tx = tx + offset, .rx = rx + offset, .length = length,
         .frequency = seq.frequency, .mode = seq.mode, .chip_select = cs};
      memset(&m->last.group, 0, sizeof(m->last.group));
      ret = bcm2711_spi_transfer(&m->core, &wire,
                                 m->timeout_us - (unsigned int)elapsed,
                                 &m->last.group);
      m->last.tx_bytes += m->last.group.tx_bytes;
      m->last.rx_bytes += m->last.group.rx_bytes;
      scatter(p, first, end, rx + offset, m->last.group.rx_bytes);
      if (ret == 0 && m->clock_fault) { ret = -EIO; }
      if (ret == 0)
        {
          m->last.completed_transfers = end + 1;
          m->last.completed_groups++;
        }
      if (ret == 0 && p[end].transfer.delay)
        {
          ret = wait_after(m, began, p[end].transfer.delay);
        }
      first = end + 1;
    }
  m->clock_tracking = false;
  /* PIO never retains these pointers after return, even on retained FAULT.
   * Controller, fixed clock and pins remain the BSP owner's responsibility.
   */
  if (rx != NULL) { kmm_free(rx); }
  if (tx != NULL) { kmm_free(tx); }
  return give(m, ret);
}

static int initialize(struct bcm2711_spi_master_s *m,
                       const struct bcm2711_spi_master_config_s *c, bool ceiling)
{
  if (up_interrupt_context()) { return -EPERM; }
  if (m == NULL || c == NULL || wraps(c, sizeof(*c)) ||
      overlaps(c, sizeof(*c), m, sizeof(*m))) { return -EINVAL; }
  if (!c->device_count || c->device_count > 2 ||
      c->ops.read == NULL || c->ops.write == NULL || c->ops.barrier == NULL ||
      c->ops.now_us == NULL || c->ops.relax == NULL || !c->parent_hz ||
      c->poll_limit < 32 || c->poll_limit > 10000000 ||
      !c->timeout_us || c->timeout_us > 1000000 ||
      !c->mutex_timeout_ms || c->mutex_timeout_ms > 1000) { return -EINVAL; }
  if (m->identity != NULL) { return -EBUSY; }
  for (unsigned int i = 0; i < c->device_count; i++)
    {
      if (!c->devices[i].maximum_frequency || c->devices[i].mode > 3 ||
          c->devices[i].chip_select > 1) { return -EINVAL; }
      if (i && (c->devices[0].id == c->devices[1].id ||
                c->devices[0].chip_select == c->devices[1].chip_select))
        { return -EINVAL; }
    }
  int ret = normal(nxmutex_init(&m->mutex));
  if (ret != 0) { return ret; }
  m->identity = m;
  m->mutex_ready = true;
  m->io = c->ops;
  m->device_count = c->device_count;
  memcpy(m->devices, c->devices, sizeof(m->devices));
  m->timeout_us = c->timeout_us;
  m->mutex_timeout_ms = c->mutex_timeout_ms;
  struct bcm2711_spi_ops_s ops = {read_reg, write_reg, barrier, now_us, relax, m};
  ret = ceiling ?
        bcm2711_spi_initialize_ceiling(&m->core, &ops, c->parent_hz,
                                        c->poll_limit) :
        bcm2711_spi_initialize(&m->core, &ops, c->parent_hz, c->poll_limit);
  if (ret != 0)
    {
      m->error = ret;
      m->sync_error = normal(nxmutex_destroy(&m->mutex));
      if (m->sync_error != 0) { return -EUCLEAN; }
      memset(m, 0, sizeof(*m));
      return ret;
    }
  m->ready = true;
  return 0;
}

int bcm2711_spi_master_initialize(struct bcm2711_spi_master_s *m,
                                 const struct bcm2711_spi_master_config_s *c)
{
  return initialize(m, c, false);
}

int bcm2711_spi_master_initialize_ceiling(struct bcm2711_spi_master_s *m,
                                 const struct bcm2711_spi_master_config_s *c)
{
  return initialize(m, c, true);
}

int bcm2711_spi_master_uninitialize(struct bcm2711_spi_master_s *m)
{
  int ret = take(m);
  if (ret != 0) { return ret; }
  ret = m->core.identity == NULL ? 0 :
        m->core.fault ? -EUCLEAN : bcm2711_spi_uninitialize(&m->core);
  if (ret == 0) { m->ready = false; }
  ret = give(m, ret);
  if (ret == 0)
    {
      ret = normal(nxmutex_destroy(&m->mutex));
      if (ret == 0) { memset(m, 0, sizeof(*m)); }
      else { m->sync_error = ret; }
    }
  return ret;
}

int bcm2711_spi_master_recover(struct bcm2711_spi_master_s *m)
{
  int ret = take(m);
  if (ret != 0) { return ret; }
  ret = !m->ready ? -ENODEV :
        m->core.fault ? bcm2711_spi_recover(&m->core) : 0;
  return give(m, ret);
}
