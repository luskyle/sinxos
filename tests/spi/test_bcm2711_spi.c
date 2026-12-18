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

#include "spi_model.h"

static unsigned int scenarios;
static bool ceiling_mode;

static int initialize_rate(struct bcm2711_spi_s *ctl,
                            const struct bcm2711_spi_ops_s *ops,
                            uint32_t rate, unsigned int polls)
{
  return ceiling_mode ? bcm2711_spi_initialize_ceiling(ctl, ops, rate, polls) :
                        bcm2711_spi_initialize(ctl, ops, rate, polls);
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
  assert(!initialize_rate(ctl, ops, 250000000, 1000000));
  assert(ctl->parent_is_ceiling == ceiling_mode);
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
                   r.actual_frequency == (ceiling_mode ? 0 : 250000000 / 26) &&
                   r.frequency_is_ceiling == ceiling_mode &&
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
      assert(initialize_rate(&ctl,&ops,250000000,1000)==-EBUSY);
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
      assert(initialize_rate(&ctl,&ops,250000000,1000)==-EIO);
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
      assert(!initialize_rate(&ctl,&ops,parents[i],1000));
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

static void variable_parent(void)
{
  const unsigned int lengths[] = {1,63,64,129};
  for (unsigned int mode = 0; mode < 4; mode++)
    for (unsigned int cs = 0; cs < 2; cs++)
      for (unsigned int n = 0; n < 4; n++)
        {
          struct model_s m; struct bcm2711_spi_s ctl = {0};
          struct bcm2711_spi_ops_s ops = setup(&m);
          m.expected_control = cs | mode * 4; m.expected_divider = 50;
          m.expected_length = lengths[n]; m.parent_rate_count = 5;
          const uint32_t rates[] = {250000000,500000000,125000000,400000000,200000000};
          memcpy(m.parent_rates, rates, sizeof(rates));
          assert(!bcm2711_spi_initialize_ceiling(&ctl, &ops, 500000000, 1000000));
          uint8_t bytes[129] = {0};
          struct bcm2711_spi_transfer_s t = {.rx = bytes, .length = lengths[n],
            .frequency = 10000000, .mode = mode, .chip_select = cs};
          struct bcm2711_spi_result_s r;
          assert(!bcm2711_spi_transfer(&ctl, &t, 1000000, &r));
          assert(r.frequency_is_ceiling && !r.actual_frequency &&
                 r.frequency_ceiling == 10000000 && m.fastest_sclk_ceiling == 10000000 &&
                 m.parent_edges == lengths[n] * 16 && m.shortest_half_ps == 50000);
          for (unsigned int i = 0; i < lengths[n]; i++) { assert(bytes[i] == source(i)); }
          restored(&m, &ctl); assert(!bcm2711_spi_uninitialize(&ctl)); scenarios++;
        }
  /* Divider arithmetic/encoding extremes; not physical throughput tests. */
  const uint32_t bounds[] = {1,2,65536,65537,250000000,500000000,UINT32_MAX,UINT32_MAX};
  const uint32_t rates[] = {1,1,1,2,10000000,1234567,65536,UINT32_MAX};
  const uint32_t divisors[] = {2,2,65536,32770,26,406,65536,2};
  for (unsigned int i = 0; i < 8; i++)
    {
      struct model_s m; struct bcm2711_spi_s ctl = {0};
      struct bcm2711_spi_ops_s ops = setup(&m); m.expected_divider = divisors[i] & 65535;
      assert(!bcm2711_spi_initialize_ceiling(&ctl, &ops, bounds[i], 1000));
      struct bcm2711_spi_transfer_s t = {.length = 1, .frequency = rates[i]};
      struct bcm2711_spi_result_s r;
      assert(!bcm2711_spi_transfer(&ctl, &t, 1000, &r));
      assert(!r.actual_frequency && r.frequency_is_ceiling &&
             r.frequency_ceiling <= rates[i] &&
             r.frequency_ceiling == ((uint64_t)bounds[i] + divisors[i] - 1) / divisors[i]);
      restored(&m, &ctl); assert(!bcm2711_spi_uninitialize(&ctl)); scenarios++;
    }
  for (unsigned int variant = 0; variant < 3; variant++)
    {
      struct model_s m; struct bcm2711_spi_s ctl = {0};
      struct bcm2711_spi_ops_s ops = setup(&m); m.expected_divider = 50;
      assert(!bcm2711_spi_initialize_ceiling(&ctl, &ops, 500000000, 1000));
      struct bcm2711_spi_transfer_s t = {.length = 1, .frequency = 10000000};
      struct bcm2711_spi_result_s r;
      if (variant == 0)
        {
          /* Parent slows during the word: explicit wall deadline still wins. */
          m.parent_rate_count = 2; m.parent_rates[0] = 500000000; m.parent_rates[1] = 100;
        }
      if (variant == 1) { m.stall = true; m.frozen = true; }
      if (variant == 2) { m.registers[2]++; }
      assert(bcm2711_spi_transfer(&ctl, &t, 1000, &r) < 0);
      assert(r.frequency_is_ceiling && !r.actual_frequency && r.frequency_ceiling == 10000000);
      if (ctl.fault) { assert(!bcm2711_spi_recover(&ctl)); }
      restored(&m, &ctl); assert(!bcm2711_spi_uninitialize(&ctl)); scenarios++;
    }
  struct model_s m; struct bcm2711_spi_s ctl = {0};
  struct bcm2711_spi_ops_s ops = setup(&m);
  assert(bcm2711_spi_initialize_ceiling(&ctl, &ops, 0, 1000) == -EINVAL);
  assert(!ctl.identity && !m.operations); scenarios++;
}

int main(void)
{
  for (unsigned int clock = 0; clock < 2; clock++)
    {
      ceiling_mode = clock != 0;
      normal();invalid();admission();faults();limits();uncertain_stop();
    }
  variable_parent();
  printf("BCM2711 normal SPI core passed: %u scenarios, modes/CS, FIFO boundaries, "
         "in-place/dummy/discard, fixed/ceiling clock rounding, half-cycle parent changes, MMIO faults, finite "
         "deadlines, no replay, stopped restore and retained fault recovery.\n",scenarios);
  return 0;
}
