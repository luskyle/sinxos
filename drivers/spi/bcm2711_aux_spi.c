/****************************************************************************
 * drivers/spi/bcm2711_aux_spi.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independent AUX implementation from BCM2711 ARM Peripherals section2.3;
 * Linux v6.12 spi-bcm2835aux.c was consulted for capability/erratum checks,
 * not copied. Bounded callback/deadline pattern follows this directory's
 * Apache-2.0 normal SPI implementation. See README.md for pinned sources.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "bcm2711_aux_spi.h"

#define CNTL0 0x00u
#define CNTL1 0x04u
#define STAT  0x08u
#define IO    0x20u
#define ENABLE 0x800u
#define CLEAR  0x200u
#define CS_ALL_HIGH 0xe0000u
#define RX_EMPTY 0x80u
#define TX_EMPTY 0x200u
#define TX_FULL 0x400u
#define BUSY 0x40u
#define STATUS_KNOWN 0x0f0f07ffu
#define IDLE (TX_EMPTY | RX_EMPTY)
#define CLEANUP_US 10000u

struct deadline_s
{
  uint64_t start;
  uint64_t last;
  unsigned int timeout;
  unsigned int remaining;
};

static int normal(int ret) { return ret > 0 ? -EIO : ret; }
static bool valid(struct bcm2711_aux_spi_s *c)
{ return c != NULL && c->identity == c; }
static bool wraps(const void *p, size_t n)
{ return (uintptr_t)p > UINTPTR_MAX - n; }
static bool overlaps(const void *a, size_t n, const void *b, size_t m)
{
  return (uintptr_t)a < (uintptr_t)b + m && (uintptr_t)b < (uintptr_t)a + n;
}
static struct deadline_s deadline(struct bcm2711_aux_spi_s *c, unsigned int us)
{
  uint64_t now = c->ops.now_us(c->ops.context);
  return (struct deadline_s){now, now, us, c->poll_limit};
}
static int step(struct bcm2711_aux_spi_s *c, struct deadline_s *d)
{
  uint64_t now = c->ops.now_us(c->ops.context);
  if (now < d->last) { return -EIO; }
  d->last = now;
  if (!d->remaining || now - d->start >= d->timeout) { return -ETIMEDOUT; }
  d->remaining--; return 0;
}
static int read_reg(struct bcm2711_aux_spi_s *c, struct deadline_s *d,
                     unsigned int offset, uint32_t *value)
{
  int ret = step(c, d);
  if (ret == 0) { ret = normal(c->ops.read(c->ops.context, offset, value)); }
  return ret == 0 ? step(c, d) : ret;
}
static int write_reg(struct bcm2711_aux_spi_s *c, struct deadline_s *d,
                      unsigned int offset, uint32_t value)
{
  int ret = step(c, d);
  if (ret == 0)
    {
      ret = normal(c->ops.write(c->ops.context, offset, value));
      c->ops.barrier(c->ops.context);
    }
  return ret == 0 ? step(c, d) : ret;
}
static int select_cs(struct bcm2711_aux_spi_s *c, struct deadline_s *d, bool on)
{
  int ret = step(c, d);
  if (ret == 0) { ret = normal(c->ops.select(c->ops.context, c->selected, on)); }
  return ret == 0 ? step(c, d) : ret;
}
static int snapshot(struct bcm2711_aux_spi_s *c, struct deadline_s *d,
                      uint32_t words[2])
{
  uint32_t status;
  int ret = read_reg(c, d, CNTL0, &words[0]);
  if (ret == 0) { ret = read_reg(c, d, CNTL1, &words[1]); }
  if (ret == 0) { ret = read_reg(c, d, STAT, &status); }
  if (ret == 0 && ((words[0] & (ENABLE | CLEAR)) ||
      (words[0] & 63u) > 32u ||
      ((words[0] & 0x8000u) && !(words[0] & 0x4000u)) ||
      (words[1] & ~0x703u) || (status & STATUS_KNOWN) != IDLE))
    { ret = -EBUSY; }
  return ret;
}
static int restore(struct bcm2711_aux_spi_s *c)
{
  struct deadline_s d = deadline(c, CLEANUP_US);
  /* Preserve transfer polarity until the external CS is proven inactive.
   * Disable AND hold FIFOs in reset; do not infer idle from TX-empty alone.
   */
  uint32_t stop = (c->running_control & ~ENABLE) | CLEAR;
  uint32_t check, status = 0;
  int ret = write_reg(c, &d, CNTL0, stop);
  if (ret == 0) { ret = read_reg(c, &d, CNTL0, &check); }
  if (ret == 0 && check != stop) { ret = -EIO; }
  while (ret == 0)
    {
      ret = read_reg(c, &d, STAT, &status);
      if (ret != 0 || (status & STATUS_KNOWN) == IDLE) { break; }
      c->ops.relax(c->ops.context);
    }
  if (ret == 0 && c->cs_pending)
    {
      ret = select_cs(c, &d, false);
      if (ret == 0) { c->cs_pending = false; }
    }
  if (ret == 0) { ret = write_reg(c, &d, CNTL1, c->original[1]); }
  if (ret == 0) { ret = write_reg(c, &d, CNTL0, c->original[0]); }
  uint32_t observed[2];
  if (ret == 0) { ret = snapshot(c, &d, observed); }
  if (ret == 0 && memcmp(observed, c->original, sizeof(observed))) { ret = -EIO; }
  c->fault = ret != 0;
  return ret;
}

