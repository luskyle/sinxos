/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "drivers/mailbox/bcm2835_mailbox.h"
#include "drivers/video/bcm2835_framebuffer.h"
#include "sinxos/libs/mutex.h"

#define BASE 0xfe00b880u
#define BUS 0xc0100000u
#define EMPTY (1u<<30)
#define OK (1u<<31)
static int mode, pending, submits, flushes, invalids, reads;

int nxmutex_lock(mutex_t *m){(void)m;return 0;}
int nxmutex_unlock(mutex_t *m){(void)m;return 0;}
size_t up_get_dcache_linesize(void){return 64;}
void up_flush_dcache(uintptr_t s,uintptr_t e)
{assert(s==bcm2835_mailbox_buffer_address()&&e-s==BCM2835_MAILBOX_BUFFER_SIZE&&!pending);flushes++;}
void up_invalidate_dcache(uintptr_t s,uintptr_t e)
{assert(s==bcm2835_mailbox_buffer_address()&&e-s==BCM2835_MAILBOX_BUFFER_SIZE&&reads>0);invalids++;}
void up_udelay(unsigned us){assert(us==10);}
uint32_t getreg32(unsigned long a)
{
  if(a==BASE+0x18)
    {
      if(!pending)return EMPTY;
      if((mode==14&&submits==1)||(mode==8&&submits==2))return EMPTY;
      return 0;
    }
  if(a==BASE+0x38)return 0;
  assert(a==BASE&&pending);reads++;pending=0;return BUS+8;
}
void putreg32(uint32_t value,unsigned long address)
{
  uint32_t *b=(uint32_t *)bcm2835_mailbox_buffer_address();
  assert(address==BASE+0x20&&value==BUS+8&&!pending);pending=1;submits++;
  if(b[2]==0x48001)
    {
      assert(b[0]==24&&b[1]==0&&b[3]==0&&b[4]==0&&b[5]==0);
      b[1]=OK;b[4]=mode==11?(OK|4):OK;return;
    }
  if(b[2]==0x40002)
    {
      assert(b[0]==28&&b[1]==0&&b[3]==4&&b[4]==4&&(b[5]==0||b[5]==1)&&
             b[6]==0);
      b[1]=OK;b[4]=OK|4;
      if(mode==17)b[5]=0;
      return;
    }
  if(b[2]==0x40008)
    {
      assert(b[0]==48&&b[1]==0&&b[2]==0x40008&&b[3]==4&&b[4]==4&&
             b[6]==0x40009&&b[7]==8&&b[8]==8&&b[9]==0&&b[10]==0&&b[11]==0);
      b[1]=mode==12?0:OK;b[4]=mode==13?4:(OK|4);b[5]=mode==6?3196:3200;
      b[8]=OK|8;b[9]=mode==7?1:0;b[10]=0;return;
    }
  assert(b[0]==120&&b[1]==0&&b[2]==0x48003&&b[3]==8&&b[4]==8&&
         b[5]==800&&b[6]==480&&b[7]==0x48004&&b[8]==8&&b[9]==8&&
         b[10]==800&&b[11]==480&&b[12]==0x48005&&b[13]==4&&b[14]==4&&
         b[15]==32&&b[16]==0x48006&&b[17]==4&&b[18]==4&&b[19]==1&&
         b[20]==0x48007&&b[21]==4&&b[22]==4&&b[23]==2&&b[24]==0x40001&&
         b[25]==8&&b[26]==8&&b[27]==4096&&b[28]==0&&b[29]==0);
  b[1]=mode==1?0:OK;b[4]=OK|8;b[9]=mode==2?8:(OK|8);
  b[14]=b[18]=b[22]=OK|4;b[26]=OK|8;
  if(mode==3)b[5]=799;
  b[27]=mode==4?0xc1000001u:
        mode==18?0x01000000u:
        mode==19?0x41000000u:
        mode==20?0x80000000u:0xc1000000u;
  b[28]=mode==5?1000:mode==15?0x200000:1536000;
}

static struct bcm2835_framebuffer_config_s config(void)
{
  return (struct bcm2835_framebuffer_config_s){
    .physical_width=800,.physical_height=480,.virtual_width=800,.virtual_height=480,
    .pixel_order=BCM2835_FRAMEBUFFER_RGB,.alpha_mode=BCM2835_FRAMEBUFFER_ALPHA_IGNORED,
    .alignment=4096,.maximum_bytes=1536000};
}

