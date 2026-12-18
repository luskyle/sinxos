/****************************************************************************
 * tests/input/test_usb_hid_inputdev.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/
#include "inputdev_fixture.c"
#include <sys/wait.h>
#include <unistd.h>

enum { OPEN, SUBMIT, POLL, READ, CLOSE, RELEASE, RETIRE, KEEPALIVE, CALLBACKS };
static struct
{
  unsigned int calls[CALLBACKS];
  unsigned int failures[CALLBACKS];
  int fail, error;
  unsigned int stop_at, restart_at;
  struct usb_hid_boot_event_s events[128];
  unsigned int produced, consumed;
  bool held, closed, released, retired;
  bool endless, enospc;
} transport;
static struct usb_hid_inputdev_config_s cfg;

static struct usb_hid_inputdev_stats_s stats(void)
{
  struct usb_hid_inputdev_stats_s s;
  assert(!usb_hid_inputdev_statistics(&s));
  assert(s.active_workers==(model_running?1u:0u));return s;
}
static void push(unsigned int type,unsigned int usage,unsigned int value)
{
  assert(transport.produced<128);
  transport.events[transport.produced++]=(struct usb_hid_boot_event_s)
    {.type=type,.usage=usage,.value=value,.buttons=type==USB_HID_BOOT_MOUSE?1:0,
     .dx=type==USB_HID_BOOT_MOUSE?-4:0,.dy=type==USB_HID_BOOT_MOUSE?5:0};
}
static int callback(unsigned int which,void *arg)
{
  assert(arg==&transport && !test_locked && !critical_depth && model_running);
  transport.calls[which]++;
  if(transport.stop_at==which+1)
    {
      transport.stop_at=0;assert(!usb_hid_inputdev_stop());
    }
  if(transport.restart_at==which+1)
    {
      transport.restart_at=0;
      assert(!usb_hid_inputdev_stop());assert(!usb_hid_inputdev_start());
    }
  if(transport.fail==(int)which)
    {transport.fail=-1;transport.failures[which]++;return transport.error;}
  return 0;
}
static int t_open(void *arg)
{
  int ret=callback(OPEN,arg);
  transport.closed=false;transport.released=false;transport.retired=false;
  return ret;
}
static int t_submit(void *arg)
{
  assert(!transport.closed && !transport.held);
  int ret=callback(SUBMIT,arg);if(!ret)transport.held=true;return ret;
}
static int t_poll(void *arg)
{
  assert(transport.held && !transport.closed);
  int ret=callback(POLL,arg);if(ret)return ret;
  if(transport.enospc)return -ENOSPC;
  if(transport.endless){transport.held=false;return 0;}
  return -EAGAIN;
}
static int t_read(void *arg,struct usb_hid_boot_event_s *e)
{
  int ret=callback(READ,arg);if(ret)return ret;
  if(transport.consumed==transport.produced)return -EAGAIN;
  *e=transport.events[transport.consumed++];return 0;
}
static int t_close(void *arg)
{
  assert(!transport.closed);
  int ret=callback(CLOSE,arg);
  if(!ret){transport.closed=true;transport.held=false;}return ret;
}
static int t_release(void *arg)
{
  assert(transport.closed && !transport.released &&
         transport.consumed==transport.produced);
  int ret=callback(RELEASE,arg);
  if(!ret)
    {
      transport.released=true;
      if(cfg.protocol==USB_HID_BOOT_KEYBOARD)push(USB_HID_BOOT_KEY,4,0);
      else
        {
          push(USB_HID_BOOT_MOUSE,0,0);
          transport.events[transport.produced-1]=(struct usb_hid_boot_event_s)
            {.type=USB_HID_BOOT_MOUSE};
        }
    }
  return ret;
}
static int t_retire(void *arg)
{
  assert(transport.closed && transport.released && !transport.retired &&
         transport.consumed==transport.produced);
  int ret=callback(RETIRE,arg);if(!ret)transport.retired=true;return ret;
}
static int t_keepalive(void *arg){return callback(KEEPALIVE,arg);}

static void config(unsigned int protocol,unsigned int capacity)
{
  memset(&transport,0,sizeof(transport));transport.fail=-1;
  cfg=(struct usb_hid_inputdev_config_s)
    {.protocol=protocol,.path="/dev/hid-test",.queue_events=capacity,.interval_ms=1,
     .open=t_open,.submit=t_submit,.poll=t_poll,.read=t_read,.close=t_close,
     .release=t_release,.retire=t_retire,.keepalive=t_keepalive,.context=&transport};
}
static void tick(void){assert(inputdev_model_tick());}
static void stop(void)
{
  assert(!usb_hid_inputdev_stop());
  for(unsigned int i=0;!stats().closed && i<10;i++)tick();
  assert(stats().closed && !model_work);
}
static void validation(void)
{
  config(USB_HID_BOOT_KEYBOARD,2);
  assert(usb_hid_inputdev_statistics(NULL)==-EINVAL);
  assert(usb_hid_inputdev_statistics(&(struct usb_hid_inputdev_stats_s){0})==-ENODEV);
  assert(usb_hid_inputdev_start()==-ENODEV);
  assert(usb_hid_inputdev_stop()==-ENODEV);
  assert(usb_hid_inputdev_unregister()==-ENODEV);
  assert(usb_hid_inputdev_register(NULL)==-EINVAL);
  for(unsigned int i=0;i<16;i++)
    {
      struct usb_hid_inputdev_config_s bad=cfg;
      switch(i)
        {
          case 0:bad.protocol=0;break;case 1:bad.queue_events=0;break;
          case 2:bad.queue_events=256;break;case 3:bad.interval_ms=0;break;
          case 4:bad.interval_ms=101;break;case 5:bad.path="/dev/";break;
          case 6:bad.path="/dev/..";break;case 7:bad.path="/dev/a/b";break;
          case 8:bad.open=NULL;break;case 9:bad.submit=NULL;break;
          case 10:bad.poll=NULL;break;case 11:bad.read=NULL;break;
          case 12:bad.close=NULL;break;case 13:bad.release=NULL;break;
          case 14:bad.retire=NULL;break;case 15:bad.keepalive=NULL;break;
        }
      assert(usb_hid_inputdev_register(&bad)==-EINVAL);
    }
  test_irq=true;assert(usb_hid_inputdev_register(&cfg)==-EPERM);test_irq=false;
  force_owned=true;assert(usb_hid_inputdev_register(&cfg)==-EDEADLK);force_owned=false;
  lock_error=EINTR;assert(usb_hid_inputdev_register(&cfg)==-EIO);lock_error=0;
  create_error=true;assert(usb_hid_inputdev_register(&cfg)==-ENOMEM);create_error=false;
  publish_error=EIO;assert(usb_hid_inputdev_register(&cfg)==-EIO);publish_error=0;
  inputdev_model_assert_clean();
  assert(!usb_hid_inputdev_register(&cfg));
  assert(!usb_hid_inputdev_start());assert(!usb_hid_inputdev_stop());
  assert(model_work && !transport.calls[OPEN]);
  assert(!usb_hid_inputdev_unregister());
  assert(!transport.calls[OPEN]);inputdev_model_assert_clean();
}
static void normal(unsigned int protocol)
{
  config(protocol,1);
  assert(!usb_hid_inputdev_register(&cfg));
  assert(!transport.calls[OPEN] && !model_work);
  assert(usb_hid_inputdev_register(&cfg)==-EALREADY);
  inputdev_model_reader_open(cfg.path);
  for(unsigned int i=0;i<100;i++)
    {
      assert(!usb_hid_inputdev_start());assert(!usb_hid_inputdev_start());
      assert(queue_delay==0);tick();assert(queue_delay==1);
      assert(stats().state==USB_HID_INPUTDEV_UP);
      assert(usb_hid_inputdev_unregister()==-EBUSY);
      push(protocol==USB_HID_BOOT_KEYBOARD?USB_HID_BOOT_KEY:USB_HID_BOOT_MOUSE,
           protocol==USB_HID_BOOT_KEYBOARD?4:0,protocol==USB_HID_BOOT_KEYBOARD?1:0);
      tick();
      union{struct keyboard_event_s k;struct mouse_report_s m;} data;
      int size=protocol==USB_HID_BOOT_KEYBOARD?sizeof(data.k):sizeof(data.m);
      assert(inputdev_model_reader_read(&data,size)==size);
      if(protocol==USB_HID_BOOT_KEYBOARD)assert(data.k.code==XK_a && data.k.type==KEYBOARD_PRESS);
      else
        {
          assert(data.m.buttons==1 && data.m.x==-4 && data.m.y==5);
#ifdef CONFIG_INPUT_MOUSE_WHEEL
          assert(data.m.wheel==0);
#endif
        }
      stop();
      assert(inputdev_model_reader_read(&data,size)==size);
      if(protocol==USB_HID_BOOT_KEYBOARD)assert(data.k.type==KEYBOARD_RELEASE);
      else assert(!data.m.buttons&&!data.m.x&&!data.m.y);
      assert(inputdev_model_reader_read(&data,size)==-EAGAIN);
      assert(transport.calls[CLOSE]==i+1 && transport.calls[RETIRE]==i+1);
      /* Keep the bounded transport fixture independent of counter rollover. */
      transport.produced=transport.consumed=0;
    }
  struct usb_hid_inputdev_stats_s s=stats();
  assert(s.starts==100 && s.stops==100 && s.events==200 && s.releases==100 &&
         !s.operation_error && !s.cleanup_error);
  inputdev_model_reader_close();assert(!usb_hid_inputdev_unregister());
  assert(stats().state==USB_HID_INPUTDEV_RETIRED);inputdev_model_assert_clean();
}
static void backpressure(void)
{
  config(USB_HID_BOOT_KEYBOARD,1);assert(!usb_hid_inputdev_register(&cfg));
  inputdev_model_reader_open(cfg.path);
  push(USB_HID_BOOT_KEY,4,1);push(USB_HID_BOOT_KEY,5,1);
  assert(!usb_hid_inputdev_start());tick();
  assert(stats().events==1 && stats().pending_event && transport.consumed==2);
  unsigned int reads=transport.calls[READ],submits=transport.calls[SUBMIT];
  tick();assert(transport.calls[READ]==reads && transport.calls[SUBMIT]==submits);
  assert(!usb_hid_inputdev_stop());tick();
  assert(transport.calls[CLOSE]==1 && !stats().closed && !transport.calls[RELEASE]);
  struct keyboard_event_s e;
  assert(inputdev_model_reader_read(&e,sizeof(e))==sizeof(e)&&e.code==XK_a);
  tick();assert(transport.calls[CLOSE]==1 && transport.calls[RELEASE]==1 && stats().pending_event);
  assert(inputdev_model_reader_read(&e,sizeof(e))==sizeof(e)&&e.code==XK_b);
  tick();assert(stats().closed && transport.calls[RETIRE]==1);
  assert(inputdev_model_reader_read(&e,sizeof(e))==sizeof(e)&&e.code==XK_a&&e.type==KEYBOARD_RELEASE);
  inputdev_model_reader_close();assert(!usb_hid_inputdev_unregister());inputdev_model_assert_clean();
}
static void transitions(void)
{
  config(USB_HID_BOOT_KEYBOARD,2);assert(!usb_hid_inputdev_register(&cfg));
  assert(!usb_hid_inputdev_start());tick();
  assert(!usb_hid_inputdev_stop());assert(!usb_hid_inputdev_start());tick();
  assert(stats().closed && stats().requested_up && transport.calls[OPEN]==1);
  tick();assert(transport.calls[OPEN]==2 && !stats().closed);
  transport.restart_at=POLL+1;tick();
  assert(stats().closed && stats().requested_up);tick();
  transport.stop_at=READ+1;tick();assert(stats().closed && !stats().requested_up);
  assert(!usb_hid_inputdev_unregister());
  /* stop inside open must close that partially admitted session once. */
  config(USB_HID_BOOT_KEYBOARD,2);assert(!usb_hid_inputdev_register(&cfg));
  transport.stop_at=OPEN+1;assert(!usb_hid_inputdev_start());tick();
  assert(stats().closed && transport.calls[SUBMIT]==0 && transport.calls[CLOSE]==1);
  assert(!usb_hid_inputdev_unregister());inputdev_model_assert_clean();
}
static void budget_and_unlink(void)
{
  config(USB_HID_BOOT_KEYBOARD,1);assert(!usb_hid_inputdev_register(&cfg));
  transport.endless=true;assert(!usb_hid_inputdev_start());tick();
  assert(transport.calls[SUBMIT]==16 && transport.calls[POLL]==16 && stats().reports==16);
  transport.endless=false;transport.enospc=true;tick();
  assert(transport.calls[SUBMIT]==17 && transport.calls[POLL]==47);
  stop();assert(!usb_hid_inputdev_unregister());
  config(USB_HID_BOOT_KEYBOARD,1);assert(!usb_hid_inputdev_register(&cfg));
  inputdev_model_reader_open(cfg.path);inputdev_model_unlink(cfg.path);
  struct keyboard_lowerhalf_s replacement={0};
  assert(!keyboard_register(&replacement,cfg.path,1));
  push(USB_HID_BOOT_KEY,4,1);assert(!usb_hid_inputdev_start());tick();
  assert(!stats().closed && stats().operation_error==-ENODEV && stats().pending_event);
  inputdev_model_reader_close();tick();
  assert(stats().closed && stats().discarded_offline==2 && !stats().node_registered);
  assert(!usb_hid_inputdev_unregister());
  assert(named(cfg.path) && keyboard_event_retained(&replacement)==1);
  assert(!keyboard_unregister(&replacement,cfg.path));inputdev_model_assert_clean();
  config(USB_HID_BOOT_KEYBOARD,1);assert(!usb_hid_inputdev_register(&cfg));
  inputdev_model_reader_open(cfg.path);cancel_error=1;
  assert(!usb_hid_inputdev_unregister());cancel_error=0;
  assert(usb_hid_inputdev_register(&cfg)==-EBUSY);
  inputdev_model_reader_close();assert(!usb_hid_inputdev_register(&cfg));
  cancel_error=-ENOENT;assert(!usb_hid_inputdev_unregister());cancel_error=0;
  inputdev_model_assert_clean();
}
static void metadata_and_guard(void)
{
  config(USB_HID_BOOT_KEYBOARD,1);assert(!usb_hid_inputdev_register(&cfg));
  inputdev_model_reader_open(cfg.path);
  push(USB_HID_BOOT_KEY,0x90,1); /* explicitly unmapped usage */
  push(USB_HID_BOOT_KEY,4,1);push(USB_HID_BOOT_KEY,5,1);
  assert(!usb_hid_inputdev_start());tick();
  assert(stats().unsupported==1 && stats().pending_event && stats().events==1);
  transport.fail=KEEPALIVE;transport.error=-EIO;tick();
  assert(transport.calls[CLOSE]==1 && !transport.calls[RELEASE] &&
         transport.calls[KEEPALIVE]==2 && !stats().closed);
  tick();assert(transport.calls[KEEPALIVE]==2 && transport.calls[CLOSE]==1);
  struct keyboard_event_s e;
  assert(inputdev_model_reader_read(&e,sizeof(e))==sizeof(e)&&e.code==XK_a);
  tick();
  assert(inputdev_model_reader_read(&e,sizeof(e))==sizeof(e)&&e.code==XK_b);
  tick();
  assert(inputdev_model_reader_read(&e,sizeof(e))==sizeof(e)&&e.type==KEYBOARD_RELEASE);
  assert(stats().closed && stats().operation_error==-EIO &&
         transport.calls[KEEPALIVE]==2 && !model_work);
  assert(!usb_hid_inputdev_unregister());inputdev_model_reader_close();
  inputdev_model_assert_clean();

}
static void fault(unsigned int scenario,int error)
{
  config(USB_HID_BOOT_KEYBOARD,1);
  if(scenario==10){publish_error=-EIO;free_error=error;assert(usb_hid_inputdev_register(&cfg)==-EUCLEAN);goto retained;}
  assert(!usb_hid_inputdev_register(&cfg));
  if(scenario==8){cancel_error=error;assert(usb_hid_inputdev_unregister()==(error>0?-EIO:error));goto retained;}
  if(scenario==9){free_error=error;assert(usb_hid_inputdev_unregister()==(error>0?-EIO:error));goto retained;}
  if(scenario==11)
    {
      queue_error=error;assert(usb_hid_inputdev_start()==(error>0?-EIO:error));
      assert(stats().closed&&stats().state==USB_HID_INPUTDEV_FAULT);
      queue_error=0;assert(!usb_hid_inputdev_unregister());return;
    }
  if(scenario==12)
    {
      unlock_error=error;assert(usb_hid_inputdev_start()==-EUCLEAN);
      unlock_error=0;tick();
      assert(!transport.calls[OPEN] && !model_work);
      assert(usb_hid_inputdev_stop()==-EUCLEAN);return;
    }
  assert(!usb_hid_inputdev_start());
  if(scenario>=17 && scenario<=20)
    {
      unsigned int which=scenario<=18?SUBMIT:scenario==19?POLL:READ;
      int failure=scenario==17?-EAGAIN:-ECANCELED;
      transport.fail=which;transport.error=failure;tick();
      assert(stats().closed && stats().operation_error==failure &&
             transport.failures[which]==1 && !model_work &&
             transport.calls[CLOSE]==1 && transport.calls[RETIRE]==1);
      if(which==SUBMIT)assert(transport.calls[SUBMIT]==1);
      assert(!usb_hid_inputdev_unregister());inputdev_model_assert_clean();return;
    }
  if(scenario<8)
    {
      if(scenario==CLOSE||scenario==RELEASE||scenario==RETIRE)tick();
      transport.fail=scenario;transport.error=error;
      if(scenario==CLOSE||scenario==RELEASE||scenario==RETIRE)
        {assert(!usb_hid_inputdev_stop());}
      if(model_work)tick();
      if(!transport.calls[scenario] && !stats().closed)tick();
      assert(transport.failures[scenario]==1);
      if(scenario==CLOSE||scenario==RELEASE||scenario==RETIRE)
        {
          assert(!stats().closed && stats().cleanup_error==(error>0?-EIO:error));
          assert(!model_work);goto retained;
        }
      assert(stats().closed && stats().operation_error==(error>0?-EIO:error));
      assert(transport.calls[CLOSE]==1 && transport.calls[RETIRE]==1 && !model_work);
      assert(!usb_hid_inputdev_unregister());inputdev_model_assert_clean();return;
    }
  if(scenario==13)
    {
      queue_error=error;tick();queue_error=0;
      assert(stats().closed && stats().state==USB_HID_INPUTDEV_FAULT &&
             stats().queue_errors==1 && transport.calls[CLOSE]==1);
      assert(!usb_hid_inputdev_unregister());inputdev_model_assert_clean();return;
    }
  if(scenario==14)
    {
      inputdev_model_reader_open(cfg.path);
      push(USB_HID_BOOT_KEY,4,1);push(USB_HID_BOOT_KEY,5,1);queue_error=error;
      tick();queue_error=0;
      assert(!stats().closed && stats().cleanup_error && stats().pending_event);
      assert(transport.calls[CLOSE]==1 && !transport.calls[RELEASE]);
      goto retained;
    }
  if(scenario==16)
    {
      push(USB_HID_BOOT_MOUSE,0,0);tick();
      assert(stats().operation_error==-EPROTO && stats().cleanup_error==-EPROTO &&
             !stats().closed && stats().pending_event);
      goto retained;
    }
  assert(scenario==15);
  push(USB_HID_BOOT_ERROR,0,0);tick();
  assert(stats().error_events==1 && stats().operation_error==-EPROTO && stats().closed);
  assert(!usb_hid_inputdev_unregister());inputdev_model_assert_clean();return;
retained:
  assert(stats().cleanup_error && stats().state==USB_HID_INPUTDEV_FAULT);
  unsigned int closes=transport.calls[CLOSE],feeds=transport.calls[KEEPALIVE];
  assert(!inputdev_model_tick());
  int rejected=usb_hid_inputdev_start();
  assert(rejected==((scenario==8||scenario==9||scenario==10)?-ENODEV:-EUCLEAN));
  assert(transport.calls[CLOSE]==closes && transport.calls[KEEPALIVE]==feeds);
  assert(usb_hid_inputdev_register(&cfg)<0 && model_queue.live);
}
int main(void)
{
  /* Sticky uncertain resources deliberately survive in a separate process;
   * tests never reset production globals or retry an uncertain operation.
   */
  for(unsigned int i=0;i<21;i++)
    for(int sign=-1;sign<=1;sign+=2)
      {
        pid_t child=fork();assert(child>=0);
        if(!child){fault(i,sign*EIO);_Exit(0);}
        int status;assert(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==0);
      }
  validation();normal(USB_HID_BOOT_KEYBOARD);normal(USB_HID_BOOT_MOUSE);
  backpressure();transitions();budget_and_unlink();metadata_and_guard();
  printf("USB HID input worker passed: 200 keyboard/mouse cycles, 42 isolated faults, backpressure, release order, generation changes, callback requests, bounded polling, unlink/old files and queue teardown.\n");
  return 0;
}
