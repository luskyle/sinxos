/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <stdlib.h>
#include "spi_model.h"
#include "drivers/spi/bcm2711_spi_master.h"

struct fixture_s
{
  struct model_s model;
  struct bcm2711_spi_ops_s io;
  struct bcm2711_spi_master_s master;
  struct bcm2711_spi_master_config_s config;
  unsigned int lengths[16], controls[16], dividers[16];
  uint8_t wire[65535];
  size_t wire_count;
  unsigned int ended;
  unsigned int between_delay, clock_hook, positive_at;
  bool rollback_between;
  bool reenter;
  bool rollback_in_wait, freeze_in_wait;
};

static unsigned int cases, held, scheduled, allocations, live;
static unsigned int fail_allocation, allocation_delay;
static int init_error, lock_error, unlock_error, destroy_error;
static bool interrupt, late_waiter, released_unlock;
static struct fixture_s *current;

static bool ceiling_mode;
static int initialize_master(struct bcm2711_spi_master_s *m,
                              const struct bcm2711_spi_master_config_s *c)
{
  return ceiling_mode ? bcm2711_spi_master_initialize_ceiling(m, c) :
                        bcm2711_spi_master_initialize(m, c);
}

bool up_interrupt_context(void) { return interrupt; }
int sched_lock(void) { assert(!scheduled);scheduled++;return 0; }
int sched_unlock(void) { assert(scheduled==1);scheduled--;return 0; }
bool nxmutex_is_hold(mutex_t *mutex) { return mutex->held; }
int nxmutex_init(mutex_t *mutex)
{
  assert(!mutex->initialized);
  if(init_error) {return init_error;}
  mutex->initialized=true;return 0;
}
int nxmutex_timedlock(mutex_t *mutex,unsigned int ms)
{
  assert(mutex->initialized && ms && ms<=1000 && !scheduled);
  if(lock_error) {return lock_error;}
  assert(!mutex->held && !held);mutex->held=true;held++;
  if(late_waiter) {current->master.lock_fault=true;late_waiter=false;}
  return 0;
}
int nxmutex_unlock(mutex_t *mutex)
{
  assert(mutex->initialized && mutex->held && held==1 && scheduled==1);
  if(unlock_error && !released_unlock) {return unlock_error;}
  mutex->held=false;held--;
  return unlock_error;
}
int nxmutex_destroy(mutex_t *mutex)
{
  assert(mutex->initialized && !mutex->held && !held && !scheduled);
  if(destroy_error) {return destroy_error;}
  mutex->initialized=false;return 0;
}
void *kmm_malloc(size_t size)
{
  assert(held==1 && size && size<=65535);allocations++;
  current->model.now+=allocation_delay;
  if(allocations==fail_allocation) {return NULL;}
  void *p=malloc(size);assert(p);live++;return p;
}
void kmm_free(void *p) {assert(held==1 && p && live);live--;free(p);}

