/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sinxos/arch/irq.h"
#include "drivers/mailbox/bcm2835_mailbox.h"
#include "bsp/arm64/raspi4b/src/raspi4b_framebuffer_bus.h"
#include "sinxos/libs/mutex.h"

#define MBOX 0xfe00b880u
#define DMABUS 0xc0100000u
#define EMPTY (1u<<30)
#define OK (1u<<31)
struct event_s { unsigned int code; };
enum { EV_ACQUIRE=1, EV_CONFIG, EV_GEOMETRY, EV_RELEASE_FB, EV_MAP,
       EV_FLUSH, EV_UNMAP, EV_RELEASE_DISPLAY };
struct fixture_s
{
  struct raspi4b_framebuffer_bus_s bus;
  struct raspi4b_framebuffer_bus_config_s config;
  uint8_t memory[160];
  uint8_t *mapped_memory;
  struct bcm2835_framebuffer_info_s last_info;
  unsigned int events[32], event_count;
  unsigned int flush_calls, flush_length;
  uintptr_t flush_start;
  unsigned int acquire_calls, release_calls, map_calls, unmap_calls;
  bool display_held, mapped, release_id_fail, unmap_fail, release_positive;
  bool acquire_positive;
  int acquire_fail;
  bool configure_fail, geometry_fail, release_fail, interrupt;
};
static struct fixture_s *current;
static bool submitted, response_read;

static void event(unsigned code)
{assert(current->event_count<32);current->events[current->event_count++]=code;}
int nxmutex_lock(mutex_t *m){(void)m;return 0;}
int nxmutex_unlock(mutex_t *m){(void)m;return 0;}
size_t up_get_dcache_linesize(void){return 64;}
void up_flush_dcache(uintptr_t s,uintptr_t e)
{assert(s==bcm2835_mailbox_buffer_address()&&e-s==BCM2835_MAILBOX_BUFFER_SIZE&&!submitted);}
void up_invalidate_dcache(uintptr_t s,uintptr_t e)
{assert(s==bcm2835_mailbox_buffer_address()&&e-s==BCM2835_MAILBOX_BUFFER_SIZE&&response_read);}
void up_udelay(unsigned us){assert(us==10);}
bool up_interrupt_context(void){return current!=NULL&&current->interrupt;}
uint32_t getreg32(unsigned long a)
{
  if(a==MBOX+0x18)return submitted?0:EMPTY;
  if(a==MBOX+0x38)return 0;
  assert(a==MBOX&&submitted);submitted=false;response_read=true;return DMABUS+8;
}
void putreg32(uint32_t value,unsigned long a)
{
  uint32_t *b=(uint32_t *)bcm2835_mailbox_buffer_address();
  assert(a==MBOX+0x20&&value==DMABUS+8&&!submitted);submitted=true;response_read=false;
  if(b[2]==0x48003)
    {
      assert(b[0]==120&&b[5]==5&&b[6]==3&&b[10]==5&&b[11]==3&&b[15]==32&&
             b[19]==1&&b[23]==2&&b[27]==4096);
      event(EV_CONFIG);b[1]=current->configure_fail?0:OK;
      b[4]=b[9]=OK|8;b[14]=b[18]=b[22]=OK|4;b[26]=OK|8;
      b[27]=0xc1000000;b[28]=96;return;
    }
  if(b[2]==0x40008)
    {
      assert(b[0]==48&&b[2]==0x40008&&b[6]==0x40009);
      event(EV_GEOMETRY);b[1]=current->geometry_fail?0:OK;b[4]=OK|4;b[5]=28;
      b[8]=OK|8;b[9]=b[10]=0;return;
    }
  assert(b[2]==0x48001&&b[0]==24&&b[3]==0&&b[4]==0);
  event(EV_RELEASE_FB);b[1]=current->release_fail?0:OK;b[4]=OK;
}

