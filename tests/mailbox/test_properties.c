/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "drivers/mailbox/bcm2835_mailbox.h"
#include "sinxos/libs/mutex.h"

#define BASE 0xfe00b880u
#define BUS 0xc0100000u
#define EMPTY (1u<<30)
#define FULL (1u<<31)
#define OK (1u<<31)
static int submitted, flushed, invalidated, received, mode;
static int lock_result, unlock_result;
static unsigned int waits;

int nxmutex_lock(mutex_t *m){(void)m;return lock_result;}
int nxmutex_unlock(mutex_t *m){(void)m;return unlock_result;}
size_t up_get_dcache_linesize(void){return 64;}
void up_flush_dcache(uintptr_t s,uintptr_t e)
{assert(s==bcm2835_mailbox_buffer_address()&&e-s==BCM2835_MAILBOX_BUFFER_SIZE&&!submitted);flushed++;}
void up_invalidate_dcache(uintptr_t s,uintptr_t e)
{assert(s==bcm2835_mailbox_buffer_address()&&e-s==BCM2835_MAILBOX_BUFFER_SIZE&&received);invalidated++;}
void up_udelay(unsigned us){assert(us==10);waits++;}
uint32_t getreg32(unsigned long a)
{
  if(a==BASE+0x18)return submitted&&mode!=7?0:EMPTY;
  if(a==BASE+0x38)return 0;
  assert(a==BASE&&submitted);received++;return BUS+8;
}

static void response(uint32_t *b,unsigned word,uint32_t length)
{b[word+2]=OK|length;}

static void tags6(struct bcm2835_mailbox_tag_s t[6],uint32_t *p,uint32_t *v,
                  uint32_t *d,uint32_t *o,uint32_t *off,uint32_t *a);

static void detailed_properties(void)
{
  uint32_t p[2],v[2],d[1],o[1],off[2],a[2];
  struct bcm2835_mailbox_tag_s t[6];
  struct bcm2835_mailbox_diagnostic_s diag;

  tags6(t,p,v,d,o,off,a);
  memset(&diag,0xaa,sizeof(diag));
  mode=0;
  assert(bcm2835_mailbox_properties_detailed(BASE,BUS,t,6,&diag)==0);
  assert(diag.response_received && diag.last_error==0);
  assert(diag.tag_count==6&&diag.message_size==124&&
         diag.response_status==OK&&diag.terminator==0);
  for(unsigned i=0;i<6;i++)
    {
      assert(diag.tags[i].tag==t[i].tag);
      assert(diag.tags[i].request_bytes==(i==2||i==3?4:8));
      assert(diag.tags[i].response_status==(OK|(i==2||i==3?4:8)));
      assert(diag.tags[i].response_bytes==(i==2||i==3?4:8));
    }
  memset(&diag,0xaa,sizeof(diag));mode=2;submitted=flushed=invalidated=received=0;
  tags6(t,p,v,d,o,off,a);
  assert(bcm2835_mailbox_properties_detailed(BASE,BUS,t,6,&diag)==-EIO);
      assert(diag.response_received&&diag.last_error==-EIO&&
         diag.tags[1].response_status==(OK|12)&&
         diag.tags[1].response_bytes==12);
  for(unsigned i=0;i<6;i++)assert(t[i].response_words==99);
  memset(&diag,0xaa,sizeof(diag));mode=12;submitted=flushed=invalidated=received=0;
  tags6(t,p,v,d,o,off,a);
  assert(bcm2835_mailbox_properties_detailed(BASE,BUS,t,6,&diag)==-EIO);
  assert(diag.response_received&&diag.tags[1].request_bytes==8&&
         diag.tags[1].response_bytes==8);
  memset(&diag,0xaa,sizeof(diag));mode=7;submitted=flushed=invalidated=received=0;
  tags6(t,p,v,d,o,off,a);
  assert(bcm2835_mailbox_properties_detailed(BASE,BUS,t,6,&diag)==
         -ETIMEDOUT);
  assert(!diag.response_received&&diag.last_error==-ETIMEDOUT&&
         diag.tag_count==0);
}