static int master_read(void *arg,unsigned int offset,uint32_t *value)
{
  struct fixture_s *f=arg;
  assert(!f->master.ready || held==1);
  int ret=f->io.read(f->io.context,offset,value);
  if(offset==0x14 && f->ended==1)
    {
      f->model.now+=f->between_delay;f->between_delay=0;
      if(f->rollback_between) {f->clock_hook=1;f->rollback_between=false;}
    }
  return f->model.operations==f->positive_at?1:ret;
}
static int master_write(void *arg,unsigned int offset,uint32_t value)
{
  struct fixture_s *f=arg;struct model_s *m=&f->model;assert(held==1);
  bool was=(m->registers[0]&0x80)!=0;
  if(offset==0 && !was && (value&0x80))
    {
      assert(m->starts<16);
      m->expected_length=f->lengths[m->starts];
      m->expected_control=f->controls[m->starts];
      m->expected_divider=f->dividers[m->starts];
    }
  int ret=f->io.write(f->io.context,offset,value);
  if(offset==0 && was && !(m->registers[0]&0x80))
    {
      assert(f->wire_count+m->clocks<=sizeof(f->wire));
      memcpy(f->wire+f->wire_count,m->sent,m->clocks);
      f->wire_count+=m->clocks;f->ended++;
    }
  return m->operations==f->positive_at?1:ret;
}
static void master_barrier(void *arg)
{struct fixture_s *f=arg;f->io.barrier(f->io.context);}
static uint64_t master_now(void *arg)
{
  struct fixture_s *f=arg;uint64_t now=f->io.now_us(f->io.context);
  if(f->clock_hook==1) {f->clock_hook=2;}
  else if(f->clock_hook==2) {f->clock_hook=3;f->model.now-=2;now-=2;}
  return now;
}
static void master_relax(void *arg)
{
  struct fixture_s *f=arg;
  if(f->reenter)
    {
      f->reenter=false;unsigned int ops=f->model.operations;
      assert(bcm2711_spi_master_transfer(&f->master,NULL)==-EDEADLK);
      assert(bcm2711_spi_master_uninitialize(&f->master)==-EDEADLK);
      assert(bcm2711_spi_master_recover(&f->master)==-EDEADLK);
      assert(f->model.operations==ops);
    }
  if (f->ended == 1u && !(f->model.registers[0] & 0x80u) &&
      (f->rollback_in_wait || f->freeze_in_wait))
    {
      if (f->rollback_in_wait)
        {
          f->model.now -= 10u;
        }
      if (f->freeze_in_wait)
        {
          f->model.frozen = true;
        }
      f->rollback_in_wait = f->freeze_in_wait = false;
    }
  f->io.relax(f->io.context);
}
static void fixture(struct fixture_s *f)
{
  assert(!held && !live && !scheduled);
  init_error=lock_error=unlock_error=destroy_error=0;
  fail_allocation=allocations=allocation_delay=0;
  interrupt=late_waiter=released_unlock=false;
  memset(f,0,sizeof(*f));f->io=setup(&f->model);current=f;
  for(unsigned int i=0;i<16;i++) {f->lengths[i]=1;f->dividers[i]=26;}
  f->config=(struct bcm2711_spi_master_config_s)
    {.ops={master_read,master_write,master_barrier,master_now,master_relax,f},
     .devices={{0x23450007,10000000,0,0},{0xabcdef03,5000000,1,3}},
     .device_count=2,.parent_hz=250000000,.poll_limit=1000000,
     .timeout_us=1000000,.mutex_timeout_ms=100};
}
static void initialize(struct fixture_s *f)
{
  assert(!initialize_master(&f->master,&f->config));
  assert(f->master.identity==&f->master && f->master.ready && !f->model.writes);
  assert(f->master.core.parent_is_ceiling == ceiling_mode);
}
static void finish(struct fixture_s *f)
{
  assert(!held && !scheduled && !live && !f->master.core.active);
  assert(!f->model.tx_count && !f->model.rx_count);
  assert(!memcmp(f->model.registers,f->model.original,sizeof(f->model.original)));
  assert(!bcm2711_spi_master_uninitialize(&f->master));
  assert(!f->master.identity && !f->master.mutex_ready);
}
static struct spi_sequence_s sequence(struct spi_trans_s *trans,unsigned int n)
{
  return (struct spi_sequence_s){.dev=0x23450007,.mode=0,.nbits=8,
    .ntrans=n,.frequency=10000000,.trans=trans};
}