static int p_acquire(void *ctx,const struct bcm2835_framebuffer_config_s *c,
                     bool adopt)
{
  struct fixture_s *f=ctx;assert(f==current&&c&&!adopt&&!f->display_held);f->acquire_calls++;event(EV_ACQUIRE);
  if(f->acquire_fail==1)return -EIO;
  f->display_held=true;
  if(f->acquire_fail==2)return -EIO;
  return f->acquire_positive?1:0;
}
static void test_flush(void *ctx,uintptr_t s,size_t len)
{struct fixture_s *f=ctx;assert(f==current&&f->display_held&&f->mapped);event(EV_FLUSH);f->flush_calls++;f->flush_start=s;f->flush_length=len;}
static int p_map(void *ctx,const struct bcm2835_framebuffer_info_s *info,uint8_t **memory,
                 struct bcm2835_framebuffer_flush_s *flush)
{
  struct fixture_s *f=ctx;assert(f==current&&f->display_held&&memory&&flush);
  f->map_calls++;event(EV_MAP);f->last_info=*info;
  if(f->acquire_fail==3)return -EIO;
  if(f->acquire_fail==4){*memory=NULL;flush->flush=NULL;return 0;}
  *memory=f->memory;f->mapped_memory=*memory;flush->flush=NULL;flush->context=NULL;
  if(f->acquire_fail==5)return 0; /* valid memory, missing flush */
  flush->flush=test_flush;flush->context=f;
  if(f->acquire_fail==6){f->mapped=true;return -EIO;} /* violating provider */
  if(f->acquire_fail==7){*memory=f->memory+1;}
  f->mapped_memory=*memory;
  f->mapped=true;return 0;
}
static int p_unmap(void *ctx,const struct bcm2835_framebuffer_info_s *info,uint8_t *memory)
{
  struct fixture_s *f=ctx;assert(f==current&&info&&memory==f->mapped_memory);f->unmap_calls++;event(EV_UNMAP);
  if(f->unmap_fail){f->unmap_fail=false;return -EIO;}
  f->mapped=false;return 0;
}
static int p_release(void *ctx)
{
  struct fixture_s *f=ctx;assert(f==current);f->release_calls++;event(EV_RELEASE_DISPLAY);
  if(!f->display_held)return 0;
  if(f->release_id_fail){f->release_id_fail=false;return -EIO;}
  if(f->release_positive)return 1;
  f->display_held=false;return 0;
}
static void setup(struct fixture_s *f)
{
  memset(f,0,sizeof(*f));current=f;submitted=false;response_read=false;
  f->config=(struct raspi4b_framebuffer_bus_config_s){
    .mailbox_base=MBOX,.mailbox_bus_address=DMABUS,
    .framebuffer={.physical_width=5,.physical_height=3,.virtual_width=5,.virtual_height=3,
      .pixel_order=BCM2835_FRAMEBUFFER_RGB,.alpha_mode=BCM2835_FRAMEBUFFER_ALPHA_IGNORED,
      .alignment=4096,.maximum_bytes=96},
    .platform={p_acquire,p_map,p_unmap,p_release,f}};
}
static void closed(struct fixture_s *f)
{assert(!f->bus.identity&&!f->display_held&&!f->mapped&&!f->bus.ready);}
static void open_ok(struct fixture_s *f)
{assert(!raspi4b_framebuffer_open(&f->bus,&f->config));assert(f->bus.ready&&f->display_held&&f->mapped);}