void putreg32(uint32_t value,unsigned long address)
{
  uint32_t *b=(uint32_t *)bcm2835_mailbox_buffer_address();
  assert(address==BASE+0x20&&value==BUS+8&&flushed&&!submitted);submitted++;
  if(mode==6||mode==10||mode==11||mode==13)
    {
      assert(b[0]==24&&b[1]==0&&b[2]==0x48001&&b[3]==0&&b[4]==0&&b[5]==0);
      b[1]=OK;
      b[4]=mode==10?OK|4:mode==13?0:OK;
      if(mode==11)b[5]=1;
      return;
    }
  assert(b[0]==124&&b[1]==0&&b[2]==0x48003&&b[3]==8&&b[4]==8&&
         b[5]==1920&&b[6]==1080&&b[7]==0x48004&&b[8]==8&&b[9]==8&&
         b[10]==1920&&b[11]==1080&&b[12]==0x48005&&b[13]==4&&b[14]==4&&
         b[15]==32&&b[16]==0x48006&&b[17]==4&&b[18]==4&&b[19]==1&&
         b[20]==0x48009&&b[21]==8&&b[22]==8&&b[23]==0&&b[24]==0&&
         b[25]==0x40001&&b[26]==8&&b[27]==8&&b[28]==16&&b[29]==0&&b[30]==0);
  b[1]=mode==1?0:OK;
  response(b,2,8);response(b,7,8);response(b,12,4);response(b,16,4);
  response(b,20,8);response(b,25,8);
  if(mode==12)b[9]=8;
  if(mode==2)b[9]=OK|12;
  if(mode==9)b[7]=0x48005;
  b[28]=0xc1000000;b[29]=0x01000000;
}

static void tags6(struct bcm2835_mailbox_tag_s t[6],uint32_t *p,uint32_t *v,
                  uint32_t *d,uint32_t *o,uint32_t *off,uint32_t *a)
{
  p[0]=1920;p[1]=1080;v[0]=1920;v[1]=1080;d[0]=32;o[0]=1;off[0]=off[1]=0;a[0]=16;a[1]=0;
  t[0]=(struct bcm2835_mailbox_tag_s){0x48003,p,2,99};
  t[1]=(struct bcm2835_mailbox_tag_s){0x48004,v,2,99};
  t[2]=(struct bcm2835_mailbox_tag_s){0x48005,d,1,99};
  t[3]=(struct bcm2835_mailbox_tag_s){0x48006,o,1,99};
  t[4]=(struct bcm2835_mailbox_tag_s){0x48009,off,2,99};
  t[5]=(struct bcm2835_mailbox_tag_s){0x40001,a,2,99};
}

static void unchanged(struct bcm2835_mailbox_tag_s t[6],uint32_t *p,uint32_t *v,
                      uint32_t *d,uint32_t *o,uint32_t *off,uint32_t *a)
{
  assert(t[0].response_words==99&&t[5].response_words==99);
  assert(p[0]==1920&&p[1]==1080&&v[0]==1920&&v[1]==1080&&d[0]==32&&
         o[0]==1&&off[0]==0&&off[1]==0&&a[0]==16&&a[1]==0);
}

