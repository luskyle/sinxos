/****************************************************************************
 * tests/spi/test_bcm2711_spi.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Device-side FIFO/shift model. Register encodings are independent of the
 * production implementation; expected wire bytes/control are set by tests.
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/spi/bcm2711_spi.h"

struct model_s
{
  uint32_t registers[6], original[6];
  uint8_t tx[64], rx[64], sent[65535];
  unsigned int tx_head, tx_count, rx_head, rx_count, clocks;
  unsigned int operations, writes, barriers, starts, stops, selects;
  unsigned int operation_limit;
  unsigned int fail_at, drop_at, late_at, backwards_at, now_calls;
  unsigned int expected_control, expected_divider, expected_length;
  unsigned int relaxes, pace, burst, peak_tx, peak_rx;
  uint64_t now;
  bool effect, stall, frozen, no_done, extra_rx, reenter;
  struct bcm2711_spi_s *controller;
};

static unsigned int scenarios;

static uint8_t source(unsigned int index)
{ return (uint8_t)(index * 47u + 0x93u); }

static uint64_t now_us(void *arg)
{
  struct model_s *m = arg;
  m->now_calls++;
  if (m->now_calls == m->backwards_at) { m->now -= 10; }
  else if (!m->frozen) { m->now++; }
  return m->now;
}

static int read_reg(void *arg, unsigned int offset, uint32_t *value)
{
  struct model_s *m = arg;
  assert(offset < 0x18 && offset % 4 == 0);
  m->operations++;
  assert(!m->operation_limit || m->operations <= m->operation_limit);
  if (m->operations == m->late_at) { m->now += 1000000; }
  if (m->operations == m->fail_at) { return -EIO; }
  if (offset == 0)
    {
      *value = m->registers[0];
      if (m->rx_count) { *value |= 0x20000; }
      if (m->tx_count < 64) { *value |= 0x40000; }
      if (m->rx_count >= 48) { *value |= 0x80000; }
      if (m->rx_count == 64) { *value |= 0x100000; }
      if ((m->registers[0] & 0x80) && !m->tx_count && !m->no_done)
        { *value |= 0x10000; }
    }
  else if (offset == 4)
    {
      assert((m->registers[0] & 0x80) && m->rx_count);
      *value = m->rx[m->rx_head++ % 64];m->rx_count--;
    }
  else { *value = m->registers[offset / 4]; }
  return 0;
}

static int write_reg(void *arg, unsigned int offset, uint32_t value)
{
  struct model_s *m = arg;
  assert(offset < 0x18 && offset % 4 == 0);
  m->operations++;m->writes++;
  assert(!m->operation_limit || m->operations <= m->operation_limit);
  bool failure = m->operations == m->fail_at;
  if (m->operations == m->drop_at || (failure && !m->effect))
    { return failure ? -EIO : 0; }
  if (offset == 0)
    {
      assert((value & ~0xbfU) == 0); /* No DMA, IRQ, polarity or alternate mode. */
      bool was = (m->registers[0] & 0x80) != 0, up = (value & 0x80) != 0;
      if (!was && up)
        {
          assert((value & 0x0f) == m->expected_control);
          assert(m->registers[2] == m->expected_divider);
          m->starts++;m->selects++;m->clocks = 0;
        }
      if (was && !up) { m->stops++; }
      if (value & 0x10) { m->tx_count = 0;m->tx_head = 0; }
      if (value & 0x20) { m->rx_count = 0;m->rx_head = 0; }
      m->registers[0] = value & ~0x30U;
    }
  else if (offset == 4)
    {
      /* With TA=0 this register means packed DLEN/CS, not a byte. */
      assert((m->registers[0] & 0x80) && m->tx_count < 64 && value <= 255);
      m->tx[(m->tx_head + m->tx_count++) % 64] = value;
      if (m->tx_count > m->peak_tx) { m->peak_tx = m->tx_count; }
    }
  else
    {
      assert(!(m->registers[0] & 0x80)); /* No config changes before stop proof. */
      m->registers[offset / 4] = value;
    }
  return failure ? -EIO : 0;
}

