/****************************************************************************
 * tests/input/test_raspi4b_hid_command.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Actual usbhid command with API/VFS/clock models. The separate board
 * composition exercises these same commands against actual USB/input/PM.
 ****************************************************************************/
#include "test_kernel.h"
#include <sys/wait.h>
#include <unistd.h>
#include "bsp/arm64/raspi4b/src/raspi4b_hid_inputdev_shell.h"
#include "bsp/arm64/raspi4b/src/raspi4b_hid_inputdev.h"
#include "bsp/arm64/raspi4b/src/raspi4b_usb_hid_runtime.h"

_Thread_local bool test_irq;
_Thread_local unsigned int critical_depth;
static bool owned,freeze,reenter;
static int reg_error,start_error,stop_error,unregister_error,stats_error,transport_error;
static int open_error,close_error,read_error,sleep_error;
static unsigned int registers,starts,stops,unregisters,opens,closes,reads,sleeps;
static unsigned int quarantines;
static unsigned int initial_empty,clock_calls,clock_fail,clock_back,read_advance;
static unsigned int protocol,queue,interval;
static uint64_t milliseconds=100;
static struct raspi4b_usb_hid_selector_s saved;
static char path[64],output[32768];
static size_t used;
static int recursive_result;
static const struct sinxos_shell_io_s io;
static int call(const char *text);
static void write_output(void *arg,const char *data,size_t length)
{
  assert(arg==output && !critical_depth && used+length<sizeof(output));
  memcpy(output+used,data,length);used+=length;output[used]=0;
  if(reenter){reenter=false;recursive_result=call("usbhid stop");}
}
static const struct sinxos_shell_io_s io={.arg=output,.write=write_output};
bool raspi4b_xhci_owner_held(void){return owned;}
int raspi4b_hid_inputdev_register(const struct raspi4b_usb_hid_selector_s *s,
                                const char *p,unsigned int q,unsigned int i)
{
  registers++;saved=*s;queue=q;interval=i;
  if(reg_error)return reg_error;
  if(strlen(p)>=sizeof(path) || strncmp(p,"/dev/",5))return -EINVAL;
  strcpy(path,p);protocol=s->protocol;return 0;
}
int raspi4b_hid_inputdev_start(void){starts++;return start_error;}
int raspi4b_hid_inputdev_stop(void){stops++;return stop_error;}
int raspi4b_hid_inputdev_unregister(void){unregisters++;return unregister_error;}
void raspi4b_hid_inputdev_quarantine(void){quarantines++;stop_error=-EUCLEAN;}
int raspi4b_hid_inputdev_statistics(struct usb_hid_inputdev_stats_s *s)
{
  if(stats_error)return stats_error;
  memset(s,0xff,sizeof(*s));
  s->state=USB_HID_INPUTDEV_UP;s->requested_up=true;s->hardware_closed=false;
  s->closed=false;s->pending_event=true;s->node_registered=true;
  s->operation_error=-ETIMEDOUT;s->cleanup_error=-EIO;return 0;
}
int raspi4b_usb_hid_runtime_status(struct raspi4b_usb_hid_runtime_status_s *s)
{
  if(transport_error)return transport_error;
  memset(s,0,sizeof(*s));s->claimed=true;s->host.error=-EIO;return 0;
}
int clock_systime_timespec(struct timespec *ts)
{
  clock_calls++;if(clock_calls==clock_fail)return -EIO;
  if(clock_calls==clock_back)milliseconds=0;
  ts->tv_sec=milliseconds/1000;ts->tv_nsec=(milliseconds%1000)*1000000;return 0;
}
int nxsig_usleep(unsigned int us)
{
  assert(us==10000 && !critical_depth);sleeps++;
  if(!freeze)milliseconds+=10;
  return sleep_error;
}
int file_open(struct file *file,const char *p,int flags,...)
{
  assert(!strcmp(p,path) && flags==(O_RDONLY|O_NONBLOCK));opens++;
  file->f_priv=file;return open_error;
}
int file_close(struct file *file)
{assert(file->f_priv==file);closes++;return close_error;}
ssize_t file_read(struct file *file,void *data,size_t size)
{
  assert(file->f_priv==file);reads++;milliseconds+=read_advance;
  if(reads<=initial_empty)return -EAGAIN;
  if(read_error)return read_error;
  if(protocol==1)
    {
      assert(size==sizeof(struct keyboard_event_s));
      *(struct keyboard_event_s *)data=(struct keyboard_event_s){.type=reads%2,.code=0x61};
    }
  else
    {
      assert(size==sizeof(struct mouse_report_s));
      *(struct mouse_report_s *)data=(struct mouse_report_s){.buttons=3,.x=-127,.y=127};
    }
  return size;
}
static int call(const char *text)
{
  char line[256];assert(strlen(text)<sizeof(line));strcpy(line,text);
  char *args[16],*p=strtok(line," ");int count=0;
  while(p){assert(count<16);args[count++]=p;p=strtok(NULL," ");}
  return g_raspi4b_hid_command.handler(&io,count,args);
}
static void reset_output(void){used=0;output[0]=0;}
static void registered(void)
{
  assert(!call("usbhid register /dev/test 1,3,0x1234,0X5678,4,9,1,100 32 10"));
  assert(saved.root_port==1 && saved.hub_port==3 && saved.vendor==0x1234 &&
         saved.product==0x5678 && saved.configuration_index==4 && saved.interface_number==9 &&
         saved.protocol==1 && saved.power_budget_ma==100 && queue==32 && interval==10);
  assert(!starts && !opens && !stops);reset_output();
}
static void fault(unsigned int which)
{
  registered();initial_empty=0;
  switch(which)
    {
      case 0:open_error=-EACCES;break;
      case 1:read_error=-EIO;break;
      case 2:read_error=1;break;
      case 3:initial_empty=UINT32_MAX;break;
      case 4:clock_fail=1;break;
      case 5:clock_fail=3;break;
      case 6:clock_back=3;break;
      case 7:read_advance=20;break;
      case 8:initial_empty=UINT32_MAX;sleep_error=-EINTR;break;
      case 9:initial_empty=UINT32_MAX;freeze=true;break;
      case 10:close_error=-EIO;break;
      case 11:open_error=1;break;
      case 12:close_error=1;break;
      case 13:open_error=-EUCLEAN;break;
      default:assert(0);
    }
  int result=call("usbhid watch /dev/test 2 20");
  int expected[]={-EACCES,-EIO,-EPROTO,-ETIMEDOUT,-EIO,-EIO,-EIO,-ETIMEDOUT,
                  -EINTR,-EIO,-EUCLEAN,-EIO,-EUCLEAN,-EUCLEAN};
  assert(result==expected[which] && !starts && !stops);
  assert(closes==((which==0||which==4||which==11||which==13)?0u:1u));
  if(which<10)assert(!strstr(output,"USBHID KEY"));
  if(which==7)assert(reads==1); /* No late event publication. */
  if(which==9)assert(sleeps<10); /* Frozen clock is bounded too. */
  if(which==10||which==12)
    {
      unsigned int before=opens;
      assert(call("usbhid watch /dev/test 1 20")==-EUCLEAN && opens==before && closes==1);
      assert(quarantines==1);
      assert(call("usbhid stop")==-EUCLEAN && stops==1);
    }
  if(which==13)assert(quarantines==1 && !closes);
}
int main(void)
{
  for(unsigned int i=0;i<14;i++)
    {
      pid_t p=fork();assert(p>=0);if(!p){fault(i);_Exit(0);}
      int s;assert(waitpid(p,&s,0)==p && WIFEXITED(s) && !WEXITSTATUS(s));
    }
  const char *bad[]={"", "usbhid", "usbhid unknown", "usbhid start extra",
    "usbhid register /dev/t 1,3,0x1234,0x5678,4,9,1 32 10",
    "usbhid register /dev/t 1,3,0x1234,0x5678,4,9,1,100, 32 10",
    "usbhid register /dev/t 1,,4660,22136,4,9,1,100 32 10",
    "usbhid register /dev/t +1,3,4660,22136,4,9,1,100 32 10",
    "usbhid register /dev/t -1,3,4660,22136,4,9,1,100 32 10",
    "usbhid register /dev/t 0x,3,4660,22136,4,9,1,100 32 10",
    "usbhid register /dev/t 4294967296,3,4660,22136,4,9,1,100 32 10",
    "usbhid register /dev/t 1,3,4660,22136,4,9,1,100 0 10",
    "usbhid register /dev/t 1,3,4660,22136,4,9,1,100 256 10",
    "usbhid register /dev/t 1,3,4660,22136,4,9,1,100 32 0",
    "usbhid register /dev/t 1,3,4660,22136,4,9,1,100 32 101"};
  for(size_t i=0;i<sizeof(bad)/sizeof(bad[0]);i++)assert(call(bad[i])==-EINVAL);
  reset_output();assert(call("usbhid an-unknown-action-longer-than-sixteen")==-EINVAL);
  assert(strstr(output,"USBHID usage error=-22"));
  assert(!registers && !starts && !opens && !stops);
  registered();
  assert(call("usbhid watch /dev/other 2 20")==-ENODEV && !opens);
  assert(call("usbhid watch /dev/test 0 20")==-EINVAL && !opens);
  assert(call("usbhid watch /dev/test 33 20")==-EINVAL && !opens);
  assert(call("usbhid watch /dev/test 1 5001")==-EINVAL && !opens);
  initial_empty=2;reenter=true;
  assert(!call("usbhid watch /dev/test 2 100"));
  assert(recursive_result==-EBUSY && !stops && !starts && opens==1 && closes==1 && sleeps==2);
  assert(strstr(output,"USBHID KEY code=0x00000061 type=1") &&
         strstr(output,"USBHID KEY code=0x00000061 type=0") &&
         strstr(output,"WATCH-END events=2 error=0 close_error=0"));
  reset_output();assert(!call("usbhid status"));
  assert(strstr(output,"state=2 requested=1 closed=0") &&
         strstr(output,"operation_error=-110 cleanup_error=-5") &&
         strstr(output,"events=4294967295") && strstr(output,"queue_errors=4294967295") &&
         strstr(output,"USBHID TRANSPORT claimed=1"));
  stats_error=-EUCLEAN;assert(call("usbhid status")==-EUCLEAN);stats_error=0;
  transport_error=-EIO;assert(call("usbhid status")==-EIO);transport_error=0;
  start_error=1;assert(call("usbhid start")==-EIO);start_error=0;
  assert(!call("usbhid start"));assert(!call("usbhid stop"));
  unregister_error=-EBUSY;assert(call("usbhid unregister")==-EBUSY);unregister_error=0;
  assert(!call("usbhid unregister"));
  assert(call("usbhid watch /dev/test 1 20")==-ENODEV);
  assert(!call("usbhid register /dev/mouse 1,0,4660,22136,4,9,2,100 1 1"));
  initial_empty=0;reset_output();assert(!call("usbhid watch /dev/mouse 1 100"));
  assert(strstr(output,"USBHID MOUSE buttons=3 x=-127 y=127"));
  unsigned int start_count=starts;test_irq=true;
  assert(call("usbhid start")==-EPERM);test_irq=false;owned=true;
  assert(call("usbhid start")==-EDEADLK && starts==start_count);owned=false;
  puts("Pi 4B actual usbhid command passed: strict explicit parsing, async controls/status, both event layouts, 14 isolated watch/clock/file faults, finite waits, late-event rejection, reentry and quarantined uncertain open/close.");
  return 0;
}