static void groups(void)
{
  const unsigned int lengths[]={1,63,64,65,257,4096};
  for(unsigned int mode=0;mode<4;mode++)
    for(unsigned int cs=0;cs<2;cs++)
      for(unsigned int split=0;split<4;split++)
        for(unsigned int l=0;l<sizeof(lengths)/sizeof(lengths[0]);l++)
          {
            struct fixture_s f;fixture(&f);
            f.config.devices[0].mode=mode;f.config.devices[0].chip_select=cs;
            f.config.devices[1].chip_select=cs^1;
            initialize(&f);
            static uint8_t tx[4096],a[4096],b[4096],c[4096];
            unsigned int n=lengths[l];
            for(unsigned int i=0;i<n;i++) {tx[i]=i*19+3;a[i]=b[i]=c[i]=0x66;}
            struct spi_trans_s t[]=
              {{.deselect=(split&1)!=0,.nwords=n,.txbuffer=tx,.rxbuffer=a},
               {.deselect=(split&2)!=0,.nwords=n,.txbuffer=NULL,.rxbuffer=b},
               {.deselect=true,.nwords=n,.txbuffer=tx,.rxbuffer=c}};
            struct spi_sequence_s s=sequence(t,3);s.mode=mode;
            unsigned int g=0,run=0;
            for(unsigned int i=0;i<3;i++)
              {run+=n;if(t[i].deselect) {f.lengths[g]=run;f.controls[g]=cs|mode*4;g++;run=0;}}
            f.reenter=true;
            assert(!bcm2711_spi_master_transfer(&f.master,&s));
            assert(f.master.last.completed_groups==g &&
                   f.master.last.completed_transfers==3 && f.master.last.tx_bytes==3*n &&
                   f.master.last.rx_bytes==3*n && f.model.starts==g &&
                   f.model.stops==g && f.ended==g && f.wire_count==3*n &&
                   allocations==2 && !live && !f.master.error);
            assert(f.master.last.group.frequency_is_ceiling == ceiling_mode &&
                   f.master.last.group.actual_frequency == (ceiling_mode ? 0 : 250000000 / 26));
            unsigned int offset=0;
            for(unsigned int i=0;i<3;i++)
              {
                uint8_t *rx=i==0?a:i==1?b:c;
                for(unsigned int j=0;j<n;j++)
                  {assert(rx[j]==source(offset+j));assert(f.wire[i*n+j]==(i==1?255:tx[j]));}
                offset=t[i].deselect?0:offset+n;
              }
            finish(&f);cases++;
          }
}

static void aliases(void)
{
  struct fixture_s f;fixture(&f);initialize(&f);
  uint8_t buffer[32],original[32];for(unsigned int i=0;i<32;i++) {buffer[i]=i+9;}
  memcpy(original,buffer,32);
  struct spi_trans_s t[]=
    {{.deselect=true,.nwords=8,.txbuffer=buffer,.rxbuffer=buffer+1},
     {.deselect=true,.nwords=8,.txbuffer=buffer+1,.rxbuffer=buffer+4},
     {.deselect=true,.nwords=8,.txbuffer=buffer+4,.rxbuffer=buffer+4}};
  struct spi_sequence_s s=sequence(t,3);
  for(unsigned int i=0;i<3;i++) {f.lengths[i]=8;}
  assert(!bcm2711_spi_master_transfer(&f.master,&s));
  assert(!memcmp(f.wire,original,8) && !memcmp(f.wire+8,original+1,8) &&
         !memcmp(f.wire+16,original+4,8)); /* Snapshot all TX before first RX. */
  for(unsigned int i=0;i<8;i++) {assert(buffer[4+i]==source(i));}
  finish(&f);cases++;

  fixture(&f);initialize(&f);t[0].deselect=false;t[1].deselect=false;
  t[0].txbuffer=NULL;t[0].rxbuffer=buffer;
  t[1].txbuffer=NULL;t[1].rxbuffer=NULL;
  t[2].txbuffer=NULL;t[2].rxbuffer=buffer;
  f.lengths[0]=24;
  assert(!bcm2711_spi_master_transfer(&f.master,&s));
  for(unsigned int i=0;i<24;i++) {assert(f.wire[i]==255);}
  for(unsigned int i=0;i<8;i++) {assert(buffer[i]==source(16+i));}
  finish(&f);cases++;
}

