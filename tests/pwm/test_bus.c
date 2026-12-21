/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libfdt.h>
#include "sinxos/arch/irq.h"
#include "drivers/gpio/bcm2711_gpio_internal.h"
#include "bsp/arm64/raspi4b/src/raspi4b_pwm_bus.h"
#include "pwm_model.h"

#define PIN_WORDS (BCM2711_PINCTRL_SIZE / 4)
struct fixture_s
{
  struct pwm_model_s pwm;
  struct bcm2711_gpio_s gpio;
  struct bcm2711_pinctrl_s pinctrl;
  struct raspi4b_pwm_bus_s bus;
  struct raspi4b_pwm_bus_config_s config;
  uint32_t regs[PIN_WORDS], original_regs[PIN_WORDS];
  unsigned int pin_ops, pin_writes, pin_barriers;
  unsigned int acquire_calls, release_calls;
  uint32_t parent;
  int acquire_fail, release_fail;
  bool platform_held, acquire_positive, release_positive;
  bool pin_fail_write, pin_persistent, pin_effect, interrupt;
};
static struct fixture_s *current;
static bool locked;
static unsigned char fixture[262144], blob[262144];
irqstate_t spin_lock_irqsave(spinlock_t *l)
{assert(l==&g_bcm2711_gpio_lock&&!locked);locked=true;return 42;}
void spin_unlock_irqrestore(spinlock_t *l,irqstate_t f)
{assert(l==&g_bcm2711_gpio_lock&&f==42&&locked);locked=false;}
bool up_interrupt_context(void){return current!=NULL&&current->interrupt;}

static void configure(unsigned pin,unsigned fn,unsigned pull)
{
  struct fixture_s *f=current;unsigned s=(pin%10)*3,p=(pin%16)*2;
  f->regs[pin/10]=(f->regs[pin/10]&~(7u<<s))|(fn<<s);
  f->regs[0xe4/4+pin/16]=(f->regs[0xe4/4+pin/16]&~(3u<<p))|(pull<<p);
}

static int pin_read(void *ctx,unsigned off,uint32_t *v)
{
  struct fixture_s *f=ctx;assert(f==current&&locked&&off%4==0&&off<BCM2711_PINCTRL_SIZE);
  f->pin_ops++;*v=f->regs[off/4];return 0;
}
static int pin_write(void *ctx,unsigned off,uint32_t v)
{
  struct fixture_s *f=ctx;
  assert(f==current&&locked&&f->platform_held&&f->pwm.control==0);
  f->pin_writes++;
  bool fail=f->pin_fail_write;
  if(fail&&!f->pin_persistent)f->pin_fail_write=false;
  if(fail&&!f->pin_effect)return -EIO;
  assert(off<0x18||off>=0xe4);f->regs[off/4]=v;return fail?-EIO:0;
}
static void pin_barrier(void *ctx)
{struct fixture_s *f=ctx;assert(f==current&&locked);f->pin_barriers++;}
static int p_read(void *c,unsigned o,uint32_t *v)
{struct fixture_s *f=c;assert(f==current&&f->platform_held);return pwm_read(&f->pwm,o,v);}
static int p_write(void *c,unsigned o,uint32_t v)
{struct fixture_s *f=c;assert(f==current&&f->platform_held);return pwm_write(&f->pwm,o,v);}
static void p_barrier(void *c)
{struct fixture_s *f=c;assert(f==current&&f->platform_held);pwm_barrier(&f->pwm);}

static int platform_acquire(void *ctx,const struct raspi4b_pwm_resources_s *r,uint32_t *parent)
{
  struct fixture_s *f=ctx;assert(f==current&&r->clock_id==30&&parent!=NULL);
  f->acquire_calls++;
  if(f->acquire_fail==1)return -EIO;
  assert(!f->platform_held);f->platform_held=true;*parent=f->parent;
  if(f->acquire_fail==2)return -EIO;
  return f->acquire_positive?1:0;
}
static int platform_release(void *ctx)
{
  struct fixture_s *f=ctx;assert(f==current);f->release_calls++;
  if(!f->platform_held)return 0;
  if(f->release_fail){f->release_fail--;return -EIO;}
  if(f->release_positive)return 1;
  f->platform_held=false;return 0;
}