int bcm2711_aux_spi_initialize(struct bcm2711_aux_spi_s *c,
                               const struct bcm2711_aux_spi_config_s *config)
{
  if (c == NULL || config == NULL || wraps(c, sizeof(*c)) ||
      wraps(config, sizeof(*config)) || overlaps(c, sizeof(*c), config, sizeof(*config)))
    { return -EINVAL; }
  if (c->identity != NULL) { return -EBUSY; }
  const struct bcm2711_aux_spi_ops_s *o = &config->ops;
  if (!o->read || !o->write || !o->barrier || !o->now_us || !o->relax ||
      !o->select || !config->parent_hz || !config->chip_select_mask ||
      config->poll_limit < 32 || config->poll_limit > 10000000) { return -EINVAL; }
  struct bcm2711_aux_spi_s candidate =
    {.ops = *o, .parent_hz = config->parent_hz,
     .chip_select_mask = config->chip_select_mask, .poll_limit = config->poll_limit,
     .parent_is_ceiling = config->parent_is_ceiling};
  struct deadline_s d = deadline(&candidate, CLEANUP_US);
  int ret = snapshot(&candidate, &d, candidate.original);
  if (ret != 0) { return ret; }
  candidate.running_control = candidate.original[0];
  *c = candidate; c->identity = c; return 0;
}

int bcm2711_aux_spi_uninitialize(struct bcm2711_aux_spi_s *c)
{
  if (!valid(c)) { return -ENODEV; }
  if (c->active) { return -EBUSY; }
  if (c->fault || c->cs_pending) { return -EUCLEAN; }
  c->active = true;
  struct deadline_s d = deadline(c, CLEANUP_US);
  uint32_t observed[2];
  int ret = snapshot(c, &d, observed);
  if (ret == 0 && memcmp(observed, c->original, sizeof(observed))) { ret = -EUCLEAN; }
  c->active = false;
  if (ret == 0) { memset(c, 0, sizeof(*c)); }
  else { c->fault = true; }
  return ret;
}