static void limits(void)
{
  struct fixture_s f;fixture(&f);initialize(&f);
  static uint8_t data[65535];
  struct spi_trans_s t[16]={0};
  for(unsigned int i=0;i<16;i++)
    {t[i]=(struct spi_trans_s){.nwords=i==15?4095:4096,.rxbuffer=data+i*4096,.deselect=i==15};}
  struct spi_sequence_s s=sequence(t,16);f.lengths[0]=65535;
  assert(!bcm2711_spi_master_transfer(&f.master,&s));
  for(unsigned int i=0;i<65535;i++) {assert(data[i]==source(i));}
  assert(f.model.starts==1 && f.master.last.completed_transfers==16);
  finish(&f);cases++;

  fixture(&f);initialize(&f);s.ntrans=1;s.dev=0xabcdef03;s.mode=3;s.frequency=5000000;
  t[0]=(struct spi_trans_s){.nwords=1,.deselect=true};
  f.controls[0]=13;f.dividers[0]=50;
  assert(!bcm2711_spi_master_transfer(&f.master,&s));finish(&f);cases++;
}

static void invalid(void)
{
  for(unsigned int v=0;v<30;v++)
    {
      struct fixture_s f;fixture(&f);initialize(&f);uint8_t b[4];
      struct spi_trans_s t[]={{.nwords=1,.deselect=true,.txbuffer=b,.rxbuffer=b},
        {.nwords=1,.deselect=true}};
      struct spi_sequence_s s=sequence(t,2);int expected=-EINVAL;
      const struct spi_sequence_s *p=&s;
      switch(v)
        {
          case 0:p=NULL;break;
          case 1:s.ntrans=0;break;
          case 2:s.ntrans=17;expected=-E2BIG;break;
          case 3:s.trans=NULL;break;
          case 4:s.nbits=16;expected=-ENOTSUP;break;
          case 5:s.mode=4;expected=-ENOTSUP;break;
          case 6:s.mode=1;expected=-ENOTSUP;break;
          case 7:s.dev=7;expected=-ENODEV;break;
          case 8:s.frequency=0;break;
          case 9:s.frequency=10000001;expected=-ERANGE;break;
          case 10:s.frequency=1;expected=-ERANGE;break;
          case 11:t[1].nwords=0;break;
          case 12:t[1].nwords=65535;expected=-E2BIG;break;
          case 13:t[1].nwords=65536;expected=-E2BIG;break;
          case 14:t[0].deselect=false;t[0].delay=1;expected=-ENOTSUP;break;
          case 15:t[1].deselect=false;expected=-ENOTSUP;break;
          case 16:t[1].txbuffer=(void *)UINTPTR_MAX;expected=-EOVERFLOW;break;
          case 17:t[1].rxbuffer=(void *)UINTPTR_MAX;expected=-EOVERFLOW;break;
          case 18:s.trans=(void *)(UINTPTR_MAX-4);expected=-EOVERFLOW;break;
          case 19:t[1].rxbuffer=&s;break;
          case 20:t[1].rxbuffer=&t[0];break;
          case 21:t[1].rxbuffer=&f.master;break;
          case 22:t[1].txbuffer=&f.master;break;
          case 23:p=(void *)&f.master;break;
          case 24:s.trans=(void *)&f.master;break;
          case 25:p=(void *)UINTPTR_MAX;break;
#ifdef CONFIG_SPI_DELAY_CONTROL
          case 26:s.a=1;expected=-ENOTSUP;break;
          case 27:s.i=1;expected=-ENOTSUP;break;
#endif
#ifdef CONFIG_SPI_HWFEATURES
          case 28:t[1].hwfeat=1;expected=-ENOTSUP;break;
#endif
#ifdef CONFIG_SPI_CMDDATA
          case 29:t[1].cmd=true;expected=-ENOTSUP;break;
#endif
          default:finish(&f);continue;
        }
      unsigned int before=f.model.operations;
      assert(bcm2711_spi_master_transfer(&f.master,p)==expected);
      assert(f.model.operations==before && !f.model.writes && !allocations && !live);
      finish(&f);cases++;
    }
}