static void prepare_dtb(bool single)
{
  assert(!fdt_open_into(fixture,blob,sizeof(blob)));
  if(single)
    {
      int n=fdt_path_offset(blob,"/soc/gpio@7e200000/pwm0-route/pins-pwm");
      assert(n>=0);assert(!fdt_setprop(blob,n,"pins","gpio12",7));
    }
}
static void setup(struct fixture_s *f,bool single)
{
  memset(f,0,sizeof(*f));current=f;prepare_dtb(single);pwm_setup(&f->pwm);f->parent=50000000;
  for(unsigned i=0;i<PIN_WORDS;i++)f->regs[i]=0x55555555;
  for(unsigned p=12;p<=13;p++)configure(p,BCM2711_PIN_INPUT,BCM2711_PIN_PULL_NONE);
  memcpy(f->original_regs,f->regs,sizeof(f->regs));
  f->gpio.base=(void *)0xfe200000;f->gpio.size=sizeof(f->regs);
  struct bcm2711_pinctrl_ops_s ops={pin_read,pin_write,pin_barrier,f};
  assert(!bcm2711_pinctrl_initialize(&f->pinctrl,&f->gpio,&ops));
  f->config=(struct raspi4b_pwm_bus_config_s){
    .fdt=blob,.fdt_size=sizeof(blob),.instance=0,.mmio_base=0xfe20c000,.mmio_size=0x28,
    .io={p_read,p_write,p_barrier,f},.pinctrl=&f->pinctrl,
    .platform={platform_acquire,platform_release,f}};
  for(unsigned c=0;c<2;c++)f->config.original[c]=(struct bcm2711_pin_config_s)
    {.pin=12+c,.state={BCM2711_PIN_INPUT,BCM2711_PIN_PULL_NONE,false,false}};
}
static void init(struct fixture_s *f,bool ceiling)
{
  int r=ceiling?raspi4b_pwm_bus_initialize_ceiling(&f->bus,&f->config):
                raspi4b_pwm_bus_initialize(&f->bus,&f->config);
  assert(!r&&f->bus.ready&&f->bus.core.identity&&f->platform_held&&
         f->bus.pins.active&&f->bus.parent_is_ceiling==ceiling);
}
static void closed(struct fixture_s *f)
{
  assert(!f->platform_held&&!f->bus.identity&&!f->bus.pins.active&&f->gpio.claimed==0&&!locked);
  assert(!memcmp(f->regs,f->original_regs,sizeof(f->regs))&&f->pin_writes==f->pin_barriers);
}
static struct bcm2711_pwm_config_s cfg(void)
{
  return (struct bcm2711_pwm_config_s){{{10,3,true,true,false},{20,7,true,false,true}}};
}
static void normal(void)
{
  struct fixture_s f;struct bcm2711_pwm_config_s c=cfg();setup(&f,false);init(&f,false);
  assert(!raspi4b_pwm_bus_apply(&f.bus,&c));
  assert(f.pwm.control==0x911&&f.pwm.range[0]==10&&f.pwm.data[0]==3&&
         ((f.regs[1]>>6)&7)==4);
  assert(!raspi4b_pwm_bus_restore(&f.bus)&&f.pwm.control==0&&
         ((f.regs[1]>>6)&7)==4);
  assert(!raspi4b_pwm_bus_apply(&f.bus,&c));
  assert(!raspi4b_pwm_bus_close(&f.bus));closed(&f);

  setup(&f,false);init(&f,true);assert(!raspi4b_pwm_bus_apply(&f.bus,&c));
  assert(!raspi4b_pwm_bus_close(&f.bus));closed(&f);
}
static void constraints(void)
{
  struct fixture_s f;struct bcm2711_pwm_config_s c=cfg();setup(&f,true);init(&f,false);
  unsigned ops=f.pwm.operations;
  assert(raspi4b_pwm_bus_apply(&f.bus,&c)==-ENODEV);
  assert(f.pwm.operations==ops);
  c.channel[1].enabled=false;c.channel[1].range=1;
  assert(raspi4b_pwm_bus_apply(&f.bus,&c)==-EINVAL);
  assert(raspi4b_pwm_bus_apply(&f.bus,(void *)&f.bus)==-EINVAL);
  assert(raspi4b_pwm_bus_apply(NULL,&c)==-ENODEV);
  f.interrupt=true;assert(raspi4b_pwm_bus_apply(&f.bus,&c)==-EPERM);
  assert(raspi4b_pwm_bus_restore(&f.bus)==-EPERM);assert(raspi4b_pwm_bus_close(&f.bus)==-EPERM);
  f.interrupt=false;assert(raspi4b_pwm_bus_initialize(&f.bus,&f.config)==-EBUSY);
  assert(!raspi4b_pwm_bus_close(&f.bus));closed(&f);
}
static void invalid_config(void)
{
  struct fixture_s f;setup(&f,false);struct bcm2711_pinctrl_s badp={0};
  struct raspi4b_pwm_bus_config_s b=f.config;
  assert(raspi4b_pwm_bus_initialize(NULL,&b)==-EINVAL);
  assert(raspi4b_pwm_bus_initialize(&f.bus,NULL)==-EINVAL);
  assert(raspi4b_pwm_bus_initialize(&f.bus,(void *)&f.bus)==-EINVAL);
  for(unsigned i=0;i<13;i++)
    {
      b=f.config;
      if(i==0)b.platform.acquire=NULL;
      if(i==1)b.platform.release=NULL;
      if(i==2)b.pinctrl=NULL;
      if(i==3)b.pinctrl=&badp;
      if(i==4)b.io.read=NULL;
      if(i==5)b.io.write=NULL;
      if(i==6)b.io.barrier=NULL;
      if(i==7)b.mmio_base++;
      if(i==8)b.mmio_size--;
      if(i==9)b.original[0].pin++;
      if(i==10)b.original[1].state.function=8;
      if(i==11)b.original[1].state.pull=3;
      if(i==12)b.original[0].state.latch_known=false; /* output original unknown */
      if(i==12)b.original[0].state.function=BCM2711_PIN_OUTPUT;
      assert(raspi4b_pwm_bus_initialize(&f.bus,&b)<0);
      assert(!f.bus.identity&&f.acquire_calls==0&&f.pin_writes==0);
    }
  assert(!bcm2711_pinctrl_uninitialize(&f.pinctrl));
}
static void faults(void)
{
  struct fixture_s f;struct bcm2711_pwm_config_s c=cfg();
  setup(&f,false);f.acquire_fail=2;
  assert(raspi4b_pwm_bus_initialize(&f.bus,&f.config)==-EIO);
  assert(!f.bus.identity&&!f.platform_held&&f.release_calls==1);

  setup(&f,false);f.parent=0;assert(raspi4b_pwm_bus_initialize(&f.bus,&f.config)==-ERANGE);
  assert(!f.bus.identity&&f.release_calls==1);
  setup(&f,false);f.acquire_positive=true;
  assert(raspi4b_pwm_bus_initialize(&f.bus,&f.config)==-EIO);assert(f.release_calls==1);
  setup(&f,false);f.pwm.fail_at=1;
  assert(raspi4b_pwm_bus_initialize(&f.bus,&f.config)==-EIO);
  assert(!f.bus.identity&&f.pin_writes==0&&f.release_calls==1);

  setup(&f,false);f.pin_fail_write=true;
  assert(raspi4b_pwm_bus_initialize(&f.bus,&f.config)==-EIO);
  assert(!f.bus.identity&&!f.platform_held&&f.gpio.claimed==0);
  setup(&f,false);f.pin_fail_write=f.pin_persistent=f.pin_effect=true;
  assert(raspi4b_pwm_bus_initialize(&f.bus,&f.config)==-EUCLEAN);
  assert(f.bus.fault&&f.platform_held&&f.bus.pins.active);
  f.pin_fail_write=f.pin_persistent=f.pin_effect=false;
  assert(!raspi4b_pwm_bus_recover_close(&f.bus));closed(&f);

  setup(&f,false);init(&f,false);f.pin_fail_write=true;
  assert(raspi4b_pwm_bus_close(&f.bus)==-EUCLEAN);
  assert(f.bus.fault&&f.platform_held&&f.bus.pins.active&&f.bus.pins.fault&&
         !f.bus.core.identity);
  assert(!raspi4b_pwm_bus_recover_close(&f.bus));closed(&f);

  setup(&f,false);init(&f,false);f.release_positive=true;
  assert(raspi4b_pwm_bus_close(&f.bus)==-EUCLEAN);assert(f.platform_held&&f.bus.fault);
  f.release_positive=false;assert(!raspi4b_pwm_bus_recover_close(&f.bus));closed(&f);

  setup(&f,false);init(&f,false);configure(12,BCM2711_PIN_INPUT,BCM2711_PIN_PULL_NONE);
  unsigned pwm_ops=f.pwm.operations;
  assert(raspi4b_pwm_bus_apply(&f.bus,&c)==-EUCLEAN);
  assert(f.bus.fault&&f.bus.pins.fault&&f.pwm.operations==pwm_ops&&
         f.pwm.control==0);
  assert(!raspi4b_pwm_bus_recover_close(&f.bus));closed(&f);

  setup(&f,false);init(&f,false);assert(!raspi4b_pwm_bus_apply(&f.bus,&c));
  configure(13,BCM2711_PIN_INPUT,BCM2711_PIN_PULL_NONE);
  assert(raspi4b_pwm_bus_close(&f.bus)==-EUCLEAN);
  /* Core was restored/detached; pinctrl check detected external mux drift. */
  assert(f.bus.fault&&f.platform_held&&f.bus.pins.active&&!f.bus.core.identity);
  assert(!raspi4b_pwm_bus_recover_close(&f.bus));closed(&f);

  setup(&f,false);init(&f,false);assert(!raspi4b_pwm_bus_apply(&f.bus,&c));
  f.pwm.operations=0;f.pwm.fail_at=8;f.pwm.effect=true;f.pwm.persistent=true;
  assert(raspi4b_pwm_bus_apply(&f.bus,&c)==-EUCLEAN);
  assert(f.bus.fault&&f.bus.core.fault&&f.platform_held);
  f.pwm.fail_at=0;f.pwm.effect=f.pwm.persistent=false;
  assert(!raspi4b_pwm_bus_recover_close(&f.bus));closed(&f);
}
static void load(const char *p)
{
  FILE*f=fopen(p,"rb");assert(f&&!fseek(f,0,SEEK_END));long n=ftell(f);
  assert(n>0&&(size_t)n<sizeof(fixture));rewind(f);
  assert(fread(fixture,1,n,f)==(size_t)n&&!fclose(f)&&!fdt_check_full(fixture,n));
}
int main(int argc,char **argv)
{
  assert(argc==2);load(argv[1]);normal();constraints();invalid_config();faults();
  assert(!locked);
  puts("PWM board lifecycle passed: real resources/core, shared pinctrl, fixed/ceiling clocks, output stop, retained faults and recovery.");
  return 0;
}