static void normal(void)
{
  struct fixture_s f;setup(&f);open_ok(&f);
  assert(f.event_count==4&&f.events[0]==EV_ACQUIRE&&f.events[1]==EV_CONFIG&&
         f.events[2]==EV_GEOMETRY&&f.events[3]==EV_MAP);
  struct bcm2835_framebuffer_surface_s *s=NULL;struct bcm2835_framebuffer_info_s info;
  assert(!raspi4b_framebuffer_get_surface(&f.bus,&s)&&s==&f.bus.surface&&s->active);
  assert(!raspi4b_framebuffer_get_info(&f.bus,&info)&&info.bus_address==0xc1000000&&
         info.size_bytes==96&&info.pitch_bytes==28);
  void *identity=f.bus.identity;
  assert(raspi4b_framebuffer_get_surface(&f.bus,
    (struct bcm2835_framebuffer_surface_s **)&f.bus.identity)==-EINVAL&&
    f.bus.identity==identity);
  assert(raspi4b_framebuffer_get_info(&f.bus,
    (struct bcm2835_framebuffer_info_s *)&f.bus.surface)==-EINVAL);
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EBUSY&&
         f.acquire_calls==1&&f.release_calls==0);
  assert(!bcm2835_framebuffer_surface_write_pixel(s,4,2,0x1234));
  assert(!bcm2835_framebuffer_surface_flush_rect(s,4,2,1,1));
  assert(f.flush_calls==1&&f.flush_start==(uintptr_t)f.memory+72&&f.flush_length==4);
  f.interrupt=true;
  assert(raspi4b_framebuffer_close(&f.bus)==-EPERM&&f.bus.ready&&f.display_held);
  f.interrupt=false;
  assert(!raspi4b_framebuffer_close(&f.bus));closed(&f);
  assert(f.flush_calls==2&&f.flush_length==96);
  unsigned n=f.event_count;assert(f.events[n-4]==EV_FLUSH&&f.events[n-3]==EV_RELEASE_FB&&
         f.events[n-2]==EV_UNMAP&&f.events[n-1]==EV_RELEASE_DISPLAY);
  assert(raspi4b_framebuffer_get_surface(&f.bus,&s)==-EINVAL);
}