static void resource_errors(void)
{
  for(unsigned int v=0;v<18;v++)
    {
      struct fixture_s f;fixture(&f);initialize(&f);
      uint8_t b[8];memset(b,0x66,sizeof(b));
      struct spi_trans_s t={.nwords=5,.deselect=true,.rxbuffer=b+1};
      struct spi_sequence_s s=sequence(&t,1);f.lengths[0]=5;int expected;
      if(v<2) {fail_allocation=v+1;expected=-ENOMEM;}
      else if(v==2) {lock_error=-ETIMEDOUT;expected=-ETIMEDOUT;}
      else if(v==3) {lock_error=1;expected=-EIO;}
      else if(v==4) {interrupt=true;expected=-EPERM;}
      else if(v==5) {allocation_delay=600000;expected=-ETIMEDOUT;}
      else if(v==6) {f.model.backwards_at=f.model.now_calls+2;expected=-EIO;}
      else if(v<9) {unlock_error=v==7?-EIO:1;expected=-EUCLEAN;}
      else if(v==9) {late_waiter=true;expected=-EUCLEAN;}
      else if(v==10) {unlock_error=-EIO;released_unlock=true;expected=-EUCLEAN;}
      else if(v==11) {f.model.registers[2]++;expected=-EUCLEAN;}
      else if(v==12) {f.model.stall=true;f.model.frozen=true;f.master.core.poll_limit=100;expected=-ETIMEDOUT;}
      else if(v==13) {f.model.no_done=true;expected=-ETIMEDOUT;}
      else if(v==14) {f.model.late_at=f.model.operations+12;expected=-ETIMEDOUT;}
      else if(v==15) {f.model.backwards_at=f.model.now_calls+20;expected=-EUCLEAN;}
      else {f.positive_at=f.model.operations+(v==16?1:6);expected=-EIO;}
      unsigned int before=f.model.operations;
      assert(bcm2711_spi_master_transfer(&f.master,&s)==expected);
      assert(!live && !scheduled && b[0]==0x66 && b[6]==0x66);
      if(v<=6 || v==9) {assert(f.model.operations==before && !f.model.writes);}
      if(v==14) {assert(!f.master.last.rx_bytes && b[1]==0x66);}
      if(f.master.lock_fault)
        {
          before=f.model.operations;unsigned int a=allocations;
          unlock_error=0;
          assert(bcm2711_spi_master_transfer(&f.master,&s)==-EUCLEAN);
          assert(bcm2711_spi_master_recover(&f.master)==-EUCLEAN);
          assert(bcm2711_spi_master_uninitialize(&f.master)==-EUCLEAN);
          assert(f.model.operations==before && allocations==a && f.master.identity);
          /* No software recovery: discard this isolated simulated OS/device. */
          held=0;cases++;continue;
        }
      interrupt=false;lock_error=0;allocation_delay=0;fail_allocation=0;
      if(f.master.core.fault)
        {assert(bcm2711_spi_master_uninitialize(&f.master)==-EUCLEAN);
         assert(!bcm2711_spi_master_recover(&f.master));}
      finish(&f);cases++;
    }
}

static unsigned int baseline(void)
{
  struct fixture_s f;fixture(&f);initialize(&f);f.lengths[0]=5;
  struct spi_trans_s t={.nwords=5,.deselect=true};
  struct spi_sequence_s s=sequence(&t,1);unsigned int before=f.model.operations;
  assert(!bcm2711_spi_master_transfer(&f.master,&s));
  unsigned int n=f.model.operations-before;finish(&f);return n;
}