static void barrier(void *arg) { ((struct model_s *)arg)->barriers++; }

static void relax(void *arg)
{
  struct model_s *m = arg;
  if (m->reenter)
    {
      m->reenter = false;
      struct bcm2711_spi_transfer_s t = {.length = 1, .frequency = 1000000};
      struct bcm2711_spi_result_s r;
      unsigned int before = m->operations;
      assert(bcm2711_spi_transfer(m->controller, &t, 1000, &r) == -EBUSY);
      assert(bcm2711_spi_recover(m->controller) == -EBUSY);
      assert(bcm2711_spi_uninitialize(m->controller) == -EBUSY);
      assert(m->operations == before);
    }
  if (!(m->registers[0] & 0x80) || m->stall || ++m->relaxes % m->pace)
    { return; }
  /* Normal SPI has no automatic DLEN stop; TA is owned by software. */
  for (unsigned int n = 0; n < m->burst && m->tx_count && m->rx_count < 64; n++)
    {
      assert(m->clocks < m->expected_length);
      m->sent[m->clocks] = m->tx[m->tx_head++ % 64];m->tx_count--;
      m->rx[(m->rx_head + m->rx_count++) % 64] = source(m->clocks++);
    }
  if (m->rx_count > m->peak_rx) { m->peak_rx = m->rx_count; }
  if (m->extra_rx && m->clocks == m->expected_length && m->rx_count < 64)
    {
      m->rx[(m->rx_head + m->rx_count++) % 64] = 0x42;
      m->extra_rx = false;
    }
}

static struct bcm2711_spi_ops_s setup(struct model_s *m)
{
  memset(m, 0, sizeof(*m));
  m->registers[0] = 0x0c; /* Quiesced mode 3, CS0, active low. */
  m->registers[2] = 200;m->registers[3] = 73;
  m->registers[4] = 9;m->registers[5] = 0x30201008;
  memcpy(m->original, m->registers, sizeof(m->original));
  m->expected_divider = 26;m->expected_length = 1;
  m->pace = 1;m->burst = 7;
  return (struct bcm2711_spi_ops_s){read_reg,write_reg,barrier,now_us,relax,m};
}

static void restored(struct model_s *m, struct bcm2711_spi_s *ctl)
{
  assert(!ctl->active && !ctl->fault);
  assert(!m->tx_count && !m->rx_count);
  assert(!memcmp(m->registers, m->original, sizeof(m->original)));
  assert(m->writes == m->barriers && m->starts == m->stops);
}

static void initialize(struct model_s *m, struct bcm2711_spi_s *ctl,
                       struct bcm2711_spi_ops_s *ops)
{
  assert(!bcm2711_spi_initialize(ctl, ops, 250000000, 1000000));
  assert(m->writes == 0);
  m->controller = ctl;
}

static void normal(void)
{
  const unsigned int lengths[] = {1, 2, 15, 16, 63, 64, 65, 129, 65535};
  static uint8_t tx[65535], rx[65535];
  for (unsigned int mode = 0; mode < 4; mode++)
    for (unsigned int cs = 0; cs < 2; cs++)
      for (unsigned int n = 0; n < sizeof(lengths) / sizeof(lengths[0]); n++)
        for (unsigned int buffers = 0; buffers < 5; buffers++)
          {
            struct model_s m;
            struct bcm2711_spi_s ctl = {0};
            struct bcm2711_spi_ops_s ops = setup(&m);
            unsigned int len = lengths[n];
            for (unsigned int i = 0; i < len; i++) { tx[i] = i * 31 + 7;rx[i] = 0; }
            struct bcm2711_spi_transfer_s t =
              {.tx = buffers == 1 || buffers == 3 ? NULL : tx,
               .rx = buffers == 2 || buffers == 3 ? NULL : buffers == 4 ? tx : rx,
               .length = len, .frequency = 10000000,.mode = mode,.chip_select = cs};
            m.expected_control = cs | mode * 4;m.expected_length = len;
            if (buffers == 3 && len >= 129) { m.pace = 67;m.burst = 64; }
            initialize(&m, &ctl, &ops);
            struct bcm2711_spi_result_s r;
            m.reenter = true;
            assert(!bcm2711_spi_transfer(&ctl, &t, 1000000, &r));
            assert(r.tx_bytes == len && r.rx_bytes == len && r.restored &&
                   !r.error && !r.cleanup_error && m.clocks == len &&
                   r.actual_frequency == 250000000 / 26 &&
                   r.frequency_ceiling == (250000000 + 25) / 26);
            if (m.pace == 67) { assert(m.peak_tx == 64 && m.peak_rx == 64); }
            for (unsigned int i = 0; i < len; i++)
              {
                assert(m.sent[i] == (t.tx ? (uint8_t)(i * 31 + 7) : 255));
                if (t.rx) { assert(t.rx[i] == source(i)); }
              }
            restored(&m, &ctl);
            assert(!bcm2711_spi_uninitialize(&ctl) && !ctl.identity);
            scenarios++;
          }
}

