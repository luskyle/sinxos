/****************************************************************************
 * tests/input/test_input.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Real upper half, public headers and HID adapter. Host models only OS/VFS
 * primitives; pthreads exercise blocked read/arrival/unlink races.
 ****************************************************************************/
#include "test_kernel.h"
#include <sched.h>
#include <stdatomic.h>
#include "sinxos/libs/input/keyboard.h"
#include "sinxos/libs/input/mouse.h"
#include "sinxos/libs/input/kbd_codec.h"
#include "sinxos/libs/input/virtio-input-event-codes.h"
#include "drivers/input/usb_hid_input.h"

_Thread_local bool test_irq, test_locked, force_owned;
_Thread_local mutex_t *held_mutexes[8];
_Thread_local unsigned int held_mutex_count, critical_depth;
int lock_error, unlock_error, alloc_error, sem_error;
_Thread_local int scheduler_depth;
void (*release_observer)(void);
void (*input_model_lock_observer)(void);
unsigned int allocations;
atomic_int blocked_waiters;
static int publish_error, remove_error;
static struct model_node_s
{
 struct inode inode;
 const struct file_operations *ops;
 char path[64];
 bool named;
} nodes[256];
static unsigned int node_count;

int register_driver(const char *path,const struct file_operations *ops,mode_t mode,void *priv)
{
 assert(test_locked && mode==0666 && node_count<256);
 if(publish_error)return publish_error;
 for(unsigned int i=0;i<node_count;i++)if(nodes[i].named&&!strcmp(nodes[i].path,path))return -EEXIST;
 struct model_node_s *n=&nodes[node_count++];
 n->inode.i_private=priv;n->ops=ops;n->named=true;strcpy(n->path,path);return 0;
}
static struct model_node_s *named(const char *path)
{
 for(unsigned int i=0;i<node_count;i++)if(nodes[i].named&&!strcmp(nodes[i].path,path))return &nodes[i];
 return NULL;
}
int unregister_driver(const char *path)
{
 struct model_node_s *n=named(path);if(!n)return -ENOENT;
 if(remove_error)
  {
   /* Model VFS fallback: EBUSY still removes the namespace without callback. */
   if(remove_error==-EBUSY)n->named=false;
   return remove_error;
  }
 int r=n->ops->unlink(&n->inode);if(!r)n->named=false;return r;
}
static struct file opened(struct model_node_s *n,int flags)
{
 struct file f={.f_inode=&n->inode,.f_oflags=flags};assert(n->ops->open(&f)==0);return f;
}
static unsigned int empty(struct model_node_s *n,struct file *f)
{
 unsigned char bytes[16];unsigned int count=0;
 while(n->ops->read(f,(char *)bytes,sizeof(bytes))>0)count++;
 return count;
}
static void paths_and_errors(void)
{
 struct keyboard_lowerhalf_s k={0};struct mouse_lowerhalf_s m={0};
 assert(keyboard_register(NULL,"/dev/k",1)==-EINVAL);
 const char *bad[]={"", "/dev/", "/dev/.", "/dev/..", "/tmp/k", "/dev/a/b",
 "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"};
 for(unsigned int i=0;i<sizeof(bad)/sizeof(*bad);i++)assert(keyboard_register(&k,bad[i],1)==-EINVAL);
 assert(keyboard_register(&k,"/dev/k",0)==-EINVAL);
 test_irq=true;assert(keyboard_register(&k,"/dev/k",1)==-EPERM);test_irq=false;
 lock_error=-EINTR;assert(mouse_register(&m,"/dev/m",1)==-EINTR);lock_error=0;
 alloc_error=1;assert(keyboard_register(&k,"/dev/k",1)==-ENOMEM);alloc_error=0;
 for(int sign=-1;sign<=1;sign+=2)
  {
   publish_error=sign*EIO;assert(keyboard_register(&k,"/dev/k",1)==-EIO);
   assert(!k.priv&&!allocations);publish_error=0;
  }
 assert(keyboard_unregister(&k,"/dev/k")==-ENODEV);
 assert(mouse_event_try(&m,&(struct mouse_report_s){0})==-ENODEV);
 assert(keyboard_event_retained(NULL)==-EINVAL && mouse_event_retained(NULL)==-EINVAL);
 assert(!keyboard_event_retained(&k) && !mouse_event_retained(&m));
 assert(keyboard_event_try(&k,0,0)==-EINVAL);
 assert(keyboard_event_try(&k,1,2)==-EINVAL);
 assert(mouse_event_try(&m,&(struct mouse_report_s){.buttons=8})==-EINVAL);
 assert(keyboard_register(&k,"/dev/k",2)==0);
 assert(keyboard_event_retained(&k)==1);
 assert(keyboard_register(&k,"/dev/k2",2)==-EBUSY);
 assert(mouse_register(&m,"/dev/k",2)==-EEXIST&&!m.priv);
 assert(keyboard_unregister(&k,"/dev/wrong")==-EINVAL&&named("/dev/k"));
 struct model_node_s *n=named("/dev/k");
 alloc_error=1;struct file f={.f_inode=&n->inode};assert(n->ops->open(&f)==-ENOMEM&&!f.f_priv);alloc_error=0;
 sem_error=-ENOMEM;assert(n->ops->open(&f)==-ENOMEM&&!f.f_priv);sem_error=0;
 assert(keyboard_event_try(&k,XK_a,KEYBOARD_PRESS)==0); /* no reader */
 assert(keyboard_unregister(&k,"/dev/k")==0&&!k.priv&&!allocations);
 assert(n->ops->open(&f)==-ENODEV); /* old inode held before open */
}
static void keyboard_queues(void)
{
 struct keyboard_lowerhalf_s k={0};assert(keyboard_register(&k,"/dev/key",2)==0);
 struct model_node_s *n=named("/dev/key");struct file a=opened(n,O_RDONLY|O_NONBLOCK),b=opened(n,O_RDONLY|O_NONBLOCK);
 struct keyboard_event_s e[4];memset(e,0x55,sizeof(e));
 assert(n->ops->read(&a,NULL,0)==0);
 assert(n->ops->read(&a,NULL,sizeof(e))==-EINVAL);
 assert(n->ops->read(&a,(char *)e,7)==-EINVAL);
 assert(n->ops->read(&a,(char *)e,sizeof(e))==-EAGAIN);
 assert(n->ops->write(&a,"x",1)==-ENOSYS);
 struct pollfd pa={.events=POLLIN},pb={.events=POLLIN};
 assert(n->ops->poll(&a,&pa,true)==0&&!pa.revents);
 assert(n->ops->poll(&a,&pb,true)==-EBUSY&&!pb.priv);
 assert(n->ops->poll(&b,&pa,true)==-EBUSY);
 assert(n->ops->poll(&a,&pb,false)==-EINVAL&&pa.priv);
 assert(keyboard_event_try(&k,XK_a,KEYBOARD_PRESS)==0&&(pa.revents&POLLIN));
 assert(keyboard_event_try(&k,XK_a,KEYBOARD_RELEASE)==0);
 assert(keyboard_event_try(&k,XK_b,KEYBOARD_PRESS)==-EAGAIN);
 assert(n->ops->read(&b,(char *)e,9)==8&&e[0].code==XK_a&&e[0].type==KEYBOARD_PRESS);
 assert(keyboard_event_try(&k,XK_b,KEYBOARD_PRESS)==-EAGAIN); /* a still full; b unchanged */
 assert(n->ops->read(&b,(char *)e,sizeof(e))==8&&e[0].type==KEYBOARD_RELEASE);
 assert(n->ops->read(&b,(char *)e,sizeof(e))==-EAGAIN);
 assert(n->ops->read(&a,(char *)e,sizeof(e))==16&&e[0].type==KEYBOARD_PRESS&&e[1].type==KEYBOARD_RELEASE);
 for(unsigned int i=0;i<1000;i++)
  {
   uint32_t type=i&1u;
   assert(keyboard_event_try(&k,XK_b,type)==0);
   assert(n->ops->read(&a,(char *)e,8)==8&&e[0].code==XK_b&&e[0].type==type);
   assert(n->ops->read(&b,(char *)e,8)==8&&e[0].code==XK_b&&e[0].type==type);
  }
 assert(n->ops->poll(&a,&pa,false)==0&&!pa.priv);
 assert(keyboard_event_try(&k,XK_c,0)==0);
 pa.revents=0;assert(n->ops->poll(&a,&pa,true)==0&&(pa.revents&POLLIN));
 assert(keyboard_unregister(&k,"/dev/key")==0&&k.priv&&!named("/dev/key"));
 assert((pa.revents&(POLLIN|POLLHUP))==(POLLIN|POLLHUP));
 assert(keyboard_event_try(&k,XK_d,0)==-ENODEV);
 assert(keyboard_register(&k,"/dev/new",2)==-EBUSY);
 assert(n->ops->read(&a,(char *)e,sizeof(e))==8&&e[0].code==XK_c);
 assert(n->ops->read(&a,(char *)e,sizeof(e))==-ENODEV);
 struct file late={.f_inode=&n->inode};assert(n->ops->open(&late)==-ENODEV);
 assert(n->ops->poll(&a,&pa,false)==0);
 assert(n->ops->close(&a)==0&&k.priv);
 assert(n->ops->close(&b)==0&&!k.priv&&!allocations);
 assert(n->ops->open(&late)==-ENODEV);
 assert(keyboard_register(&k,"/dev/key",1)==0);
 assert(keyboard_unregister(&k,"/dev/key")==0&&!allocations);
}
static void mouse_and_adapter(void)
{
 struct keyboard_lowerhalf_s k={0};struct mouse_lowerhalf_s m={0};
 assert(keyboard_register(&k,"/dev/k-adapt",1)==0);
 assert(mouse_register(&m,"/dev/m-adapt",1)==0);
 struct model_node_s *kn=named("/dev/k-adapt"),*mn=named("/dev/m-adapt");
 struct file kf=opened(kn,O_RDONLY|O_NONBLOCK),mf=opened(mn,O_RDONLY|O_NONBLOCK);
 struct file bad={.f_inode=&mn->inode,.f_oflags=O_RDWR};assert(mn->ops->open(&bad)==-EACCES);
 struct usb_hid_boot_event_s event={.type=USB_HID_BOOT_KEY,.usage=4,.value=1};
 assert(usb_hid_input_event(&k,&m,&event)==0);
 event.value=0;assert(usb_hid_input_event(&k,&m,&event)==-EAGAIN);
 struct keyboard_event_s key;assert(kn->ops->read(&kf,(char *)&key,sizeof(key))==sizeof(key));
 assert(key.code==0x61&&key.type==0);
 assert(usb_hid_input_event(&k,&m,&event)==0);
 assert(kn->ops->read(&kf,(char *)&key,sizeof(key))==sizeof(key)&&key.code==0x61&&key.type==1);
 uint32_t guard=0xdeadbeef;assert(usb_hid_input_keysym(4,NULL)==-EINVAL);
 /* Independent USB HID usage->numeric X11 fixtures, including all 256 codes. */
 static const uint32_t special[256]={
 [0x27]=0x30,[0x28]=0xff0d,[0x29]=0xff1b,[0x2a]=0xff08,[0x2b]=0xff09,
 [0x2c]=0x20,[0x2d]=0x2d,[0x2e]=0x3d,[0x2f]=0x5b,[0x30]=0x5d,[0x31]=0x5c,
 [0x33]=0x3b,[0x34]=0x27,[0x35]=0x60,[0x36]=0x2c,[0x37]=0x2e,[0x38]=0x2f,
 [0x39]=0xffe5,[0x46]=0xff61,[0x47]=0xff14,[0x48]=0xff13,[0x49]=0xff63,
 [0x4a]=0xff50,[0x4b]=0xff55,[0x4c]=0xffff,[0x4d]=0xff57,[0x4e]=0xff56,
 [0x4f]=0xff53,[0x50]=0xff51,[0x51]=0xff54,[0x52]=0xff52,[0x53]=0xff7f,
 [0x54]=0xffaf,[0x55]=0xffaa,[0x56]=0xffad,[0x57]=0xffab,[0x58]=0xff8d,
 [0x59]=0xffb1,[0x5a]=0xffb2,[0x5b]=0xffb3,[0x5c]=0xffb4,[0x5d]=0xffb5,
 [0x5e]=0xffb6,[0x5f]=0xffb7,[0x60]=0xffb8,[0x61]=0xffb9,[0x62]=0xffb0,
 [0x63]=0xffae,[0x65]=0xff67,[0x66]=0x1008ff2a,[0x67]=0xffbd,
 [0xe0]=0xffe3,[0xe1]=0xffe1,[0xe2]=0xffe9,[0xe3]=0xffeb,
 [0xe4]=0xffe4,[0xe5]=0xffe2,[0xe6]=0xffea,[0xe7]=0xffec};
 for(unsigned int u=0;u<256;u++)
  {
   uint32_t expected=special[u];
   if(u>=4&&u<=29)expected=0x61+u-4;
   if(u>=30&&u<=38)expected=0x31+u-30;
   if(u>=0x3a&&u<=0x45)expected=0xffbe + u - 0x3a;
   if(u>=0x68&&u<=0x73)expected=0xffca + u - 0x68;
   guard=0xdeadbeef;int r=usb_hid_input_keysym(u,&guard);
   assert(expected?(r==0&&guard==expected):(r==-ENOTSUP&&guard==0xdeadbeef));
   event=(struct usb_hid_boot_event_s){.type=USB_HID_BOOT_KEY,.usage=u,.value=1};
   r=usb_hid_input_event(&k,&m,&event);
   if(expected)
    {
     assert(!r&&kn->ops->read(&kf,(char *)&key,sizeof(key))==sizeof(key));
     assert(key.code==expected&&key.type==0);
    }
   else assert(r==-ENOTSUP&&kn->ops->read(&kf,(char *)&key,sizeof(key))==-EAGAIN);
  }
 event=(struct usb_hid_boot_event_s){.type=USB_HID_BOOT_MOUSE,.buttons=7,.dx=-32768,.dy=32767};
 assert(usb_hid_input_event(&k,&m,&event)==0);
 assert(usb_hid_input_event(&k,&m,&event)==-EAGAIN);
 struct mouse_report_s report;
 assert(mn->ops->read(&mf,(char *)&report,sizeof(report))==sizeof(report));
 assert(report.buttons==7&&report.x==-32768&&report.y==32767);
#ifdef CONFIG_INPUT_MOUSE_WHEEL
 assert(report.wheel==0);
#endif
 assert(((unsigned char *)&report)[1]==0); /* padding never copied from stack */
 memset(&report,0xa5,sizeof(report));report.buttons=1;report.x=-1;report.y=2;
 mouse_event(m.priv,&report);memset(&report,0,sizeof(report));
 assert(mn->ops->read(&mf,(char *)&report,sizeof(report))==sizeof(report));
 assert(report.buttons==1&&report.x==-1&&report.y==2&&((unsigned char *)&report)[1]==0);
 event.type=USB_HID_BOOT_ERROR;assert(usb_hid_input_event(&k,&m,&event)==-EPROTO);
 for(unsigned int i=0;i<7;i++)
  {
   event=(struct usb_hid_boot_event_s){.type=USB_HID_BOOT_KEY,.usage=4,.value=1};
   if(i==0)event.type=99;
   if(i==1)event.value=2;
   if(i==2)event.buttons=1;
   if(i==3)event.dx=1;
   if(i==4)event.dy=1;
   if(i==5)event.type=USB_HID_BOOT_MOUSE;
   assert(usb_hid_input_event(i==6?NULL:&k,&m,&event)==-EINVAL);
  }
 assert(usb_hid_input_event(&k,&m,NULL)==-EINVAL);
 assert(mn->ops->close(&mf)==0&&kn->ops->close(&kf)==0);
 assert(mouse_unregister_checked(&m,"/dev/m-adapt")==0);
 assert(keyboard_unregister(&k,"/dev/k-adapt")==0&&!allocations);
 mouse_event(NULL,&report);mouse_event((void *)1,&report);
 assert(keyboard_translate_virtio_code(KEY_F24)==KEYCODE_F24);
}
static struct keyboard_lowerhalf_s callback_keyboard;
static unsigned int opened_count,closed_count,written_count;
static bool remove_on_open;
static int lower_error, close_error;
static int lower_open(struct keyboard_lowerhalf_s *lower)
{
 assert(!test_locked&&lower==&callback_keyboard);opened_count++;
 assert(keyboard_event_try(lower,XK_z,0)==0);
 if(remove_on_open)assert(keyboard_unregister(lower,"/dev/callback")==0);
 return lower_error;
}
static int lower_close(struct keyboard_lowerhalf_s *lower)
{assert(!test_locked&&lower==&callback_keyboard);closed_count++;return close_error;}
static ssize_t lower_write(struct keyboard_lowerhalf_s *lower,const char *b,size_t n)
{assert(!test_locked&&lower==&callback_keyboard&&b&&n==2);written_count++;assert(keyboard_event_try(lower,XK_y,0)==0);return n;}
static void callbacks(void)
{
 callback_keyboard=(struct keyboard_lowerhalf_s){.open=lower_open,.close=lower_close,.write=lower_write};
 assert(keyboard_register(&callback_keyboard,"/dev/callback",2)==0);
 struct model_node_s *n=named("/dev/callback");struct file f=opened(n,O_RDWR|O_NONBLOCK);
 assert(opened_count==1&&!empty(n,&f));
 assert(n->ops->write(&f,"ab",2)==2&&written_count==1&&empty(n,&f)==1);
 assert(n->ops->close(&f)==0&&closed_count==1);
 lower_error=-EIO;f=(struct file){.f_inode=&n->inode};assert(n->ops->open(&f)==-EIO&&!f.f_priv);
 lower_error=EIO;assert(n->ops->open(&f)==-EIO&&!f.f_priv);lower_error=0;
 remove_on_open=true;assert(n->ops->open(&f)==-ENODEV&&!f.f_priv);
 assert(opened_count==4&&closed_count==2&&!callback_keyboard.priv&&!allocations);
 remove_on_open=false;
}
struct blocked_s { struct model_node_s *node;struct file *file;ssize_t ret;struct keyboard_event_s event;atomic_bool started; };
static void *blocked_read(void *arg)
{
 struct blocked_s *b=arg;atomic_store(&b->started,true);
 b->ret=b->node->ops->read(b->file,(char *)&b->event,sizeof(b->event));return NULL;
}
static void blocked_races(void)
{
 for(unsigned int round=0;round<100;round++)
  {
   struct keyboard_lowerhalf_s k={0};assert(keyboard_register(&k,"/dev/block",4)==0);
   struct model_node_s *n=named("/dev/block");struct file f=opened(n,O_RDONLY);
   struct blocked_s args[2]={{.node=n,.file=&f},{.node=n,.file=&f}};pthread_t threads[2];
   for(unsigned int i=0;i<2;i++)assert(!pthread_create(&threads[i],NULL,blocked_read,&args[i]));
   while(atomic_load(&blocked_waiters)!=2)sched_yield();
   if(round&1u)
    {
     assert(keyboard_event_try(&k,XK_a,0)==0);
     assert(keyboard_event_try(&k,XK_b,1)==0);
    }
   else assert(keyboard_unregister(&k,"/dev/block")==0);
   for(unsigned int i=0;i<2;i++)assert(!pthread_join(threads[i],NULL));
   if(round&1u)
    {
     assert(args[0].ret==8&&args[1].ret==8);
     assert(args[0].event.code!=args[1].event.code);
     assert(keyboard_unregister(&k,"/dev/block")==0);
    }
   else assert(args[0].ret==-ENODEV&&args[1].ret==-ENODEV);
   assert(n->ops->close(&f)==0&&!k.priv&&!allocations);
  }
}
static void limits(void)
{
 struct mouse_lowerhalf_s m={0};assert(mouse_register(&m,"/dev/limit",255)==0);
 struct model_node_s *n=named("/dev/limit");struct file f[17];
 for(unsigned int i=0;i<16;i++)f[i]=opened(n,O_RDONLY|O_NONBLOCK);
 f[16]=(struct file){.f_inode=&n->inode};assert(n->ops->open(&f[16])==-EMFILE);
 for(unsigned int i=0;i<255;i++)assert(mouse_event_try(&m,&(struct mouse_report_s){.buttons=i&7u,.x=i})==0);
 assert(mouse_event_try(&m,&(struct mouse_report_s){0})==-EAGAIN);
 for(unsigned int j=0;j<16;j++)
  {
   struct mouse_report_s report[255];assert(n->ops->read(&f[j],(char *)report,sizeof(report))==sizeof(report));
   for(unsigned int i=0;i<255;i++)assert(report[i].x==(int)i&&report[i].buttons==(i&7u));
   assert(n->ops->close(&f[j])==0);
  }
 assert(mouse_unregister_checked(&m,"/dev/limit")==0&&!allocations);
}
static void device_limit(void)
{
 struct mouse_lowerhalf_s m[17]={0};char path[32];
 for(unsigned int i=0;i<16;i++)
  { snprintf(path,sizeof(path),"/dev/many%u",i);assert(mouse_register(&m[i],path,1)==0); }
 assert(mouse_register(&m[16],"/dev/too-many",1)==-ENOSPC&&!m[16].priv);
 for(unsigned int i=0;i<16;i++)
  { snprintf(path,sizeof(path),"/dev/many%u",i);assert(mouse_unregister_checked(&m[i],path)==0); }
 assert(!allocations);
}
static struct keyboard_lowerhalf_s global_failure, unexpected_publish;
static struct file failed_file;
static struct pollfd failed_poll;
static void observe_quarantine(void)
{
 assert(!test_locked&&!scheduler_depth);
 assert(keyboard_register(&unexpected_publish,"/dev/must-not-publish",1)==-EUCLEAN);
 assert(!unexpected_publish.priv);
}
static void quarantine(void)
{
 /* Uncertain VFS removal must retain its tombstone; keep lower objects
  * resident too. An explicit test-side unlink is not production recovery.
  */
 static struct keyboard_lowerhalf_s k[3];
 const int errors[]={-EIO,-EBUSY,EIO};
 for(unsigned int i=0;i<3;i++)
  {
   char path[32];snprintf(path,sizeof(path),"/dev/fault%u",i);
   assert(keyboard_register(&k[i],path,2)==0);
   struct model_node_s *n=named(path);struct file f=opened(n,O_RDONLY|O_NONBLOCK);
   struct pollfd poll={.events=POLLIN};assert(n->ops->poll(&f,&poll,true)==0);
   remove_error=errors[i];assert(keyboard_unregister(&k[i],path)==(errors[i]<0?errors[i]:-EIO));
   remove_error=0;
   assert(k[i].priv&&(poll.revents&(POLLERR|POLLHUP))==(POLLERR|POLLHUP));
   assert(keyboard_event_try(&k[i],XK_a,0)==-EUCLEAN);
   assert(keyboard_unregister(&k[i],path)==-EUCLEAN);
   assert(keyboard_register(&k[i],"/dev/reuse",2)==-EBUSY);
   struct keyboard_event_s e;assert(n->ops->read(&f,(char *)&e,sizeof(e))==-EUCLEAN);
   assert(n->ops->close(&f)==0);
   assert(n->ops->unlink(&n->inode)==0&&!n->inode.i_private);n->named=false;
  }
 assert(keyboard_register(&callback_keyboard,"/dev/callback",2)==0);
 struct model_node_s *n=named("/dev/callback");struct file a=opened(n,O_RDONLY|O_NONBLOCK),b=opened(n,O_RDONLY|O_NONBLOCK);
 struct pollfd p={.events=POLLIN};assert(n->ops->poll(&b,&p,true)==0);
 close_error=-EIO;assert(n->ops->close(&a)==-EIO&&callback_keyboard.priv);
 assert((p.revents&POLLERR)&&keyboard_event_try(&callback_keyboard,XK_a,0)==-EUCLEAN);
 close_error=0;assert(n->ops->close(&b)==0);
 assert(n->ops->unlink(&n->inode)==0);n->named=false;
 assert(callback_keyboard.priv&&allocations==4);
 assert(keyboard_register(&global_failure,"/dev/global-failure",2)==0);
 struct model_node_s *failed_node=named("/dev/global-failure");
 failed_file=opened(failed_node,O_RDONLY|O_NONBLOCK);failed_poll.events=POLLIN;
 assert(failed_node->ops->poll(&failed_file,&failed_poll,true)==0);
 force_owned=true;assert(keyboard_event_try(&global_failure,XK_a,0)==-EDEADLK);force_owned=false;
 release_observer=observe_quarantine;unlock_error=-EIO;
 assert(keyboard_event_try(&global_failure,XK_a,0)==-EUCLEAN);
 unlock_error=0;assert(!release_observer&&!test_locked&&!scheduler_depth);
 assert(keyboard_unregister(&global_failure,"/dev/global-failure")==-EUCLEAN);
 assert(allocations==6&&(failed_poll.revents&(POLLERR|POLLHUP))==(POLLERR|POLLHUP));
}
int main(void)
{
 paths_and_errors();keyboard_queues();mouse_and_adapter();callbacks();blocked_races();limits();device_limit();
 assert(!test_locked&&!allocations);quarantine();
 printf("OS input upper/HID adapter passed: 100 two-reader races, 256 independent mappings; atomic queue backpressure, complete records, callback reentry, unlink/HUP and late-inode lifetime verified.\n");
 return 0;
}
