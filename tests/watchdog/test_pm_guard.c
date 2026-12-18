/****************************************************************************
 * tests/watchdog/test_pm_guard.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Actual coordinator/raw driver/character device/reset. Only kernel, clock,
 * register and file namespace primitives are modeled.
 ****************************************************************************/
#include "guard_kernel.h"
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "drivers/watchdog/bcm2835_pm_guard.h"
#include "drivers/watchdog/bcm2835_pm_guard_internal.h"
#include "drivers/watchdog/bcm2835_pm_wdt_dev.h"
#include "drivers/watchdog/bcm_pm_reset.h"
#include "bsp/arm64/raspi4b/src/raspi4b_pm.h"

#define BASE 0x100000u
#define SIZE 0x114u
static uint64_t counter,frequency=1000000;
static uint64_t hardware_expiry;
static uint32_t rstc,rsts,ticks;
static unsigned int reads,writes,drop_write,bad_read,delay_write;
static bool irq,force_owned;
static mutex_t *held[8];
static unsigned int held_count,critical_depth,scheduler_depth,allocations;
static int lock_error,unlock_error;
static bool alloc_error;
static void (*after_unlock)(void);
static void (*after_acquire)(void);
static const struct file_operations *ops;
static void *registered;
static struct inode device_inode;

int nxmutex_lock(mutex_t *m)
{
  if(lock_error)return lock_error;
  assert(held_count<8 && !m->held);m->held=true;held[held_count++]=m;return 0;
}
int nxmutex_timedlock(mutex_t *m,unsigned int ms)
{
  assert(ms==1000);
  int ret=nxmutex_lock(m);
  if(!ret && after_acquire)
    { void(*hook)(void)=after_acquire;after_acquire=NULL;hook(); }
  return ret;
}
bool nxmutex_is_hold(mutex_t *m) { return force_owned||m->held; }
int nxmutex_unlock(mutex_t *m)
{
  assert(scheduler_depth==1 && held_count && held[held_count-1]==m);
  held_count--;m->held=false;return unlock_error;
}
bool up_interrupt_context(void) { return irq; }
irqstate_t enter_critical_section(void) { return critical_depth++; }
void leave_critical_section(irqstate_t flags)
{ assert(critical_depth==flags+1);critical_depth=flags; }
int sched_lock(void) { assert(!scheduler_depth);scheduler_depth++;return 0; }
int sched_unlock(void)
{
  assert(scheduler_depth==1);scheduler_depth--;
  if(after_unlock){void(*f)(void)=after_unlock;after_unlock=NULL;f();}
  return 0;
}
void *kmm_zalloc(size_t size)
{ if(alloc_error)return NULL;void *p=calloc(1,size);if(p)allocations++;return p; }
void kmm_free(void *p) { assert(p&&allocations);allocations--;free(p); }
uint64_t test_cntfrq_el0(void) { return frequency; }
uint64_t test_cntvct_el0(void) { return counter; }
uint32_t getreg32(unsigned long address)
{
  reads++;
  if(reads==bad_read)return UINT32_MAX;
  switch(address-BASE)
    {
      case 0x1c:return rstc;
      case 0x20:return rsts;
      case 0x24:
        if((rstc&0x30u)==0x20u)
          return counter<hardware_expiry?
            (uint32_t)((hardware_expiry-counter)*65536u/1000000u):0;
        return ticks;
      default:assert(0);return 0;
    }
}
void putreg32(uint32_t value,unsigned long address)
{
  assert((value>>24)==0x5a);writes++;
  if(writes==delay_write)counter+=2000; /* Unexpected >1ms register handoff. */
  if(writes==drop_write)return;
  value&=0xffffffu;
  switch(address-BASE)
    {
      case 0x1c:rstc=value;break;
      case 0x20:rsts=value;break;
      case 0x24:
        ticks=value&0xfffffu;
        hardware_expiry=counter+((uint64_t)ticks*1000000u+65535u)/65536u;
        break;
      default:assert(0);
    }
}
void test_dsb(void) {}
void up_mdelay(unsigned int ms) { counter+=(uint64_t)ms*1000u; }
int register_driver(const char *path,const struct file_operations *f,unsigned int mode,void *dev)
{
  assert(!strcmp(path,"/dev/watchdog0")&&mode==0660);
  ops=f;registered=dev;device_inode.i_private=dev;return 0;
}
int file_open(struct file *file,const char *path,int flags,...)
{
  (void)flags;assert(!strcmp(path,"/dev/watchdog0"));
  file->f_inode=&device_inode;file->f_priv=NULL;return ops->open(file);
}
int file_close(struct file *file)
{
  int ret=ops->close(file);
  if(!ret)file->f_inode=NULL;
  return ret;
}
int file_ioctl(struct file *file,int command,unsigned long arg)
{ return ops->ioctl(file,command,arg); }
static void init(struct bcm2835_pm_wdt_s *w)
{ assert(!bcm2835_pm_wdt_initialize(w,BASE,SIZE)); }
static struct bcm2835_pm_guard_status_s status(struct bcm2835_pm_wdt_s *w)
{
  struct bcm2835_pm_guard_status_s s;
  assert(!bcm2835_pm_guard_status(w,&s));return s;
}
static void quiescent(void)
{
  struct bcm2835_pm_wdt_s w;
  init(&w);assert(!status(&w).clients && !status(&w).fault);
  assert((rstc&0x30u)!=0x20u && !held_count && !critical_depth && !scheduler_depth);
}
static int ioctl(struct file *f,int command,unsigned long arg)
{ return ops->ioctl(f,command,arg); }
static void independent(void)
{
  struct bcm2835_pm_wdt_s a,b,foreign;init(&a);init(&b);init(&foreign);
  assert(!bcm2835_pm_wdt_start(&a,3));
  assert(status(&a).retained && status(&a).clients==1 && a.reload_ticks==3u<<16);
  uint64_t a_deadline=status(&a).earliest_counter;
  assert(hardware_expiry<=a_deadline && hardware_expiry+1100>=a_deadline);
  counter+=500000;
  assert(!bcm2835_pm_wdt_start(&b,15));
  assert(status(&a).clients==2 && status(&a).earliest_counter==a_deadline);
  uint64_t expiry=hardware_expiry;
  for(unsigned int i=0;i<20;i++)
    {
      counter+=50000;
      assert(!bcm2835_pm_wdt_keepalive(&b));
      assert(hardware_expiry<=a_deadline-1000 &&
             hardware_expiry+1100>=a_deadline);
    }
  unsigned int before=writes;
  assert(bcm2835_pm_wdt_set_timeout(&foreign,15)==-EBUSY);
  assert(bcm2835_pm_wdt_restore_timeout(&a,123)==-EBUSY && writes==before);
  assert(bcm2835_pm_wdt_initialize(&a,BASE,SIZE)==-EBUSY);
  assert(!bcm2835_pm_wdt_stop(&a)); /* Must leave b armed. */
  assert(status(&a).clients==1 && !status(&a).retained && (rstc&0x30u)==0x20u);
  assert(hardware_expiry>expiry);
  assert(!bcm2835_pm_wdt_stop(&foreign) && status(&b).clients==1);
  assert(!bcm2835_pm_wdt_stop(&b));
  quiescent();
}
static void capacity(void)
{
  struct bcm2835_pm_wdt_s w[17];
  for(unsigned int i=0;i<17;i++)init(&w[i]);
  for(unsigned int round=0;round<100;round++)
    {
      for(unsigned int i=0;i<16;i++)
        {
          assert(!bcm2835_pm_wdt_start(&w[i],1+i%15));
          counter+=10;
        }
      unsigned int before=writes;
      assert(bcm2835_pm_wdt_start(&w[16],15)==-ENOSPC && writes==before);
      assert(status(&w[0]).clients==16);
      for(unsigned int i=0;i<16;i++)assert(!bcm2835_pm_wdt_keepalive(&w[i]));
      for(unsigned int i=0;i<16;i++)assert(!bcm2835_pm_wdt_stop(&w[(i+7)%16]));
      counter+=1000;
    }
  quiescent();
}
static void device_clients(void)
{
  struct bcm2835_pm_wdt_dev_s d={.timeout_ms=2501};
  struct bcm2835_pm_wdt_s raw;init(&raw);
  init(&d.wdt);assert(!bcm2835_pm_wdt_register("/dev/watchdog0",&d)&&registered==&d);
  struct inode inode={.i_private=&d};
  struct file a={.f_inode=&inode},b={.f_inode=&inode},dup;
  alloc_error=true;assert(ops->open(&a)==-ENOMEM);alloc_error=false;
  assert(ioctl(&a,WDIOC_START,0)==-ENODEV);
  assert(!ops->open(&a)&&!ops->open(&b));
  assert(!ioctl(&a,WDIOC_SETTIMEOUT,3000)&&!ioctl(&b,WDIOC_SETTIMEOUT,15000));
  assert(!ioctl(&a,WDIOC_START,0));
  uint64_t earliest=status(&d.wdt).earliest_counter;
  counter+=100000;
  assert(!ioctl(&b,WDIOC_START,0));assert(status(&d.wdt).clients==2);
  assert(!bcm2835_pm_wdt_start(&raw,7) && status(&raw).clients==3);
  assert(!ioctl(&b,WDIOC_KEEPALIVE,0)&&hardware_expiry<=earliest);
  assert(ops->close(&a)==-EBUSY && a.f_priv);
  dup=a;assert(!ops->open(&dup) && dup.f_priv!=a.f_priv);
  assert(status(&d.wdt).clients==3); /* dup owns no protection yet. */
  struct watchdog_status_s s;
  assert(!ioctl(&dup,WDIOC_GETSTATUS,(unsigned long)(uintptr_t)&s));
  assert(s.timeout==3000 && (s.flags&WDFLAGS_ACTIVE));
  assert(!ioctl(&dup,WDIOC_STOP,0) && status(&d.wdt).clients==3);
  assert(!ops->close(&dup));
  assert(!ioctl(&a,WDIOC_STOP,0)&&status(&d.wdt).clients==2);
  assert(!ops->close(&a));
  assert(!ioctl(&b,WDIOC_KEEPALIVE,0));
  assert(!ioctl(&b,WDIOC_STOP,0)&&!ops->close(&b));
  assert(status(&raw).retained && (rstc&0x30u)==0x20u);
  assert(!bcm2835_pm_wdt_stop(&raw));
  assert(!allocations && d.timeout_ms==3000);
  quiescent();
}
static struct bcm2835_pm_wdt_s *observed;
static void quarantined_before_wakeup(void)
{
  assert(status(observed).fault && !scheduler_depth);
  assert(bcm2835_pm_wdt_keepalive(observed)==-EUCLEAN);
}
static void fault(unsigned int which)
{
  struct bcm2835_pm_wdt_s a,b;init(&a);init(&b);
  if(which==0)
    {
      rstc=0x20;ticks=65536;hardware_expiry=1000000;
      unsigned int before=writes;
      assert(bcm2835_pm_wdt_start(&a,3)==-EBUSY && writes==before && !status(&a).retained);return;
    }
  if(which==1){frequency=0;assert(bcm2835_pm_wdt_start(&a,3)==-EIO);goto failed;}
  if(which==2){counter=UINT64_MAX-100;assert(bcm2835_pm_wdt_start(&a,3)==-EOVERFLOW);goto failed;}
  if(which==3){drop_write=writes+2;assert(bcm2835_pm_wdt_start(&a,3)==-EIO);goto failed;}
  assert(!bcm2835_pm_wdt_start(&a,3));
  assert(!bcm2835_pm_wdt_start(&b,15));
  if(which==4)
    {
      counter=3000000;
      assert(bcm2835_pm_wdt_keepalive(&b)==-ETIMEDOUT);
    }
  if(which==5){counter=1;assert(!bcm2835_pm_wdt_keepalive(&a));counter=0;assert(bcm2835_pm_wdt_keepalive(&b)==-EIO);}
  if(which==6){frequency++;assert(bcm2835_pm_wdt_keepalive(&b)==-EIO);}
  if(which==7){bad_read=reads+1;assert(bcm2835_pm_wdt_keepalive(&b)==-EIO);}
  if(which==8){rstc=0x102;assert(bcm2835_pm_wdt_keepalive(&b)==-EIO);}
  if(which==9){hardware_expiry=counter+16000000;assert(bcm2835_pm_wdt_keepalive(&b)==-EIO);}
  if(which==10){delay_write=writes+1;assert(bcm2835_pm_wdt_keepalive(&b)==-ETIMEDOUT);assert(ticks==1);}
  if(which==11){observed=&a;after_unlock=quarantined_before_wakeup;unlock_error=-EIO;assert(bcm2835_pm_wdt_keepalive(&a)==-EUCLEAN);unlock_error=0;}
  if(which==12)
    {
      assert(!bcm2835_pm_wdt_stop(&b));
      bad_read=reads+5; /* live's3 reads, stop verify running then snapshot. */
      assert(bcm2835_pm_wdt_stop(&a)==-EIO);
      assert((rstc&0x30u)==0x20u && status(&a).retained);
    }
  if(which==13){drop_write=writes+1;assert(bcm2835_pm_wdt_stop(&a)==-EIO);}
  if(which==14){assert(!bcm2835_pm_wdt_reset(&a,NULL,NULL));assert(status(&a).terminal);goto terminal;}
  if(which==15){assert(bcm_pm_reset(BASE,SIZE)==-EIO);assert(status(&a).terminal&&(rstc&0x30u)==0x20u);goto terminal;}
  if(which==16 || which==17)
    {
      if(which==16)assert(!bcm2835_pm_wdt_stop(&b));
      unlock_error=-EIO;observed=&a;after_unlock=quarantined_before_wakeup;
      assert(bcm2835_pm_wdt_stop(&a)==-EUCLEAN);unlock_error=0;
      assert(status(&a).retained && (rstc&0x30u)==0x20u &&
             hardware_expiry<=3000000);
    }
  if(which==18)
    {
      bad_read=reads+5; /* Failure AFTER non-last STOP reprograms to b's15s. */
      assert(bcm2835_pm_wdt_stop(&a)==-EIO);
      assert(status(&a).retained && hardware_expiry<=3000000);
    }
failed:
  assert(status(&a).fault);
terminal:
  {
    unsigned int before=writes;
    assert(bcm2835_pm_wdt_keepalive(&b)==-EUCLEAN);
    assert(bcm2835_pm_wdt_stop(&a)==-EUCLEAN);
    assert(bcm2835_pm_wdt_set_timeout(&a,15)==-EUCLEAN);
    assert(bcm2835_pm_wdt_initialize(&b,BASE,SIZE)==-EUCLEAN);
    assert(writes==before);
    /* Explicit reset is still possible after a guard/clock/mutex fault. */
    assert(!bcm2835_pm_wdt_reset(&a,NULL,NULL));
  }
}
static void terminal_after_lock(void)
{ assert(!bcm2835_pm_guard_terminal(BASE,SIZE)); }