static void invalid(void)
{
  struct model_s m;struct bcm2711_spi_s ctl = {0};
  struct bcm2711_spi_ops_s ops = setup(&m);initialize(&m, &ctl, &ops);
  uint8_t b[16];
  struct bcm2711_spi_transfer_s t = {.tx=b,.rx=b,.length=1,.frequency=10000000};
  struct bcm2711_spi_result_s r;
  unsigned int before = m.operations;
  struct bcm2711_spi_s copy = ctl;
  assert(bcm2711_spi_transfer(&copy,&t,1000,&r)==-EINVAL);
  assert(bcm2711_spi_transfer(NULL,&t,1000,&r)==-EINVAL);
  assert(bcm2711_spi_transfer(&ctl,NULL,1000,&r)==-EINVAL);
  assert(bcm2711_spi_transfer(&ctl,&t,1000,NULL)==-EINVAL);
  assert(bcm2711_spi_transfer(&ctl,&t,0,&r)==-EINVAL);
  assert(bcm2711_spi_transfer(&ctl,&t,1000001,&r)==-EINVAL);
  t.mode=4;assert(bcm2711_spi_transfer(&ctl,&t,1000,&r)==-EINVAL);t.mode=0;
  t.chip_select=2;assert(bcm2711_spi_transfer(&ctl,&t,1000,&r)==-EINVAL);t.chip_select=0;
  t.frequency=0;assert(bcm2711_spi_transfer(&ctl,&t,1000,&r)==-EINVAL);
  t.frequency=1;assert(bcm2711_spi_transfer(&ctl,&t,1000,&r)==-ERANGE);t.frequency=10000000;
  t.length=0;assert(bcm2711_spi_transfer(&ctl,&t,1000,&r)==-EINVAL);
  t.length=65536;assert(bcm2711_spi_transfer(&ctl,&t,1000,&r)==-EINVAL);
  t.length=8;t.rx=b+1;assert(bcm2711_spi_transfer(&ctl,&t,1000,&r)==-EINVAL);
  t.rx=b;t.tx=b+1;assert(bcm2711_spi_transfer(&ctl,&t,1000,&r)==-EINVAL);
  t.tx=(void *)(UINTPTR_MAX-3);assert(bcm2711_spi_transfer(&ctl,&t,1000,&r)==-EOVERFLOW);
  t.tx=b;t.rx=(void *)(UINTPTR_MAX-3);
  assert(bcm2711_spi_transfer(&ctl,&t,1000,&r)==-EOVERFLOW);
  assert(m.operations==before && !m.writes);
  t.rx=b;t.length=1;
  m.registers[2]++;
  assert(bcm2711_spi_transfer(&ctl,&t,1000,&r)==-EUCLEAN);
  assert(ctl.fault && !m.writes);
  before=m.operations;
  assert(bcm2711_spi_transfer(&ctl,&t,1000,&r)==-EUCLEAN);
  assert(bcm2711_spi_uninitialize(&ctl)==-EBUSY && m.operations==before);
  assert(!bcm2711_spi_recover(&ctl));restored(&m,&ctl);
  assert(!bcm2711_spi_transfer(&ctl,&t,1000,&r));
  restored(&m,&ctl);assert(!bcm2711_spi_uninitialize(&ctl));
  scenarios+=19;
}