static void delays(void)
{
  struct fixture_s f;
  uint8_t data = 0xa5;

  fixture(&f);
  initialize(&f);
  f.lengths[0] = 1u;
  struct spi_trans_s t =
    {.nwords = 1u, .rxbuffer = &data, .deselect = true, .delay = 250u};
  struct spi_sequence_s s = sequence(&t, 1u);
  uint64_t before = f.model.now;
  assert(bcm2711_spi_master_transfer(&f.master, &s) == 0);
  assert(f.model.now - before >= 250u);
  assert(f.master.last.completed_groups == 1u &&
         f.master.last.completed_transfers == 1u);
  finish(&f);
  cases++;

  fixture(&f);
  initialize(&f);
  f.lengths[0] = 1u;
  struct spi_trans_s group[] =
    {{.nwords = 1u, .deselect = false, .delay = 1u},
     {.nwords = 1u, .deselect = true}};
  struct spi_sequence_s grouped = sequence(group, 2u);
  assert(bcm2711_spi_master_transfer(&f.master, &grouped) == -ENOTSUP);
  assert(!f.model.writes && !f.model.starts);
  finish(&f);
  cases++;

  fixture(&f);
  initialize(&f);
  f.lengths[0] = 1u;
  f.rollback_in_wait = true;
  t.delay = 5u;
  assert(bcm2711_spi_master_transfer(&f.master, &s) == -EIO);
  assert(f.master.clock_fault && f.model.starts == 1u);
  finish(&f);
  cases++;

  fixture(&f);
  f.config.timeout_us = 200u;
  initialize(&f);
  f.lengths[0] = 1u;
  f.freeze_in_wait = true;
  t.delay = 5u;
  assert(bcm2711_spi_master_transfer(&f.master, &s) == -ETIMEDOUT);
  assert(f.model.frozen && f.master.last.completed_groups == 1u);
  f.model.frozen = false;
  finish(&f);
  cases++;

  fixture(&f);
  f.config.timeout_us = 200u;
  initialize(&f);
  f.lengths[0] = 1u;
  f.model.pace = 1000000u;
  before = f.model.now;
  t.delay = 5u;
  assert(bcm2711_spi_master_transfer(&f.master, &s) == -ETIMEDOUT);
  assert(f.model.now - before >= 1u && f.model.starts == 1u);
  assert(f.master.last.completed_groups == 0u);
  finish(&f);
  cases++;

  fixture(&f);
  f.config.timeout_us = 10u;
  initialize(&f);
  f.lengths[0] = 1u;
  t.delay = 11u;
  assert(bcm2711_spi_master_transfer(&f.master, &s) == -ETIMEDOUT);
  assert(!f.model.writes && !f.model.starts && !allocations && !live);
  finish(&f);
  cases++;
}

static void faults(void)
{
  unsigned int count=baseline();
  for(unsigned int effect=0;effect<2;effect++)
    for(unsigned int n=1;n<=count;n++)
      {
        struct fixture_s f;fixture(&f);initialize(&f);f.lengths[0]=5;
        uint8_t a[4],b[4];memset(a,0x66,sizeof(a));memset(b,0x66,sizeof(b));
        struct spi_trans_s t[]={{.nwords=2,.rxbuffer=a+1},
          {.nwords=3,.rxbuffer=b,.deselect=true}};
        struct spi_sequence_s s=sequence(t,2);
        f.model.fail_at=f.model.operations+n;f.model.effect=effect;
        assert(bcm2711_spi_master_transfer(&f.master,&s)<0);
        size_t bytes=f.master.last.rx_bytes;
        assert(bytes<=5 && !f.master.last.completed_transfers && f.model.starts<=1 && !live);
        for(unsigned int i=0;i<5;i++)
          {assert((i<2?a[i+1]:b[i-2])==(i<bytes?source(i):0x66));}
        assert(a[0]==0x66 && a[3]==0x66 && b[3]==0x66);
        if(f.master.core.fault)
          {
            unsigned int ops=f.model.operations;
            assert(bcm2711_spi_master_transfer(&f.master,&s)==-EUCLEAN);
            assert(bcm2711_spi_master_uninitialize(&f.master)==-EUCLEAN);
            assert(f.model.operations==ops && f.master.identity);
            assert(!bcm2711_spi_master_recover(&f.master));
          }
        finish(&f);cases++;
      }
  printf("SPI task sequence fault sweep: %u MMIO boundaries, two write effects.\n",count);
}

