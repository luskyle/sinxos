/****************************************************************************
 * tests/usb/test_raspi4b_hid_inputdev.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Real worker -> BSP helper -> shared owner -> HID class -> xHCI and real OS
 * input upper/adapter/VFS reads. Board port/power/watchdog binding is NOT
 * provided here: only the explicit already-addressed transport is composed.
 ****************************************************************************/
#define RASPI4B_HID_TEST_MAIN raspi4b_hid_session_base_main
#include "test_raspi4b_usb_hid.c"
#include "tests/input/inputdev_fixture.h"
#include <sys/wait.h>
#include <unistd.h>

static const struct scsi_block_owner_s *runtime_owner;
static unsigned int closes,retires,feeds,owner_checks;
static bool guard;

static void no_owner(void)
{
  assert(!raspi4b_xhci_owner_held());owner_checks++;
}
static void acquire(void)
{
  no_owner();assert(!runtime_owner->lock(runtime_owner->context));
}
static int drop(int ret)
{
  int sync=runtime_owner->unlock(runtime_owner->context);assert(!sync);
  return ret;
}
static int open_runtime(void *context)
{
  assert(context==&bh && !guard);guard=true;
  acquire();struct raspi4b_usb_hid_result_s result;
  return drop(bh_open(&result));
}
static int submit_runtime(void *context)
{
  assert(context==&bh && guard);acquire();
  return drop(raspi4b_usb_hid_submit());
}
static int poll_runtime(void *context)
{
  assert(context==&bh && guard);acquire();
  return drop(raspi4b_usb_hid_poll());
}
static int read_runtime(void *context,struct usb_hid_boot_event_s *e)
{
  assert(context==&bh && guard);acquire();
  int ret=raspi4b_usb_hid_read(e);
  /* The helper can retain pre-bind DMA with no class input object. ENODEV
   * here means no readable class; retire still proves the DMA lifetime.
   */
  if(ret==-ENODEV)ret=-EAGAIN;
  return drop(ret);
}
static int close_runtime(void *context)
{
  assert(context==&bh && guard);acquire();closes++;
  int ret=xhci_device_close(bh.device);
  int sync=xhci_stop(&xhci);
  return drop(ret?ret:sync);
}
static int release_runtime(void *context)
{
  assert(context==&bh && guard && !xhci.running);acquire();
  int ret=raspi4b_usb_hid_release();
  if(ret==-ENODEV)ret=0;
  return drop(ret);
}
static int retire_runtime(void *context)
{
  assert(context==&bh && guard && !xhci.running);acquire();retires++;
  int ret=raspi4b_usb_hid_retire();
  if(!ret)guard=false;
  return drop(ret);
}
static int keepalive_runtime(void *context)
{
  assert(context==&bh && guard);no_owner();feeds++;return 0;
}
static void run_tick(void)
{
  assert(inputdev_model_tick());no_owner();
}
static void begin(unsigned int speed,unsigned int topology,unsigned int protocol)
{
  acquire();bh_start(speed,topology,protocol,false);assert(!drop(0));
  closes=retires=feeds=0;assert(!guard);
  const struct inputdev_model_ops_s ops=
    {open_runtime,submit_runtime,poll_runtime,read_runtime,close_runtime,
     release_runtime,retire_runtime,keepalive_runtime,&bh};
  assert(!inputdev_model_register(protocol,1,&ops,no_owner));
  inputdev_model_reader_open("/dev/hid-test");
}
static void end(void)
{
  struct inputdev_model_status_s s=inputdev_model_status();
  assert(s.closed && !s.pending && !s.cleanup_error && closes==1 && retires==1 &&
         !guard && feeds && !raspi4b_usb_hid_retained());
  assert(!inputdev_model_tick());
  inputdev_model_reader_close();
  assert(!usb_hid_inputdev_unregister());inputdev_model_assert_clean();
}
static void actual_success(unsigned int protocol)
{
  assert(!usb_hid_inputdev_start());run_tick();
  assert(bh.normal==1 && bh.held);
  acquire();
  const uint8_t key[8]={2,0,4},mouse[3]={3,0x81,0x7f};
  bh_send(protocol==1?key:mouse,protocol==1?8:3,protocol==1?1:13);
  assert(!drop(0));run_tick();
  if(protocol==1)
    {
      assert(inputdev_model_status().pending && bh.normal==1);
      /* Independent expected X11 Shift_L and 'a', OS press/release values. */
      inputdev_model_expect_key(0xffe1,0);run_tick();
    }
  assert(bh.normal==2 && bh.held);
  assert(!usb_hid_inputdev_stop());run_tick();
  struct inputdev_model_status_s s=inputdev_model_status();
  assert(!s.closed && s.pending && closes==1 && !retires && guard);
  if(protocol==1)
    {
      inputdev_model_expect_key(0x61,0);run_tick();
      inputdev_model_expect_key(0x61,1);run_tick();
      inputdev_model_expect_key(0xffe1,1);
    }
  else
    {
      inputdev_model_expect_mouse(3,-127,127);run_tick();
      inputdev_model_expect_mouse(0,0,0);
    }
  s=inputdev_model_status();
  assert(s.events==(protocol==1?4u:2u) && s.releases==(protocol==1?2u:1u) &&
         !s.operation_error);
  end();
}
static void actual_failure(bool open_error)
{
  if(open_error){bh.fail_at=1;bh.fail_mode=0;}
  assert(!usb_hid_inputdev_start());run_tick();
  if(!open_error)
    {
      acquire();bh_send(NULL,0,6);assert(!drop(0));run_tick();
    }
  struct inputdev_model_status_s s=inputdev_model_status();
  assert(s.closed && s.operation_error<0 && !s.events);
  if(!open_error)assert(s.operation_error==-EPIPE && !s.errors && bh.normal==1);
  end();
}
static void actual_cleanup_failure(unsigned int protocol)
{
  begin(1,1,protocol);assert(!usb_hid_inputdev_start());run_tick();
  fake.command_fail_type=10;fake.halt_stuck=true;
  assert(!usb_hid_inputdev_stop());run_tick();
  struct inputdev_model_status_s s=inputdev_model_status();
  assert(!s.closed && s.cleanup_error<0 && closes==1 && !retires &&
         guard && raspi4b_usb_hid_retained());
  unsigned int writes=fake.mmio_writes,previous_feeds=feeds;
  assert(!inputdev_model_tick() && usb_hid_inputdev_start()==-EUCLEAN &&
         usb_hid_inputdev_unregister()==-EBUSY);
  assert(writes==fake.mmio_writes && previous_feeds==feeds);
}
int main(void)
{
  runtime_owner=raspi4b_xhci_owner();
  for(unsigned int protocol=1;protocol<=2;protocol++)
    {
      pid_t child=fork();assert(child>=0);
      if(!child){actual_cleanup_failure(protocol);_Exit(0);}
      int status;
      assert(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==0);
    }
  for(unsigned int protocol=1;protocol<=2;protocol++)
    {
      for(unsigned int speed=1;speed<=3;speed++)
        for(unsigned int topology=0;topology<=2;topology++)
          {begin(speed,topology,protocol);actual_success(protocol);}
      for(unsigned int failure=0;failure<2;failure++)
        {begin(1,1,protocol);actual_failure(failure);}
    }
  printf("Pi 4B actual worker/input/BSP/owner/HID/xHCI passed: 18 LS/FS/HS root/TT sessions, 4 wire failures, 2 isolated close/Halt failures, %u owner-free input-lock checks; backpressure and close/drain/release/retire verified.\n",owner_checks);
  return 0;
}