int main(int argc,char **argv)
{
  assert(argc==2);mode=atoi(argv[1]);
  uint32_t p[2],v[2],d[1],o[1],off[2],a[2];struct bcm2835_mailbox_tag_s t[6],bad[11];
  tags6(t,p,v,d,o,off,a);
  assert(bcm2835_mailbox_properties(BASE,BUS,NULL,1)==-EINVAL);
  assert(bcm2835_mailbox_properties(BASE,BUS,t,0)==-EINVAL);
  assert(bcm2835_mailbox_properties(0,BUS,t,1)==-EINVAL);
  assert(bcm2835_mailbox_properties(BASE,BUS+1,t,1)==-EINVAL);
  memset(bad,0,sizeof(bad));
  assert(bcm2835_mailbox_properties(BASE,BUS,bad,11)==-EINVAL);
  bad[0]=(struct bcm2835_mailbox_tag_s){0,p,1,0};
  assert(bcm2835_mailbox_properties(BASE,BUS,bad,1)==-EINVAL);
  bad[0]=(struct bcm2835_mailbox_tag_s){1,p,
          BCM2835_MAILBOX_MAX_VALUE_WORDS + 1u,0};
  assert(bcm2835_mailbox_properties(BASE,BUS,bad,1)==-EINVAL);
  bad[0]=(struct bcm2835_mailbox_tag_s){1,NULL,1,0};
  assert(bcm2835_mailbox_properties(BASE,BUS,bad,1)==-EINVAL);
  bad[0]=(struct bcm2835_mailbox_tag_s){1,(uint32_t *)UINTPTR_MAX,1,0};
  assert(bcm2835_mailbox_properties(BASE,BUS,bad,1)==-EINVAL);
  bad[0]=(struct bcm2835_mailbox_tag_s){1,p,1,0};
  bad[1]=(struct bcm2835_mailbox_tag_s){2,p,1,0};
  assert(bcm2835_mailbox_properties(BASE,BUS,bad,2)==-EINVAL);
  bad[0]=(struct bcm2835_mailbox_tag_s){1,(uint32_t *)bad,1,0};
  assert(bcm2835_mailbox_properties(BASE,BUS,bad,1)==-EINVAL);
  bad[0]=(struct bcm2835_mailbox_tag_s){1,p,1,0};
  bad[1]=(struct bcm2835_mailbox_tag_s){2,p,1,0};
  assert(bcm2835_mailbox_properties(BASE,BUS,bad,2)==-EINVAL);
  struct bcm2835_mailbox_tag_s dup[2]={{1,p,1,0},{1,v,1,0}};
  assert(bcm2835_mailbox_properties(BASE,BUS,dup,2)==-EINVAL);
  lock_result=-EINTR;assert(bcm2835_mailbox_properties(BASE,BUS,t,6)==-EINTR);lock_result=0;
  assert(submitted==0&&flushed==0);
  if(mode>=20)
    {
      detailed_properties();
      return 0;
    }
  if(mode==3){for(int i=0;i<6;i++)t[i].tag=i?0x48004+i:0x48003;t[4].tag=t[3].tag;assert(bcm2835_mailbox_properties(BASE,BUS,t,6)==-EINVAL);return 0;}
  if(mode==4){t[1].value=t[0].value;assert(bcm2835_mailbox_properties(BASE,BUS,t,6)==-EINVAL);return 0;}
  if(mode==5){uint32_t x[3][20];struct bcm2835_mailbox_tag_s q[3];for(int i=0;i<3;i++){for(int j=0;j<20;j++)x[i][j]=0;q[i]=(struct bcm2835_mailbox_tag_s){i+1,x[i],20,0};}assert(bcm2835_mailbox_properties(BASE,BUS,q,3)==-E2BIG);return 0;}
  if(mode==8)unlock_result=-EIO;
  if(mode==6||mode==10||mode==11||mode==13){struct bcm2835_mailbox_tag_s z={0x48001,NULL,0,99};int r=bcm2835_mailbox_properties(BASE,BUS,&z,1);assert(r==(mode==10||mode==11?-EIO:0));if(r==0)assert(z.response_words==0);return 0;}
  int ret=bcm2835_mailbox_properties(BASE,BUS,t,6);
  if(mode==0){
    assert(ret==0&&flushed==1&&invalidated==1&&received==1);
    for(int i=0;i<6;i++)assert(t[i].response_words==(i==2||i==3?1:2));
    assert(a[0]==0xc1000000&&a[1]==0x01000000);
  }else if(mode==7){
    assert(ret==-ETIMEDOUT&&submitted&&waits==100000&&!invalidated);
    assert(bcm2835_mailbox_properties(BASE,BUS,t,6)==-EBUSY);unchanged(t,p,v,d,o,off,a);
  }else{
    assert(ret==-EIO&&submitted&&invalidated==1);unchanged(t,p,v,d,o,off,a);
    if(mode==8){unlock_result=0;mode=0;submitted=flushed=invalidated=received=0;for(int i=0;i<6;i++)t[i].response_words=99;assert(!bcm2835_mailbox_properties(BASE,BUS,t,6));}
  }
  puts("BCM2835 mailbox multi-tag property test passed.");return 0;
}