int main(int argc,char **argv)
{
  assert(argc==2);mode=atoi(argv[1]);struct bcm2835_framebuffer_config_s c=config();
  struct bcm2835_framebuffer_info_s info;memset(&info,0xaa,sizeof(info));
  struct bcm2835_framebuffer_info_s original=info;
  assert(bcm2835_framebuffer_configure(BASE,BUS,NULL,&info)==-EINVAL);
  assert(bcm2835_framebuffer_configure(BASE,BUS,&c,(void *)&c)==-EINVAL);
  c.physical_width=0;assert(bcm2835_framebuffer_configure(BASE,BUS,&c,&info)==-EINVAL);c=config();
  c.physical_width=16385;assert(bcm2835_framebuffer_configure(BASE,BUS,&c,&info)==-EINVAL);c=config();
  c.virtual_width=799;assert(bcm2835_framebuffer_configure(BASE,BUS,&c,&info)==-EINVAL);c=config();
  c.pixel_order=(enum bcm2835_framebuffer_order_e)2;assert(bcm2835_framebuffer_configure(BASE,BUS,&c,&info)==-EINVAL);c=config();
  c.alpha_mode=(enum bcm2835_framebuffer_alpha_e)3;assert(bcm2835_framebuffer_configure(BASE,BUS,&c,&info)==-EINVAL);c=config();
  c.alignment=24;assert(bcm2835_framebuffer_configure(BASE,BUS,&c,&info)==-EINVAL);c=config();
  c.maximum_bytes=0;assert(bcm2835_framebuffer_configure(BASE,BUS,&c,&info)==-EINVAL);c=config();
  c.maximum_bytes=1535999;assert(bcm2835_framebuffer_configure(BASE,BUS,&c,&info)==-ERANGE);c=config();
  assert(submits==0&&!memcmp(&info,&original,sizeof(info)));
  if(mode==9)return 0;
  struct bcm2835_framebuffer_diagnostic_s diagnostic;
  memset(&diagnostic,0xaa,sizeof(diagnostic));
  int ret=(mode==1||mode==2||mode==11||mode==12||mode==13)
    ? bcm2835_framebuffer_configure_detailed(BASE,BUS,&c,&info,&diagnostic)
    : bcm2835_framebuffer_configure(BASE,BUS,&c,&info);
  if(mode==16||mode==17)
    {
      assert(ret==0);
      assert(bcm2835_framebuffer_blank(BASE,BUS,false)==0&&submits==3);
      assert(bcm2835_framebuffer_blank(BASE,BUS,true)==(mode==16?0:-EIO)&&
             submits==4);
      return 0;
    }
  if(mode==0||mode==10||mode==11||mode==18||mode==19)
    {
      assert(ret==0&&info.bus_address==0xc1000000&&info.size_bytes==1536000&&
             info.pitch_bytes==3200&&info.physical_width==800&&info.physical_height==480&&
             info.virtual_width==800&&info.virtual_height==480&&info.depth==32&&
             info.pixel_order==BCM2835_FRAMEBUFFER_RGB&&
             info.alpha_mode==BCM2835_FRAMEBUFFER_ALPHA_IGNORED&&
             info.virtual_offset_x==0&&info.virtual_offset_y==0&&info.alignment==4096);
      if(mode==10)assert(!bcm2835_framebuffer_release(BASE,BUS)&&submits==3);
      if(mode==11)
        {
          struct bcm2835_mailbox_diagnostic_s release;
          memset(&release,0xaa,sizeof(release));
          assert(bcm2835_framebuffer_release_detailed(BASE,BUS,&release)==
                 -EIO&&submits==3);
          assert(release.response_received&&release.response_status==OK&&
                 release.tag_count==1&&release.tags[0].tag==0x48001&&
                 release.tags[0].response_bytes==4);
          assert(diagnostic.configure.response_status==OK&&
                 diagnostic.geometry.response_status==OK&&
                 diagnostic.raw_allocate_address==0xc1000000u&&
                 diagnostic.raw_allocation_size==1536000u&&
                 diagnostic.info.pitch_bytes==3200);
        }
      return 0;
    }
  if(mode==1||mode==2||mode==12||mode==13)
    {
      assert(diagnostic.configure.response_received);
      if(mode==1)
        assert(diagnostic.configure.response_status==0&&
               diagnostic.configure_error==-EIO);
      else if(mode==2)
        assert(diagnostic.configure.tags[1].response_bytes==8&&
               diagnostic.configure_error==-EIO);
      else if(mode==12)
        assert(diagnostic.geometry.response_status==0&&
               diagnostic.configure_error==0&&
               diagnostic.geometry_error==-EIO);
      else
        assert(diagnostic.geometry.tags[0].response_bytes==4&&
               diagnostic.geometry.tags[0].response_status==4&&
               diagnostic.geometry_error==-EIO);
    }
  if(mode==14)
    {
      assert(ret==-ETIMEDOUT&&submits==1&&!memcmp(&info,&original,sizeof(info)));
      assert(bcm2835_framebuffer_configure(BASE,BUS,&c,&info)==-EBUSY&&submits==1);
      return 0;
    }
  if(mode==8)assert(ret==-ETIMEDOUT&&submits==2);
  else assert(ret==-EIO);
  assert(!memcmp(&info,&original,sizeof(info)));
  return 0;
}