static void admission(void)
{
  /* Do not clear any other owner's DMA/IRQ/active/LoSSI/polarity or RX state. */
  const uint32_t rejected[]={2,3,0x10,0x20,0x40,0x80,0x100,0x200,0x400,
    0x800,0x1000,0x2000,0x4000,0x8000,0x10000,0x200000,0x400000,0x800000,
    0x1000000,0x2000000,0x80000000};
  for(unsigned int i=0;i<sizeof(rejected)/sizeof(rejected[0])+4;i++)
    {
      struct model_s m;struct bcm2711_spi_s ctl={0};
      struct bcm2711_spi_ops_s ops=setup(&m);
      if(i<sizeof(rejected)/sizeof(rejected[0])) {m.registers[0]|=rejected[i];}
      else if(i==21) {m.rx_count=1;}
      else if(i==22) {m.registers[2]=65536;}
      else if(i==23) {m.registers[3]=65536;}
      else {m.registers[4]=16;}
      assert(bcm2711_spi_initialize(&ctl,&ops,250000000,1000)==-EBUSY);
      assert(!ctl.identity && !m.writes);scenarios++;
    }
}

static unsigned int baseline_operations(void)
{
  struct model_s m;struct bcm2711_spi_s ctl={0};
  struct bcm2711_spi_ops_s ops=setup(&m);m.expected_length=5;
  initialize(&m,&ctl,&ops);
  struct bcm2711_spi_transfer_s t={.length=5,.frequency=10000000};
  struct bcm2711_spi_result_s r;
  unsigned int before=m.operations;
  assert(!bcm2711_spi_transfer(&ctl,&t,10000,&r));
  return m.operations-before;
}

static void faults(void)
{
  unsigned int count=baseline_operations();
  for(unsigned int effect=0;effect<2;effect++)
    for(unsigned int n=1;n<=count;n++)
      {
        struct model_s m;struct bcm2711_spi_s ctl={0};
        struct bcm2711_spi_ops_s ops=setup(&m);m.expected_length=5;
        initialize(&m,&ctl,&ops);
        m.fail_at=m.operations+n;m.effect=effect;
        uint8_t b[7];memset(b,0x66,sizeof(b));
        struct bcm2711_spi_transfer_s t={.rx=b+1,.length=5,.frequency=10000000};
        struct bcm2711_spi_result_s r;
        assert(bcm2711_spi_transfer(&ctl,&t,10000,&r)<0);
        assert(b[0]==0x66 && b[6]==0x66 && r.rx_bytes<=5 && r.tx_bytes<=5);
        for(unsigned int i=0;i<5;i++)
          {assert(b[i+1]==(i<r.rx_bytes?source(i):0x66));}
        assert(m.starts<=1 && !ctl.active);
        if(ctl.fault)
          {
            unsigned int before=m.operations;
            assert(bcm2711_spi_uninitialize(&ctl)==-EBUSY);
            assert(bcm2711_spi_transfer(&ctl,&t,10000,&r)==-EUCLEAN);
            assert(m.operations==before);
            assert(!bcm2711_spi_recover(&ctl));
          }
        restored(&m,&ctl);assert(!bcm2711_spi_uninitialize(&ctl));scenarios++;
      }
  /* All initialization MMIO failures are read-only and publish no identity. */
  for(unsigned int n=1;n<=5;n++)
    {
      struct model_s m;struct bcm2711_spi_s ctl={0};
      struct bcm2711_spi_ops_s ops=setup(&m);m.fail_at=n;
      assert(bcm2711_spi_initialize(&ctl,&ops,250000000,1000)==-EIO);
      assert(!ctl.identity && !m.writes);scenarios++;
    }
  printf("SPI fault sweep: %u MMIO boundaries, both failed-write effects.\n",count);
}