static void cross_group(void)
{
  unsigned int count=baseline()*2;
  for(unsigned int effect=0;effect<2;effect++)
    for(unsigned int n=1;n<=count;n++)
      {
        struct fixture_s f;fixture(&f);initialize(&f);
        f.lengths[0]=f.lengths[1]=5;
        uint8_t a[5],b[5];memset(a,0x66,5);memset(b,0x66,5);
        struct spi_trans_s t[]={{.nwords=5,.rxbuffer=a,.deselect=true},
          {.nwords=5,.rxbuffer=b,.deselect=true}};
        struct spi_sequence_s s=sequence(t,2);
        f.model.fail_at=f.model.operations+n;f.model.effect=effect;
        assert(bcm2711_spi_master_transfer(&f.master,&s)<0);
        size_t first=f.master.last.completed_groups?5:f.master.last.rx_bytes;
        size_t second=f.master.last.completed_groups?f.master.last.rx_bytes-5:0;
        assert(first<=5 && second<=5 && f.master.last.completed_groups<=1 &&
               f.master.last.completed_transfers==f.master.last.completed_groups &&
               f.model.starts<=2 && !live);
        for(unsigned int i=0;i<5;i++)
          {assert(a[i]==(i<first?source(i):0x66));assert(b[i]==(i<second?source(i):0x66));}
        if(f.master.core.fault) {assert(!bcm2711_spi_master_recover(&f.master));}
        finish(&f);cases++;
      }
  for(unsigned int v=0;v<2;v++)
    {
      struct fixture_s f;fixture(&f);f.config.timeout_us=200;initialize(&f);
      uint8_t a[3];memset(a,0x66,3);
      struct spi_trans_s t[]={{.nwords=1,.rxbuffer=a,.deselect=true},
        {.nwords=1,.rxbuffer=a+1,.deselect=true},
        {.nwords=1,.rxbuffer=a+2,.deselect=true}};
      struct spi_sequence_s s=sequence(t,3);
      if(v==0) {f.between_delay=350;}
      else {f.rollback_between=true;}
      assert(bcm2711_spi_master_transfer(&f.master,&s)==(v?-EIO:-ETIMEDOUT));
      assert(f.master.last.completed_groups==1 && f.master.last.completed_transfers==1 &&
             f.master.last.rx_bytes==1 && a[0]==source(0) && a[1]==0x66 && a[2]==0x66 &&
             f.model.starts==1 && f.model.stops==1 && !f.master.core.fault);
      finish(&f);cases++;
    }
}

static void lifetime(void)
{
  for(unsigned int v=0;v<16;v++)
    {
      struct fixture_s f;fixture(&f);int expected=-EINVAL;
      switch(v)
        {
          case 0:f.config.device_count=0;break;
          case 1:f.config.device_count=3;break;
          case 2:f.config.devices[1].id=f.config.devices[0].id;break;
          case 3:f.config.devices[1].chip_select=0;break;
          case 4:f.config.devices[0].mode=4;break;
          case 5:f.config.devices[0].maximum_frequency=0;break;
          case 6:f.config.timeout_us=0;break;
          case 7:f.config.mutex_timeout_ms=1001;break;
          case 8:f.config.poll_limit=31;break;
          case 9:f.config.ops.now_us=NULL;break;
          case 10:init_error=-EAGAIN;expected=-EAGAIN;break;
          case 11:init_error=1;expected=-EIO;break;
          case 12:interrupt=true;expected=-EPERM;break;
          case 13:f.model.fail_at=1;expected=-EIO;break;
          case 14:f.model.fail_at=1;destroy_error=-EIO;expected=-EUCLEAN;break;
          case 15:f.model.registers[0]|=0x80;expected=-EBUSY;break;
        }
      assert(initialize_master(&f.master,&f.config)==expected);
      assert(!f.model.writes && !f.master.ready);
      if(v==14)
        {
          assert(f.master.identity && f.master.mutex_ready && f.master.sync_error==-EIO);
          destroy_error=0;
          assert(bcm2711_spi_master_recover(&f.master)==-ENODEV);
          assert(!bcm2711_spi_master_uninitialize(&f.master) && !f.master.identity);
        }
      else {assert(!f.master.identity);}
      interrupt=false;cases++;
    }
  for(unsigned int v=0;v<2;v++)
    {
      struct fixture_s f;fixture(&f);initialize(&f);destroy_error=v?1:-EIO;
      assert(bcm2711_spi_master_uninitialize(&f.master)==-EIO);
      assert(f.master.identity && !f.master.ready && !f.master.core.identity);
      assert(bcm2711_spi_master_transfer(&f.master,NULL)==-ENODEV);
      destroy_error=0;assert(!bcm2711_spi_master_uninitialize(&f.master));cases++;
    }
  struct fixture_s f;fixture(&f);initialize(&f);
  struct bcm2711_spi_master_s copy=f.master;
  assert(bcm2711_spi_master_transfer(&copy,NULL)==-ENODEV);
  assert(initialize_master(&f.master,&f.config)==-EBUSY);
  assert(initialize_master(&f.master,(void *)&f.master)==-EINVAL);
  finish(&f);cases+=2;
  fixture(&f);initialize(&f);
  unsigned int ops=f.model.operations;
  assert(!bcm2711_spi_master_recover(&f.master) && f.model.operations==ops);
  f.model.fail_at=ops+1;
  assert(bcm2711_spi_master_uninitialize(&f.master)==-EIO);
  assert(f.master.identity && f.master.ready && f.master.core.fault);
  f.model.fail_at=f.model.operations+1;
  assert(bcm2711_spi_master_recover(&f.master)==-EUCLEAN);
  assert(f.master.identity && f.master.core.fault);
  assert(!bcm2711_spi_master_recover(&f.master));finish(&f);cases++;
}