static void admission(void)
{
  struct bcm2835_pm_wdt_s a;
  init(&a);
  unsigned int before=writes;
  irq=true;assert(bcm2835_pm_wdt_start(&a,3)==-EPERM);irq=false;
  force_owned=true;
  assert(bcm2835_pm_wdt_start(&a,3)==-EDEADLK);force_owned=false;
  lock_error=EAGAIN;
  assert(bcm2835_pm_wdt_start(&a,3)==-EIO);
  lock_error=-ETIMEDOUT;
  assert(bcm2835_pm_wdt_start(&a,3)==-ETIMEDOUT);lock_error=0;
  assert(writes==before && !status(&a).retained && !status(&a).fault);
  for(unsigned int mode=0x10;mode<=0x30;mode+=0x10)
    {
      rstc=mode;
      assert(bcm2835_pm_wdt_start(&a,3)==-EBUSY);
      assert(bcm2835_pm_wdt_set_timeout(&a,3)==-EBUSY);
      assert(bcm2835_pm_wdt_restore_timeout(&a,123)==-EBUSY);
      assert(writes==before && !status(&a).retained && !status(&a).fault);
    }
  rstc=0;
  after_acquire=terminal_after_lock;
  assert(bcm2835_pm_wdt_start(&a,3)==-EUCLEAN);
  assert(writes==before && status(&a).terminal && !status(&a).retained);
}