static void limits(void)
{
  for(unsigned int variant=0;variant<7;variant++)
    {
      struct model_s m;struct bcm2711_spi_s ctl={0};
      struct bcm2711_spi_ops_s ops=setup(&m);initialize(&m,&ctl,&ops);
      m.operation_limit=2000;
      struct bcm2711_spi_transfer_s t={.length=1,.frequency=10000000};
      struct bcm2711_spi_result_s r;
      if(variant==0) {m.stall=true;}
      if(variant==1) {m.stall=true;m.frozen=true;ctl.poll_limit=100;}
      if(variant==2) {m.no_done=true;}
      if(variant==3) {m.extra_rx=true;}
      if(variant==4) {m.backwards_at=m.now_calls+20;}
      if(variant==5) {m.late_at=m.operations+12;} /* Late FIFO byte is not published. */
      if(variant==6) {m.drop_at=m.operations+8;} /* TA write silently dropped. */
      int ret=bcm2711_spi_transfer(&ctl,&t,1000,&r);
      assert(ret<0 && m.operations<1100 && m.starts<=1);
      if(variant==3) {assert(ret==-EOVERFLOW);}
      if(variant==4) {assert(ret==-EIO);}
      if(variant==5) {assert(ret==-ETIMEDOUT && !r.rx_bytes);}
      restored(&m,&ctl);assert(!bcm2711_spi_uninitialize(&ctl));scenarios++;
    }
  /* Divider zero encodes 65536; requests faster than parent/2 use DIV=2. */
  const uint32_t parents[]={65536,250000000,UINT32_MAX};
  const uint32_t rates[]={1,UINT32_MAX,65536};
  const uint32_t divisors[]={0,2,0};
  for(unsigned int i=0;i<3;i++)
    {
      struct model_s m;struct bcm2711_spi_s ctl={0};
      struct bcm2711_spi_ops_s ops=setup(&m);m.expected_divider=divisors[i];
      assert(!bcm2711_spi_initialize(&ctl,&ops,parents[i],1000));
      struct bcm2711_spi_transfer_s t={.length=1,.frequency=rates[i]};
      struct bcm2711_spi_result_s r;
      assert(!bcm2711_spi_transfer(&ctl,&t,1000,&r));
      assert(r.frequency_ceiling<=rates[i]);
      restored(&m,&ctl);assert(!bcm2711_spi_uninitialize(&ctl));scenarios++;
    }
}

static void uncertain_stop(void)
{
  /* A silently dropped TA=0 must be detected before clear/config writes.
   * Recover is an explicit subsequent API, never a repeated transfer.
   */
  struct model_s m;struct bcm2711_spi_s ctl={0};
  struct bcm2711_spi_ops_s ops=setup(&m);m.expected_length=5;
  initialize(&m,&ctl,&ops);
  struct bcm2711_spi_transfer_s t={.length=5,.frequency=10000000};
  struct bcm2711_spi_result_s r;
  unsigned int operations=baseline_operations();
  m.drop_at=m.operations+operations-11; /* First cleanup write, 12 cleanup MMIOs. */
  assert(bcm2711_spi_transfer(&ctl,&t,10000,&r)==-EUCLEAN);
  assert(!r.error && r.cleanup_error && !r.restored && ctl.fault);
  assert((m.registers[0]&0x80) && m.starts==1 && !m.stops);
  assert(m.operations==m.drop_at+1); /* Only the failed stop and its readback. */
  assert(!bcm2711_spi_recover(&ctl));
  restored(&m,&ctl);assert(!bcm2711_spi_uninitialize(&ctl));scenarios++;
}

int main(void)
{
  normal();invalid();admission();faults();limits();uncertain_stop();
  printf("BCM2711 normal SPI core passed: %u scenarios, modes/CS, FIFO boundaries, "
         "in-place/dummy/discard, fixed-clock rounding, MMIO faults, finite "
         "deadlines, no replay, stopped restore and retained fault recovery.\n",scenarios);
  return 0;
}