static void variable_parent(void)
{
  struct fixture_s f; fixture(&f); f.config.parent_hz = 500000000; initialize(&f);
  f.model.parent_rate_count = 3;
  f.model.parent_rates[0] = 125000000; f.model.parent_rates[1] = 500000000;
  f.model.parent_rates[2] = 250000000;
  uint8_t bytes[66] = {0};
  struct spi_trans_s t[] =
    {{.rxbuffer = bytes, .nwords = 65, .deselect = true},
     {.rxbuffer = bytes + 65, .nwords = 1, .deselect = true}};
  struct spi_sequence_s s = sequence(t, 2);
  f.lengths[0] = 65; f.lengths[1] = 1; f.dividers[0] = f.dividers[1] = 50;
  assert(!bcm2711_spi_master_transfer(&f.master, &s));
  assert(f.master.last.completed_groups == 2 && f.model.parent_edges == 66 * 16 &&
         !f.master.last.group.actual_frequency && f.master.last.group.frequency_is_ceiling &&
         f.master.last.group.frequency_ceiling == 10000000);
  for (unsigned int i = 0; i < 65; i++) { assert(bytes[i] == source(i)); }
  assert(bytes[65] == source(0)); finish(&f); cases++;

  fixture(&f); f.config.parent_hz = 500000000; initialize(&f);
  f.model.parent_rate_count = 2;
  f.model.parent_rates[0] = 500000000; f.model.parent_rates[1] = 100;
  f.lengths[0] = 65; f.lengths[1] = 1; f.dividers[0] = f.dividers[1] = 50;
  memset(bytes, 0x66, sizeof(bytes));
  assert(bcm2711_spi_master_transfer(&f.master, &s) == -ETIMEDOUT);
  assert(f.model.starts == 1 && !f.master.last.completed_groups &&
         !f.master.last.rx_bytes && bytes[0] == 0x66 && bytes[65] == 0x66 &&
         f.master.last.group.frequency_is_ceiling && !f.master.last.group.actual_frequency);
  finish(&f); cases++;
}

int main(void)
{
  for (unsigned int clock = 0; clock < 2; clock++)
    {
      ceiling_mode = clock != 0; unsigned int before = cases;
      groups();aliases();limits();invalid();resource_errors();delays();faults();cross_group();lifetime();
      printf("SPI task %s-clock suite passed: %u cases.\n",
             ceiling_mode ? "ceiling" : "fixed", cases - before);
    }
  variable_parent();
  printf("SPI task sequence adapter passed: %u cases; real core/FIFO, continuous "
    "CS groups, whole-request preflight/TX snapshot, partial RX, errors, "
    "deadlines and retained controller/mutex faults.\n",cases);
}