static int validate(struct bcm2711_aux_spi_s *c,
                      const struct bcm2711_aux_spi_transfer_s *t,
                      struct bcm2711_aux_spi_result_s *r, uint32_t *control,
                      uint32_t *divisor)
{
  if (!valid(c)) { return -ENODEV; }
  if (c->active) { return -EBUSY; }
  if (c->fault || c->cs_pending) { return -EUCLEAN; }
  if (t == NULL || r == NULL || wraps(t, sizeof(*t)) || wraps(r, sizeof(*r)) ||
      overlaps(t, sizeof(*t), c, sizeof(*c)) ||
      overlaps(r, sizeof(*r), c, sizeof(*c)) ||
      overlaps(t, sizeof(*t), r, sizeof(*r))) { return -EINVAL; }
  if (!t->length || t->length > 65535 || !t->frequency || t->mode > 3 ||
      t->chip_select >= 32) { return -EINVAL; }
  if (t->mode & 1u) { return -ENOTSUP; }
  if (!(c->chip_select_mask & (UINT32_C(1) << t->chip_select))) { return -ENODEV; }
  unsigned int hold;
  switch (t->dout_hold_cycles)
    { case 0:hold=0;break; case 1:hold=1;break; case 4:hold=2;break;
      case 7:hold=3;break; default:return -EINVAL; }
  if ((t->tx && wraps(t->tx, t->length)) ||
      (t->rx && wraps(t->rx, t->length))) { return -EOVERFLOW; }
  if ((t->tx && (overlaps(t->tx, t->length, c, sizeof(*c)) ||
                 overlaps(t->tx, t->length, r, sizeof(*r)))) ||
      (t->rx && (overlaps(t->rx, t->length, c, sizeof(*c)) ||
                 overlaps(t->rx, t->length, r, sizeof(*r)) ||
                 overlaps(t->rx, t->length, t, sizeof(*t)))) ||
      (t->tx && t->rx && t->tx != t->rx && overlaps(t->tx, t->length, t->rx, t->length)))
    { return -EINVAL; }
  uint64_t n = ((uint64_t)c->parent_hz + (uint64_t)t->frequency * 2 - 1) /
               ((uint64_t)t->frequency * 2);
  if (n < 1) { n = 1; }
  if (n > 4096) { return -ERANGE; }
  *divisor = (uint32_t)n * 2;
  *control = ((uint32_t)(n - 1) << 20) | CS_ALL_HIGH | 0x4000u | ENABLE |
             0x40u | (hold << 12) | (t->mode == 0 ? 0x400u : 0x180u);
  return 0;
}

static int exchange(struct bcm2711_aux_spi_s *c, struct deadline_s *d,
                      const struct bcm2711_aux_spi_transfer_s *t,
                      struct bcm2711_aux_spi_result_s *r)
{
  unsigned int sent = 0, received = 0;
  for (;;)
    {
      uint32_t control, input, status;
      int ret = read_reg(c, d, CNTL0, &control);
      if (ret == 0) { ret = read_reg(c, d, CNTL1, &input); }
      if (ret != 0) { return ret; }
      if (control != c->running_control || input != 2u) { return -EUCLEAN; }
      ret = read_reg(c, d, STAT, &status);
      if (ret != 0) { return ret; }
      r->status = status;
      if (!(status & RX_EMPTY))
        {
          if (received >= sent || r->rx_bytes == t->length) { return -EOVERFLOW; }
          uint32_t value;
          ret = read_reg(c, d, IO, &value);
          if (ret != 0) { return ret; }
          unsigned int n = t->length - r->rx_bytes < 3 ? t->length - r->rx_bytes : 3;
          for (unsigned int i = 0; i < n; i++)
            if (t->rx) { t->rx[r->rx_bytes + i] = value >> ((n - 1 - i) * 8); }
          r->rx_bytes += n; received++;
        }
      /* Do not mix a short tail with outstanding 24-bit packets. If a FIFO
       * write is silently lost, its missing RX entry must cause a timeout
       * before the shorter packet can be mistaken for three received bytes.
       */
      bool tail_ready = t->length - r->tx_bytes >= 3 ||
                        r->rx_bytes == r->tx_bytes;
      if (r->tx_bytes < t->length && tail_ready &&
          sent - received < 4 && !(status & TX_FULL))
        {
          unsigned int n = t->length - r->tx_bytes < 3 ? t->length - r->tx_bytes : 3;
          uint32_t value = n * 8u << 24;
          for (unsigned int i = 0; i < n; i++)
            { value |= (uint32_t)(t->tx ? t->tx[r->tx_bytes + i] : 255u) << (16 - i * 8); }
          ret = write_reg(c, d, IO, value);
          if (ret != 0) { return ret; }
          r->tx_bytes += n; sent++;
        }
      if (r->rx_bytes == t->length && r->tx_bytes == t->length)
        {
          /* Re-read after the final FIFO pop; old RX-empty was necessarily0. */
          ret = read_reg(c, d, STAT, &status);
          if (ret != 0) { return ret; }
          r->status = status;
          if (!(status & RX_EMPTY)) { return -EOVERFLOW; }
          if ((status & (BUSY | TX_EMPTY)) == TX_EMPTY) { return 0; }
        }
      c->ops.relax(c->ops.context);
    }
}