/* Scan each actual register access, including STOP failures after the shared
 * timer was extended/stopped. A dropped redundant write may validly succeed;
 * the independent deadline/lease/state checks must still hold.
 */
static void access_case(unsigned int operation,unsigned int read_offset,
                        unsigned int write_offset,int output)
{
  struct bcm2835_pm_wdt_s a,b;init(&a);init(&b);
  if(operation)assert(!bcm2835_pm_wdt_start(&a,3));
  if(operation==1 || operation==2 || operation==5)
    assert(!bcm2835_pm_wdt_start(&b,15));
  counter+=100000;
  unsigned int read_start=reads,write_start=writes;
  if(read_offset)bad_read=reads+read_offset;
  if(write_offset)drop_write=writes+write_offset;
  int ret;
  switch(operation)
    {
      case 0:ret=bcm2835_pm_wdt_start(&a,3);break;
      case 1:ret=bcm2835_pm_wdt_keepalive(&b);break;
      case 2:case 3:ret=bcm2835_pm_wdt_stop(&a);break;
      case 4:ret=bcm2835_pm_wdt_start(&b,15);break;
      default:ret=bcm2835_pm_wdt_stop(&b);break;
    }
  struct bcm2835_pm_guard_status_s s=status(&a);
  assert(!held_count && !scheduler_depth && !critical_depth);
  if(ret==0)
    {
      assert(!s.fault);
      bool active=operation!=3;
      assert(((rstc&0x30u)==0x20u)==active);
      assert(s.retained==(operation!=2 && operation!=3));
      if(active)
        {
          assert(hardware_expiry<=s.earliest_counter);
          assert(hardware_expiry+1100>=s.earliest_counter);
        }
    }
  else
    {
      /* Initial unmanaged-state read may fail before acquiring a lease. */
      assert(s.fault || (!operation && !s.retained && writes==write_start));
      if(operation==2 || operation==3)
        {
          assert(s.retained);
          assert((rstc&0x30u)==0x20u && hardware_expiry<=3000000);
        }
      if(s.fault)
        {
          unsigned int before=writes;
          assert(bcm2835_pm_wdt_keepalive(&b)==-EUCLEAN);
          assert(bcm2835_pm_wdt_stop(&a)==-EUCLEAN && writes==before);
        }
    }
  if(output>=0)
    {
      unsigned int counts[2]={reads-read_start,writes-write_start};
      assert(write(output,counts,sizeof(counts))==sizeof(counts));
    }
}

