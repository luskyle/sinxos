/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sinxos/arch/irq.h"
#include "drivers/serial/bcm2835_aux_uart.h"

#define IO 0x00u
#define IER 0x04u
#define LCR 0x0cu
#define MCR 0x10u
#define LSR 0x14u
#define MSR 0x18u
#define CNTL 0x20u
#define BAUD 0x28u

struct model_s
{
  uint32_t regs[0x30/4], tx[256], rx[256];
  unsigned tx_count, rx_count, reads, writes, relaxes;
  uint64_t now;
  uint32_t lsr, msr;
  int fail_read, fail_write, fail_at;
  bool frozen;
};
static struct model_s model;

bool up_interrupt_context(void)
{
  return false;
}

irqstate_t up_irq_save(void)
{
  return 0;
}

void up_irq_restore(irqstate_t flags)
{
  (void)flags;
}

static int mread(void *c,unsigned o,uint32_t *v)
{
  assert(c==&model&&v&&o<0x30&&(o&3)==0);model.reads++;
  if((int)o==model.fail_read||(model.fail_at&&model.reads==(unsigned)model.fail_at))return -EIO;
  if(o==LSR)*v=model.lsr;
  else if(o==MSR)*v=model.msr;
  else if(o==IO)
    {
      assert(model.rx_count);
      *v=model.rx[0];
      memmove(model.rx,model.rx+1,--model.rx_count*sizeof(model.rx[0]));
    }
  else *v=model.regs[o/4];
  return 0;
}
static int mwrite(void *c,unsigned o,uint32_t v)
{
  assert(c==&model&&o<0x30&&(o&3)==0);model.writes++;
  if((int)o==model.fail_write)return -EIO;
  if(o==IO){assert(model.regs[CNTL/4]&2u);if(model.tx_count<256)model.tx[model.tx_count++]=v&0xffu;}
  else model.regs[o/4]=v;
  return 0;
}
static void mbar(void *c){assert(c==&model);}
static uint64_t mnow(void *c){assert(c==&model);return model.now;}
static void mrelax(void *c){assert(c==&model);model.relaxes++;if(!model.frozen)model.now++;}
static struct bcm2835_aux_uart_ops_s ops={mread,mwrite,mbar,mnow,mrelax,&model};

static void reset(void)
{
  memset(&model,0,sizeof(model));
  model.regs[IER/4]=0;model.regs[MCR/4]=0;model.regs[LCR/4]=3;
  model.regs[CNTL/4]=0;model.regs[BAUD/4]=0x1234;
  model.lsr=0x60;model.msr=0x10;model.fail_read=model.fail_write=model.fail_at=-1;
}
static void originals(void)
{
  assert(model.regs[IER/4]==0&&model.regs[MCR/4]==0&&model.regs[LCR/4]==3&&
         model.regs[CNTL/4]==0&&model.regs[BAUD/4]==0x1234);
}