int bcm2711_aux_spi_transfer(struct bcm2711_aux_spi_s *c,
                             const struct bcm2711_aux_spi_transfer_s *t,
                             unsigned int timeout_us,
                             struct bcm2711_aux_spi_result_s *r)
{
  uint32_t control, divisor;
  int ret = validate(c, t, r, &control, &divisor);
  if (ret != 0) { return ret; }
  if (!timeout_us || timeout_us > 1000000) { return -EINVAL; }
  struct bcm2711_aux_spi_transfer_s request = *t;
  memset(r, 0, sizeof(*r));
  r->frequency_is_ceiling = c->parent_is_ceiling;
  r->actual_frequency = c->parent_is_ceiling ? 0 : c->parent_hz / divisor;
  r->frequency_ceiling = ((uint64_t)c->parent_hz + divisor - 1) / divisor;
  c->active = true;
  struct deadline_s d = deadline(c, timeout_us);
  uint32_t observed[2];
  ret = snapshot(c, &d, observed);
  if (ret == 0 && memcmp(observed, c->original, sizeof(observed))) { ret = -EUCLEAN; }
  if (ret != 0)
    { r->error = ret; c->fault = true; c->active = false; return ret; }
  c->running_control = control;
  ret = write_reg(c, &d, CNTL0, control & ~ENABLE);
  uint32_t check;
  if (ret == 0) { ret = read_reg(c, &d, CNTL0, &check); }
  if (ret == 0 && check != (control & ~ENABLE)) { ret = -EIO; }
  if (ret == 0) { ret = write_reg(c, &d, CNTL1, 2u); }
  if (ret == 0) { ret = read_reg(c, &d, CNTL1, &check); }
  if (ret == 0 && check != 2u) { ret = -EIO; }
  if (ret == 0) { ret = write_reg(c, &d, CNTL0, control); }
  if (ret == 0) { ret = read_reg(c, &d, CNTL0, &check); }
  if (ret == 0 && check != control) { ret = -EIO; }
  if (ret == 0)
    {
      c->selected = request.chip_select; c->cs_pending = true;
      ret = select_cs(c, &d, true);
    }
  if (ret == 0) { ret = exchange(c, &d, &request, r); }
  r->error = ret;
  r->cleanup_error = restore(c);
  r->restored = r->cleanup_error == 0;
  c->active = false;
  return r->restored ? ret : -EUCLEAN;
}

int bcm2711_aux_spi_recover(struct bcm2711_aux_spi_s *c)
{
  if (!valid(c)) { return -ENODEV; }
  if (c->active) { return -EBUSY; }
  c->active = true;
  int ret = restore(c);
  c->active = false;
  return ret == 0 ? 0 : -EUCLEAN;
}