static void access_child(unsigned int operation,unsigned int read_offset,
                         unsigned int write_offset,int output)
{
  pid_t child=fork();assert(child>=0);
  if(!child){access_case(operation,read_offset,write_offset,output);_Exit(0);}
  int result;
  assert(waitpid(child,&result,0)==child && WIFEXITED(result) &&
         WEXITSTATUS(result)==0);
}

static void board_diagnostic(bool expire)
{
  struct bcm2835_pm_wdt_dev_s d={.timeout_ms=15000};
  init(&d.wdt);assert(!bcm2835_pm_wdt_register("/dev/watchdog0",&d));
  struct raspi4b_watchdog_test_result_s result;
  assert(!raspi4b_watchdog_selftest(&result));
  assert(result.timeout_ms==3000 && result.before_feed_ms<2200 &&
         result.after_feed_ms>=2800 && result.restart_ms>=2800);
  assert(!allocations && !status(&d.wdt).clients);
  assert(!raspi4b_watchdog_reset_test(true));
  assert(status(&d.wdt).clients==1 && allocations==1 &&
         (rstc&0x30u)==0x20u);
  assert(raspi4b_watchdog_reset_test(true)==-EBUSY);
  if(expire)
    {
      up_mdelay(6000);
      unsigned int before=writes;
      assert(raspi4b_watchdog_reset_test(false)==-ETIMEDOUT);
      assert(writes==before && allocations==1 && status(&d.wdt).clients==1);
    }
  else
    {
      assert(!raspi4b_watchdog_reset_test(false));
      assert(!allocations && !status(&d.wdt).clients && (rstc&0x30u)!=0x20u);
      assert(!raspi4b_watchdog_reset_test(true));
      assert(!raspi4b_watchdog_reset_test(false));
    }
}