int main(void)
{
  struct bcm2835_aux_uart_s u;uint32_t div,actual;
  reset();memset(&u,0,sizeof(u));
  assert(bcm2835_aux_uart_divisor(0,115200,&div,&actual)==-EINVAL);
  assert(bcm2835_aux_uart_divisor(48000000,0,&div,&actual)==-EINVAL);
  assert(bcm2835_aux_uart_divisor(48000000,115200,NULL,&actual)==-EINVAL);
  assert(bcm2835_aux_uart_divisor(48000000,115200,&div,NULL)==-EINVAL);
  assert(bcm2835_aux_uart_divisor(48000000,115200,&div,&actual)==0&&div==51&&actual==115384);
  assert(bcm2835_aux_uart_divisor(48000000,230400,&div,&actual)==0&&div==25&&actual==230769);
  assert(bcm2835_aux_uart_divisor(48000000,1250000,&div,&actual)==0&&div==4&&actual==1200000);
  assert(bcm2835_aux_uart_divisor(1000,1000000,&div,&actual)==-ERANGE);
  assert(bcm2835_aux_uart_initialize(NULL,&ops,48000000)==-EINVAL);
  assert(bcm2835_aux_uart_initialize(&u,NULL,48000000)==-EINVAL);
  assert(bcm2835_aux_uart_initialize(&u,&ops,0)==-EINVAL);
  assert(!model.writes);
  assert(bcm2835_aux_uart_initialize(&u,&ops,48000000)==0&&u.ready&&!u.active);
  assert(bcm2835_aux_uart_initialize(&u,&ops,48000000)==-EBUSY);
  assert(bcm2835_aux_uart_configure(&u,1250000,false)==-ERANGE&&!u.active);
  assert(bcm2835_aux_uart_configure(&u,115200,false)==0&&u.active&&u.baud_hz==115200);
  assert(bcm2835_aux_uart_uninitialize(&u)==-EBUSY);
  assert(model.regs[IER/4]==0&&model.regs[MCR/4]==0&&model.regs[LCR/4]==3&&
         model.regs[BAUD/4]==51&&model.regs[CNTL/4]==3);
  assert(bcm2835_aux_uart_configure(&u,115200,false)==-EBUSY);
  const uint8_t tx[]={0x01,0x03,0x0c,0x00};
  assert(bcm2835_aux_uart_write(&u,tx,sizeof(tx),1000)==0&&model.tx_count==4&&model.tx[2]==0x0c);
  model.lsr=0x7f;
  assert(bcm2835_aux_uart_write(&u,tx,1,1000)==0&&model.tx_count==5&&model.tx[4]==0x01);
  model.rx[0]=0x04;model.rx[1]=0x0e;model.rx[2]=0x04;model.rx[3]=0x01;model.rx_count=4;model.lsr=0x61;
  uint8_t rx[4];assert(bcm2835_aux_uart_read(&u,rx,4,1000)==0&&rx[1]==0x0e);
  assert(bcm2835_aux_uart_stop(&u)==0&&!u.active&&model.regs[CNTL/4]==0);
  assert(bcm2835_aux_uart_configure(&u,230400,true)==0&&model.regs[CNTL/4]==15&&model.regs[BAUD/4]==25);
  model.rx[0]=0x5a;model.rx_count=1;model.lsr=0x61;model.msr=0;
  assert(bcm2835_aux_uart_read(&u,rx,1,100)==0&&rx[0]==0x5a&&!u.fault);
  model.msr=0;assert(bcm2835_aux_uart_write(&u,tx,1,100)==-ETIMEDOUT&&u.fault&&!model.regs[CNTL/4]);
  assert(bcm2835_aux_uart_recover(&u)==0&&!u.fault&&model.regs[CNTL/4]==0);
  assert(bcm2835_aux_uart_restore(&u)==0&&!u.active);originals();
  assert(bcm2835_aux_uart_uninitialize(&u)==0&&!u.ready);

  reset();memset(&u,0,sizeof(u));assert(bcm2835_aux_uart_initialize(&u,&ops,48000000)==0);
  assert(bcm2835_aux_uart_configure(&u,115200,false)==0);
  model.lsr=0x05;model.rx_count=0;memset(rx,0xaa,4);
  assert(bcm2835_aux_uart_read(&u,rx,4,100)==-EIO&&u.fault);
  for(unsigned i=0;i<4;i++)assert(rx[i]==0);
  assert(bcm2835_aux_uart_recover(&u)==0&&bcm2835_aux_uart_restore(&u)==0);originals();

  reset();memset(&u,0,sizeof(u));assert(bcm2835_aux_uart_initialize(&u,&ops,48000000)==0);
  assert(bcm2835_aux_uart_configure(&u,115200,false)==0);model.fail_write=IO;
  assert(bcm2835_aux_uart_write(&u,tx,1,100)==-EIO&&u.fault);
  model.fail_write=-1;assert(bcm2835_aux_uart_recover(&u)==0&&bcm2835_aux_uart_restore(&u)==0);

  reset();memset(&u,0,sizeof(u));assert(bcm2835_aux_uart_initialize(&u,&ops,48000000)==0);
  assert(bcm2835_aux_uart_configure(&u,115200,false)==0&&bcm2835_aux_uart_stop(&u)==0);
  model.regs[BAUD/4]=77;assert(bcm2835_aux_uart_restore(&u)==-EUCLEAN&&u.fault);
  assert(bcm2835_aux_uart_recover(&u)==0);
  reset();model.regs[CNTL/4]=3;memset(&u,0,sizeof(u));
  assert(bcm2835_aux_uart_initialize(&u,&ops,48000000)==0);
  assert(bcm2835_aux_uart_configure(&u,115200,false)==0);
  model.regs[BAUD/4]=77;
  assert(bcm2835_aux_uart_stop(&u)==-EUCLEAN&&u.fault);
  assert(bcm2835_aux_uart_recover(&u)==0&&model.regs[CNTL/4]==0&&
         model.regs[IER/4]==0&&model.regs[LCR/4]==3&&
         model.regs[BAUD/4]==0x1234&&model.regs[MCR/4]==0);
  assert(bcm2835_aux_uart_restore(&u)==0&&model.regs[CNTL/4]==3&&
         bcm2835_aux_uart_uninitialize(&u)==0);
  puts("BCM2835 AUX mini UART tests passed.");return 0;
}