static void failures(void)
{
  struct fixture_s f;
  setup(&f);f.config.framebuffer.physical_width=0;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EINVAL);
  assert(!f.bus.identity&&f.acquire_calls==0&&f.event_count==0);

  setup(&f);assert(raspi4b_framebuffer_open(NULL,&f.config)==-EINVAL);
  assert(raspi4b_framebuffer_open(&f.bus,NULL)==-EINVAL);
  assert(raspi4b_framebuffer_open(&f.bus,
    (const struct raspi4b_framebuffer_bus_config_s *)&f.bus)==-EINVAL);
  for(unsigned i=0;i<4;i++)
    {
      struct raspi4b_framebuffer_bus_config_s b=f.config;
      if(i==0)b.platform.acquire_display=NULL;
      if(i==1)b.platform.map=NULL;
      if(i==2)b.platform.unmap=NULL;
      if(i==3)b.platform.release_display=NULL;
      assert(raspi4b_framebuffer_open(&f.bus,&b)==-EINVAL);
      assert(!f.bus.identity&&!f.acquire_calls&&!f.release_calls);
    }

  setup(&f);f.acquire_fail=1;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EIO);
  assert(f.acquire_calls==1&&f.release_calls==1&&!f.map_calls);closed(&f);

  setup(&f);f.acquire_positive=true;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EIO);
  assert(f.acquire_calls==1&&f.release_calls==1&&!f.map_calls);closed(&f);

  setup(&f);f.acquire_fail=2;assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EIO);
  assert(f.acquire_calls==1&&f.release_calls==1&&!f.map_calls);closed(&f);

  setup(&f);f.interrupt=true;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EPERM);
  assert(!f.acquire_calls&&!f.release_calls&&f.event_count==0);

  setup(&f);f.acquire_fail=2;f.release_id_fail=true;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EUCLEAN);
  assert(f.bus.identity&&f.bus.fault&&f.display_held&&f.bus.display_started);
  assert(!raspi4b_framebuffer_recover_close(&f.bus));closed(&f);

  setup(&f);f.configure_fail=true;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EIO);
  assert(f.event_count==4&&f.events[0]==EV_ACQUIRE&&f.events[1]==EV_CONFIG&&
         f.events[2]==EV_RELEASE_FB&&f.events[3]==EV_RELEASE_DISPLAY);closed(&f);

  setup(&f);f.configure_fail=true;f.release_fail=true;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EUCLEAN);
  assert(f.bus.fault&&f.display_held&&f.bus.firmware_active&&!f.mapped);
  f.release_fail=false;
  assert(!raspi4b_framebuffer_recover_close(&f.bus));closed(&f);

  setup(&f);f.geometry_fail=true;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EIO);
  assert(f.events[2]==EV_GEOMETRY&&f.events[3]==EV_RELEASE_FB&&
         f.events[4]==EV_RELEASE_DISPLAY);closed(&f);

  setup(&f);f.acquire_fail=3;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EIO);
  assert(f.map_calls==1&&f.unmap_calls==0&&f.release_calls==1);closed(&f);

  setup(&f);f.acquire_fail=4;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EINVAL&&f.release_calls==1);closed(&f);

  setup(&f);f.acquire_fail=5;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EINVAL);
  assert(f.map_calls==1&&f.unmap_calls==1&&f.release_calls==1);closed(&f);

  setup(&f);f.acquire_fail=6;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EIO);
  assert(f.unmap_calls==1&&f.release_calls==1);closed(&f);

  setup(&f);f.acquire_fail=7;
  assert(raspi4b_framebuffer_open(&f.bus,&f.config)==-EINVAL);
  assert(f.map_calls==1&&f.unmap_calls==1&&f.release_calls==1);closed(&f);

  setup(&f);open_ok(&f);f.release_fail=true;
  assert(raspi4b_framebuffer_close(&f.bus)==-EUCLEAN);
  unsigned flushes=f.flush_calls;
  assert(f.bus.fault&&f.display_held&&f.mapped&&f.bus.mapped&&
         f.bus.firmware_active&&!f.bus.surface.active&&
         f.flush_calls==flushes&&f.unmap_calls==0);
  f.release_fail=false;
  assert(!raspi4b_framebuffer_recover_close(&f.bus));closed(&f);
  unsigned n=f.event_count;
  assert(f.flush_calls==flushes&&f.events[n-3]==EV_RELEASE_FB&&
         f.events[n-2]==EV_UNMAP&&f.events[n-1]==EV_RELEASE_DISPLAY);

  setup(&f);open_ok(&f);f.release_id_fail=true;
  assert(raspi4b_framebuffer_close(&f.bus)==-EUCLEAN);
  assert(f.bus.fault&&f.display_held&&!f.mapped&&!f.bus.firmware_active&&
         f.bus.display_started);
  assert(!raspi4b_framebuffer_recover_close(&f.bus));closed(&f);

  setup(&f);open_ok(&f);f.unmap_fail=true;
  struct bcm2835_framebuffer_surface_s *s;assert(!raspi4b_framebuffer_get_surface(&f.bus,&s));
  assert(raspi4b_framebuffer_close(&f.bus)==-EUCLEAN);
  assert(f.bus.fault&&f.display_held&&f.mapped&&f.bus.mapped&&
         !f.bus.firmware_active&&f.unmap_calls==1);
  assert(raspi4b_framebuffer_get_surface(&f.bus,&s)==-EUCLEAN);
  struct bcm2835_framebuffer_info_s info;
  assert(raspi4b_framebuffer_get_info(&f.bus,&info)==-EUCLEAN);
  f.interrupt=true;
  assert(raspi4b_framebuffer_recover_close(&f.bus)==-EPERM&&f.unmap_calls==1);
  f.interrupt=false;
  assert(!raspi4b_framebuffer_recover_close(&f.bus));closed(&f);

  setup(&f);open_ok(&f);f.release_positive=true;
  assert(raspi4b_framebuffer_close(&f.bus)==-EUCLEAN);
  assert(f.bus.fault&&f.display_held&&!f.mapped&&!f.bus.firmware_active);
  f.release_positive=false;assert(!raspi4b_framebuffer_recover_close(&f.bus));closed(&f);
}

int main(void)
{
  normal();failures();
  puts("Framebuffer board lifecycle passed: mailbox configure, reservation/map, surface flush, ordered close and retained faults.");
  return 0;
}