int main(void)
{
  for(unsigned int expire=0;expire<2;expire++)
    {
      pid_t child=fork();assert(child>=0);
      if(!child){board_diagnostic(expire);_Exit(0);}
      int result;
      assert(waitpid(child,&result,0)==child && WIFEXITED(result) &&
             WEXITSTATUS(result)==0);
    }
  unsigned int scanned=0;
  for(unsigned int operation=0;operation<6;operation++)
    {
      unsigned int counts[2];
      int fds[2];assert(!pipe(fds));
      access_child(operation,0,0,fds[1]);
      assert(read(fds[0],counts,sizeof(counts))==sizeof(counts));
      close(fds[0]);close(fds[1]);
      for(unsigned int point=1;point<=counts[0];point++)
        {access_child(operation,point,0,-1);scanned++;}
      for(unsigned int point=1;point<=counts[1];point++)
        {access_child(operation,0,point,-1);scanned++;}
    }
  pid_t child=fork();assert(child>=0);
  if(!child){admission();_Exit(0);}
  int result;
  assert(waitpid(child,&result,0)==child && WIFEXITED(result) &&
         WEXITSTATUS(result)==0);
  for(unsigned int i=0;i<19;i++)
    {
      pid_t child=fork();assert(child>=0);
      if(!child){fault(i);_Exit(0);}
      int result;assert(waitpid(child,&result,0)==child&&WIFEXITED(result)&&WEXITSTATUS(result)==0);
    }
  independent();capacity();device_clients();
  printf("PM shared guard passed: 1600 client lifetimes, independent raw/file/dup deadlines, 19 isolated faults, %u register fault boundaries, IRQ/reentry/lock/terminal admission, actual BSP watchdog/rearm/intentional expiry, no healthy masking and explicit terminal reset.\n",scanned);
  return 0;
}
