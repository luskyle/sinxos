/****************************************************************************
 * tests/usb/test_raspi4b_hid_board_runtime.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Actual board binding/worker/input upper/adapter/VFS, PCIe owner wrappers,
 * selected port/Hub/power/owner/helper/HID/config/xHCI and PM coordinator/raw.
 * Kernel, PCIe hardware bodies, USB/MMIO/DMA and target wire are models.
 ****************************************************************************/
#define TEST_REAL_PM_GUARD 1
#define TEST_HID_REPEAT_CONTROL 1
#define RASPI4B_HID_DIAGNOSTIC_TEST_MAIN unused_diagnostic_main
#include "test_raspi4b_usb_hid_diagnostic.c"
#include "tests/input/inputdev_fixture.h"
#include "bsp/arm64/raspi4b/src/raspi4b_usb_hid_runtime.h"
#include "bsp/arm64/raspi4b/src/raspi4b_pcie_internal.h"
#include "bsp/arm64/raspi4b/src/raspi4b_hid_inputdev_shell.h"
#include <sys/wait.h>
#include <unistd.h>

/* Deliberately keep the input kernel model in its own translation units. */
int raspi4b_hid_inputdev_register(
  const struct raspi4b_usb_hid_selector_s *,const char *,unsigned int,unsigned int);
int raspi4b_hid_inputdev_start(void);
int raspi4b_hid_inputdev_stop(void);
int raspi4b_hid_inputdev_unregister(void);

static unsigned int bridge_calls,capability_calls,owner_free_checks;
static int bridge_error,capability_error;

int raspi4b_pcie_bringup_owned(struct raspi4b_pcie_bringup_result_s *r)
{
  assert(raspi4b_xhci_owner_held() && !xhci.running);
  bridge_calls++;r->stage=1;return bridge_error;
}
int raspi4b_pcie_xhci_owned(struct raspi4b_pcie_bringup_result_s *r)
{
  assert(raspi4b_xhci_owner_held() && !xhci.running && !bridge_error);
  capability_calls++;r->stage=2;return capability_error;
}
static void no_owner(void)
{ assert(!raspi4b_xhci_owner_held());owner_free_checks++; }
static void tick(void)
{
  fake.elapsed_us+=1000;
  assert(inputdev_model_tick());no_owner();
}
static struct raspi4b_usb_hid_runtime_status_s runtime_status(void)
{
  struct raspi4b_usb_hid_runtime_status_s s;
  assert(!raspi4b_usb_hid_runtime_status(&s));return s;
}
static struct bcm2835_pm_guard_status_s peer_status(struct bcm2835_pm_wdt_s *p)
{
  struct bcm2835_pm_guard_status_s s;
  assert(!bcm2835_pm_guard_status(p,&s));return s;
}
static void preflight_rejects(void)
{
  unsigned int before=bridge_calls,writes=fake.mmio_writes,pm=pm_writes;
  struct raspi4b_pcie_bringup_result_s r;
  assert(raspi4b_pcie_bringup_selftest(&r)==-EBUSY);
  assert(raspi4b_pcie_xhci_selftest(&r)==-EBUSY);
  struct raspi4b_xhci_result_s broad;
  assert(raspi4b_xhci_selftest(&broad)==-EBUSY);
  struct raspi4b_xhci_hid_result_s hid;
  assert(raspi4b_xhci_hid_selftest(&plan,&hid)==-EBUSY);
  assert(bridge_calls==before && fake.mmio_writes==writes && pm==pm_writes);
}
static void board_prepare(bool child,unsigned int speed,bool power,unsigned int protocol)
{
  assert(!g_xhci_target_fault && !g_xhci_runtime_claimed);
  diagnostic_fault=NONE;diagnostic_prepare(child,speed,power,protocol);
  input_count=0; /* Reports are injected independently below. */
  inputdev_model_observe(no_owner);
  unsigned int writes=fake.mmio_writes,pm=pm_writes,calls=bridge_calls;
  struct raspi4b_usb_hid_selector_s selection=bh_selector;
  assert(!raspi4b_hid_inputdev_register(&selection,"/dev/hid-test",1,1));
  selection.root_port=5;selection.vendor=1; /* Registration owns a copy. */
  assert(fake.mmio_writes==writes && pm_writes==pm && bridge_calls==calls);
  assert(raspi4b_hid_inputdev_register(&bh_selector,"/dev/other",1,1)==-EALREADY);
  inputdev_model_reader_open("/dev/hid-test");
}
static void success(bool child,unsigned int speed,bool power,unsigned int protocol)
{
  board_prepare(child,speed,power,protocol);
  struct bcm2835_pm_wdt_s peer;
  assert(!bcm2835_pm_wdt_initialize(&peer,XHCI_PM_BASE,XHCI_PM_SIZE));
  assert(!bcm2835_pm_wdt_start(&peer,15));
  unsigned int bridges=bridge_calls,capabilities=capability_calls;
  assert(!raspi4b_hid_inputdev_start());tick();
  assert(bridge_calls==bridges+1 && capability_calls==capabilities+1);
  assert(runtime_status().claimed && bh.held && bh.normal==1);
  assert(peer_status(&peer).clients==2);
  preflight_rejects();
  static const uint8_t key[8]={2,0,4},mouse[3]={3,0x81,0x7f};
  bh_send(protocol==1?key:mouse,protocol==1?8:3,protocol==1?1:13);
  tick();
  if(protocol==1)assert(inputdev_model_status().pending && bh.normal==1);
  assert(!raspi4b_hid_inputdev_stop());tick();
  struct raspi4b_usb_hid_runtime_status_s r=runtime_status();
  assert(r.claimed && r.close_attempted && r.host.stopped &&
         r.host.root_power_restored && (!child || r.host.hub_port_restored));
  assert(!r.retired && !r.host.guard_released && watchdog && !xhci.running);
  assert(inputdev_model_status().pending && !inputdev_model_status().closed);
  preflight_rejects(); /* Even with controller halted and only CPU events. */
  if(protocol==1)
    {
      inputdev_model_expect_key(0xffe1,0);tick();
      inputdev_model_expect_key(0x61,0);tick();
      inputdev_model_expect_key(0x61,1);tick();
      inputdev_model_expect_key(0xffe1,1);
    }
  else
    {
      inputdev_model_expect_mouse(3,-127,127);tick();
      inputdev_model_expect_mouse(0,0,0);
    }
  r=runtime_status();
  struct inputdev_model_status_s s=inputdev_model_status();
  assert(s.closed && !s.pending && !s.operation_error && !s.cleanup_error);
  assert(s.events==(protocol==1?4u:2u) && s.releases==(protocol==1?2u:1u));
  assert(r.retired && !r.claimed && !r.host.session_retained &&
         r.host.guard_released && !r.host.watchdog_stopped);
  assert(peer_status(&peer).clients==1 && peer_status(&peer).retained && watchdog);
  assert(!inputdev_model_tick());
  inputdev_model_reader_close();
  assert(!raspi4b_hid_inputdev_unregister());inputdev_model_assert_clean();
  assert(!bcm2835_pm_wdt_stop(&peer) && !watchdog);
}
static void failed_halt(void)
{
  board_prepare(true,2,false,1);
  struct bcm2835_pm_wdt_s peer;
  assert(!bcm2835_pm_wdt_initialize(&peer,XHCI_PM_BASE,XHCI_PM_SIZE));
  assert(!bcm2835_pm_wdt_start(&peer,15));
  assert(!raspi4b_hid_inputdev_start());tick();
  diagnostic_fault=HALT_STUCK;
  assert(!raspi4b_hid_inputdev_stop());tick();
  assert(inputdev_model_status().cleanup_error && !inputdev_model_status().closed);
  struct raspi4b_usb_hid_runtime_status_s s=runtime_status();
  assert(s.claimed && s.close_attempted && !s.retired && watchdog);
  unsigned int writes=fake.mmio_writes,pm=pm_writes;
  assert(!inputdev_model_tick());
  assert(raspi4b_hid_inputdev_start()==-EUCLEAN);
  assert(raspi4b_hid_inputdev_unregister()==-EBUSY);
  struct raspi4b_pcie_bringup_result_s r;
  assert(raspi4b_pcie_bringup_selftest(&r)==-EUCLEAN);
  assert(fake.mmio_writes==writes && pm_writes==pm);
  fake.elapsed_us+=100000u;
  assert(!bcm2835_pm_wdt_keepalive(&peer));
  uint64_t deadline=peer_status(&peer).earliest_counter;
  assert(deadline<test_read_cntvct_el0()+15000000u);
  while(test_read_cntvct_el0()+1000000u<deadline)
    {
      fake.elapsed_us+=1000000u;
      assert(!bcm2835_pm_wdt_keepalive(&peer) && pm_expiry<=deadline);
    }
  fake.elapsed_us+=deadline-test_read_cntvct_el0();
  pm=pm_writes;
  assert(bcm2835_pm_wdt_keepalive(&peer)==-ETIMEDOUT && pm_writes==pm);
}
static void failed_gate(bool capability)
{
  board_prepare(false,1,true,1);
  if(capability)capability_error=-EIO;else bridge_error=-EIO;
  unsigned int writes=fake.mmio_writes,pm=pm_writes;
  assert(!raspi4b_hid_inputdev_start());tick();
  assert(inputdev_model_status().operation_error &&
         inputdev_model_status().cleanup_error && !inputdev_model_status().closed);
  assert(bridge_calls==1 && capability_calls==(capability?1u:0u));
  assert(fake.mmio_writes==writes && pm_writes==pm && !xhci.running);
  assert(!inputdev_model_tick());
}
static void clean_open_failure(enum diagnostic_fault_e fault,unsigned int point)
{
  board_prepare(true,2,false,1);
  diagnostic_fault=fault;inject_at=point;
  assert(!raspi4b_hid_inputdev_start());tick();
  struct inputdev_model_status_s s=inputdev_model_status();
  struct raspi4b_usb_hid_runtime_status_s r=runtime_status();
  assert(s.operation_error<0 && s.closed && !s.cleanup_error);
  assert(r.retired && !r.claimed && !watchdog && !xhci.running &&
         !raspi4b_usb_hid_retained());
  assert(!inputdev_model_tick());
  inputdev_model_reader_close();
  assert(!raspi4b_hid_inputdev_unregister());inputdev_model_assert_clean();
}
static void wire_failure(bool stall)
{
  board_prepare(true,3,false,1);
  assert(!raspi4b_hid_inputdev_start());tick();
  const uint8_t rollover[8]={0,0,1};
  bh_send(stall?NULL:rollover,stall?0:8,stall?6u:1u);tick();
  struct inputdev_model_status_s s=inputdev_model_status();
  assert(s.closed && !s.cleanup_error && s.operation_error==(stall?-EPIPE:-EPROTO));
  assert(!watchdog && runtime_status().retired && !inputdev_model_tick());
  inputdev_model_reader_close();
  assert(!raspi4b_hid_inputdev_unregister());inputdev_model_assert_clean();
}
static void failed_power(enum diagnostic_fault_e fault)
{
  board_prepare(true,2,false,1);
  assert(!raspi4b_hid_inputdev_start());tick();
  diagnostic_fault=fault;
  assert(!raspi4b_hid_inputdev_stop());tick();
  assert(inputdev_model_status().cleanup_error && !inputdev_model_status().closed);
  assert(watchdog && runtime_status().claimed && !inputdev_model_tick());
  unsigned int writes=pm_writes;
  assert(raspi4b_usb_hid_runtime_keepalive()==-EUCLEAN && writes==pm_writes);
}
static void failed_owner(void)
{
  board_prepare(false,1,true,1);
  assert(!raspi4b_hid_inputdev_start());tick();
  unsigned int writes=fake.mmio_writes,pm=pm_writes;
  owner_fixture.unlock_error=-EIO;owner_fixture.release_on_error=true;
  struct raspi4b_usb_hid_runtime_status_s s;
  assert(raspi4b_usb_hid_runtime_status(&s)==-EUCLEAN);
  owner_fixture.unlock_error=0;
  assert(!raspi4b_hid_inputdev_stop());tick();
  assert(inputdev_model_status().cleanup_error && !inputdev_model_status().closed);
  assert(watchdog && fake.mmio_writes==writes && pm_writes==pm);
  assert(!inputdev_model_tick());
}
static void clean_restart(unsigned int protocol)
{
  board_prepare(true,2,false,protocol);
  for(unsigned int round=0;round<2;round++)
    {
      assert(!raspi4b_hid_inputdev_start());tick();
      assert(bh.held && bh.controls==(round+1u)*(protocol==1?4u:2u));
      assert(!raspi4b_hid_inputdev_stop());tick();
      assert(inputdev_model_status().closed && !inputdev_model_status().cleanup_error);
      assert(!watchdog && !xhci.running && !raspi4b_usb_hid_retained());
      bh.held=NULL; /* Device-side pending TD is dead after proven Halt/retire. */
    }
  inputdev_model_reader_close();
  assert(!raspi4b_hid_inputdev_unregister());inputdev_model_assert_clean();
}
static void expired_peer(void)
{
  board_prepare(false,1,true,1);
  struct bcm2835_pm_wdt_s peer;
  assert(!bcm2835_pm_wdt_initialize(&peer,XHCI_PM_BASE,XHCI_PM_SIZE));
  assert(!bcm2835_pm_wdt_start(&peer,2));
  assert(!raspi4b_hid_inputdev_start());tick();
  fake.elapsed_us+=2000000u;
  unsigned int pm=pm_writes;tick();
  struct raspi4b_usb_hid_runtime_status_s r=runtime_status();
  assert(r.guard_failed && r.close_attempted && r.host.stopped && !r.retired);
  assert(inputdev_model_status().cleanup_error && !inputdev_model_status().closed);
  assert(watchdog && pm_writes==pm && !inputdev_model_tick());
}
static void failed_guard(bool stopping)
{
  board_prepare(false,1,true,1);
  if(stopping)
    {
      assert(!raspi4b_hid_inputdev_start());tick();
      /* Two keepalive writes precede the final STOP control write. */
      pm_drop_write=pm_writes+3;
      assert(!raspi4b_hid_inputdev_stop());
    }
  else
    {
      /* The retained lease must survive a lost initial reset-mode write,
       * even though the hardware never confirms that protection is armed.
       */
      pm_drop_write=pm_writes+2;
      assert(!raspi4b_hid_inputdev_start());
    }
  tick();
  struct raspi4b_usb_hid_runtime_status_s r=runtime_status();
  struct bcm2835_pm_guard_status_s guard=peer_status(&g_xhci_target_wdt);
  assert(guard.fault && guard.retained && guard.clients==1);
  assert(r.claimed && !r.retired && !r.host.guard_released);
  assert(inputdev_model_status().cleanup_error && !inputdev_model_status().closed);
  if(stopping)assert(r.host.stopped && watchdog);
  else assert(!g_hid_runtime.session.controller_attempted && !watchdog);
  unsigned int writes=fake.mmio_writes,pm=pm_writes;
  assert(!inputdev_model_tick());
  assert(raspi4b_usb_hid_runtime_keepalive()==-EUCLEAN);
  assert(fake.mmio_writes==writes && pm_writes==pm);
}
static void full_guard(void)
{
  board_prepare(false,1,true,1);
  struct bcm2835_pm_wdt_s peer[BCM2835_PM_GUARD_CLIENTS];
  for(unsigned int i=0;i<BCM2835_PM_GUARD_CLIENTS;i++)
    {
      assert(!bcm2835_pm_wdt_initialize(&peer[i],XHCI_PM_BASE,XHCI_PM_SIZE));
      assert(!bcm2835_pm_wdt_start(&peer[i],15));
    }
  unsigned int writes=fake.mmio_writes,pm=pm_writes;
  assert(!raspi4b_hid_inputdev_start());tick();
  struct raspi4b_usb_hid_runtime_status_s r=runtime_status();
  assert(inputdev_model_status().closed && !inputdev_model_status().cleanup_error);
  assert(inputdev_model_status().operation_error==-ENOSPC && r.retired);
  assert(!r.claimed && !r.host.guard_released && watchdog);
  assert(fake.mmio_writes==writes && pm_writes==pm);
  assert(peer_status(&peer[0]).clients==BCM2835_PM_GUARD_CLIENTS);
  inputdev_model_reader_close();
  assert(!raspi4b_hid_inputdev_unregister());inputdev_model_assert_clean();
  for(unsigned int i=0;i<BCM2835_PM_GUARD_CLIENTS;i++)
    { assert(!bcm2835_pm_wdt_stop(&peer[i])); }
  assert(!watchdog);
}
static void busy_helper(void)
{
  board_prepare(false,1,true,1);
  bh_start(1,0,1,false);
  const struct scsi_block_owner_s *owner=raspi4b_xhci_owner();
  assert(!owner->lock(owner->context));
  struct raspi4b_usb_hid_result_s hid;
  assert(!raspi4b_usb_hid_start(bh.device,&bh_resources,&bh_selector,&hid));
  assert(!raspi4b_usb_hid_submit());
  const uint8_t press[8]={0,0,4};
  bh_send(press,8,1);
  assert(!raspi4b_usb_hid_poll());
  assert(!owner->unlock(owner->context));
  unsigned int writes=fake.mmio_writes,pm=pm_writes;
  assert(!raspi4b_hid_inputdev_start());tick();
  assert(inputdev_model_status().closed && !inputdev_model_status().cleanup_error);
  assert(inputdev_model_status().operation_error==-EBUSY);
  assert(!runtime_status().claimed && raspi4b_usb_hid_retained() && xhci.running);
  assert(bridge_calls==0 && capability_calls==0 &&
         fake.mmio_writes==writes && pm_writes==pm);
  assert(!owner->lock(owner->context));
  struct usb_hid_boot_event_s event;
  assert(!raspi4b_usb_hid_read(&event) && event.type==USB_HID_BOOT_KEY &&
         event.usage==4 && event.value==1);
  assert(raspi4b_usb_hid_read(&event)==-EAGAIN);
  bh_end(false);
  assert(!owner->unlock(owner->context));
  inputdev_model_reader_close();
  assert(!raspi4b_hid_inputdev_unregister());inputdev_model_assert_clean();
}
static void failed_binding_unlock(void)
{
  board_prepare(false,1,true,1);
  unsigned int writes=fake.mmio_writes,pm=pm_writes;
  inputdev_model_fail_outer_unlock();
  assert(raspi4b_hid_inputdev_start()==-EUCLEAN);
  inputdev_model_clear_unlock_error();tick();
  assert(inputdev_model_status().cleanup_error && !inputdev_model_status().closed);
  assert(bridge_calls==0 && capability_calls==0 && fake.mmio_writes==writes &&
         pm_writes==pm && !watchdog && !inputdev_model_tick());
  assert(raspi4b_hid_inputdev_start()==-EUCLEAN);
}
static void late_reader(void)
{
  board_prepare(false,1,true,1);
  assert(!raspi4b_hid_inputdev_start());tick();
  assert(!raspi4b_hid_inputdev_stop());tick();
  assert(inputdev_model_status().closed && !watchdog);
  assert(!raspi4b_hid_inputdev_unregister());
  assert(raspi4b_hid_inputdev_register(&bh_selector,"/dev/hid-test",1,1)==-EBUSY);
  uint8_t bytes[32];
  /* The unlinked input inode stays alive until its last reader closes.
   * Its established disconnect contract is ENODEV after queued data drains.
   */
  assert(inputdev_model_reader_read(bytes,0)==0);
  assert(inputdev_model_reader_read(bytes,sizeof(bytes))==-ENODEV);
  inputdev_model_reader_close();
  assert(!raspi4b_hid_inputdev_register(&bh_selector,"/dev/hid-test",1,1));
  assert(!raspi4b_hid_inputdev_unregister());inputdev_model_assert_clean();
}
static void owner_admission(void)
{
  board_prepare(false,1,true,1);
  const struct scsi_block_owner_s *owner=raspi4b_xhci_owner();
  assert(!owner->lock(owner->context));
  assert(raspi4b_hid_inputdev_start()==-EDEADLK);
  assert(raspi4b_hid_inputdev_stop()==-EDEADLK);
  assert(raspi4b_hid_inputdev_unregister()==-EDEADLK);
  assert(!owner->unlock(owner->context));
  inputdev_model_reader_close();
  assert(!raspi4b_hid_inputdev_unregister());inputdev_model_assert_clean();
}

static char command_output[16384];
static size_t command_used;
static unsigned int command_reports,command_protocol;
static void command_write(void *arg,const char *data,size_t length)
{
  assert(arg==command_output && !raspi4b_xhci_owner_held());
  assert(command_used+length<sizeof(command_output));
  memcpy(command_output+command_used,data,length);
  command_used+=length;command_output[command_used]=0;
}
static const struct sinxos_shell_io_s command_io=
  {.arg=command_output,.write=command_write};
static int command_run(const char *text)
{
  char line[160];assert(strlen(text)<sizeof(line));strcpy(line,text);
  char *args[12];unsigned int count=0;char *p=strtok(line," ");
  while(p){assert(count<12);args[count++]=p;p=strtok(NULL," ");}
  return g_raspi4b_hid_command.handler(&command_io,count,args);
}
static uint64_t command_time(void)
{ return test_read_cntvct_el0()/1000u; }
static int command_sleep(unsigned int us)
{
  assert(us==10000);
  fake.elapsed_us+=us;
  if(bh.held && command_reports<2)
    {
      static const uint8_t key[8]={2,0,4},mouse[3]={3,0x81,0x7f},empty[8]={0};
      const uint8_t *report=command_reports ? empty : command_protocol==1 ? key : mouse;
      bh_send(report,command_protocol==1?8:3,command_protocol==1?1:13);
      command_reports++;
    }
  tick();
  return 0;
}
static void command_session(bool child,unsigned int speed,bool power,unsigned int protocol)
{
  diagnostic_fault=NONE;diagnostic_prepare(child,speed,power,protocol);input_count=0;
  inputdev_model_observe(no_owner);
  inputdev_model_clock(command_time,command_sleep);
  command_used=command_reports=0;command_output[0]=0;command_protocol=protocol;
  unsigned int writes=fake.mmio_writes,pm=pm_writes,bridges=bridge_calls;
  char line[160];
  snprintf(line,sizeof(line),
           "usbhid register /dev/command 1,%u,0x1234,0x5678,4,9,%u,100 32 1",
           child?3:0,protocol);
  assert(!command_run(line));
  assert(fake.mmio_writes==writes && pm_writes==pm && bridge_calls==bridges);
  assert(!command_run("usbhid start"));
  assert(fake.mmio_writes==writes && pm_writes==pm && bridge_calls==bridges);
  snprintf(line,sizeof(line),"usbhid watch /dev/command %u 2000",protocol==1?4:2);
  assert(!command_run(line));
  assert(bridge_calls==bridges+1 && command_reports==2 &&
         inputdev_model_status().events==(protocol==1?4u:2u));
  assert(strstr(command_output,protocol==1?"USBHID KEY code=0x0000ffe1 type=0":
                                        "USBHID MOUSE buttons=3 x=-127 y=127"));
  assert(strstr(command_output,protocol==1?"USBHID KEY code=0x00000061 type=1":
                                        "USBHID MOUSE buttons=0 x=0 y=0"));
  assert(!command_run("usbhid status"));
  assert(strstr(command_output,"state=2 requested=1 closed=0"));
  assert(!command_run("usbhid stop"));tick();
  assert(inputdev_model_status().closed && !inputdev_model_status().cleanup_error);
  assert(!watchdog && runtime_status().retired && !raspi4b_usb_hid_retained());
  assert(!command_run("usbhid status"));
  assert(strstr(command_output,"state=0 requested=0 closed=1") &&
         strstr(command_output,"guard_released=1 watchdog_stopped=1"));
  assert(!command_run("usbhid unregister"));inputdev_model_assert_clean();
  assert(!inputdev_model_tick());
}
static void command_failed_close(void)
{
  diagnostic_fault=NONE;diagnostic_prepare(false,1,true,1);input_count=0;
  inputdev_model_observe(no_owner);
  inputdev_model_clock(command_time,command_sleep);
  command_used=command_reports=0;command_output[0]=0;command_protocol=1;
  assert(!command_run("usbhid register /dev/command 1,0,4660,22136,4,9,1,100 32 1"));
  assert(!command_run("usbhid start"));
  inputdev_model_file_close_error(-EIO);
  assert(command_run("usbhid watch /dev/command 1 2000")==-EUCLEAN);
  unsigned int pm=pm_writes;
  tick();
  struct raspi4b_usb_hid_runtime_status_s r=runtime_status();
  assert(r.claimed && r.host.stopped && !r.retired && !r.host.guard_released);
  assert(inputdev_model_status().cleanup_error && !inputdev_model_status().closed);
  assert(watchdog && !xhci.running && pm_writes==pm && !inputdev_model_tick());
  assert(command_run("usbhid watch /dev/command 1 2000")==-EUCLEAN);
  assert(command_run("usbhid start")==-EUCLEAN && pm_writes==pm);
}
int main(void)
{
  pid_t consumer=fork();assert(consumer>=0);
  if(!consumer){command_failed_close();_Exit(0);}
  int consumer_status;
  assert(waitpid(consumer,&consumer_status,0)==consumer &&
         WIFEXITED(consumer_status) && !WEXITSTATUS(consumer_status));
  static const struct { enum diagnostic_fault_e fault;unsigned int point; } opens[]=
    {{RESOURCE,0},{APERTURE,0},{WRONG_ID,0},{HUB_MULTITT,0},{HUB_LAYOUT,0},
     {HUB_RESERVED,0},{HUB_ID,0},{CONTROL_OMIT,1},{CONTROL_SHORT,1},
     {CONTROL_OMIT,8},{CONTROL_SHORT,8},{COMMAND_FAIL,1},{COMMAND_OMIT,1}};
  unsigned int faults=3+sizeof(opens)/sizeof(opens[0])+13;
  for(unsigned int fault=0;fault<faults;fault++)
    {
      pid_t child=fork();assert(child>=0);
      if(!child)
        {
          if(fault<2)failed_gate(fault);
          else if(fault==2)failed_halt();
          else if(fault<3+sizeof(opens)/sizeof(opens[0]))
            {unsigned int i=fault-3;clean_open_failure(opens[i].fault,opens[i].point);}
          else
            {
              unsigned int i=fault-3-sizeof(opens)/sizeof(opens[0]);
              if(i<2)wire_failure(i);
              else if(i<4)failed_power(i==2?HUB_DISABLE_DROP:HUB_POWER_DROP);
              else if(i==4)failed_owner();
              else if(i==5)expired_peer();
              else if(i==6)failed_binding_unlock();
              else if(i==7)late_reader();
              else if(i==8)owner_admission();
              else if(i<11)failed_guard(i==10);
              else if(i==11)full_guard();
              else busy_helper();
            }
          _Exit(0);
        }
      int status;
      assert(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==0);
    }
  clean_restart(1);clean_restart(2);
  unsigned int sessions=0;
  for(unsigned int child=0;child<2;child++)
    for(unsigned int speed=1;speed<=3;speed++)
      for(unsigned int power=0;power<2;power++)
        for(unsigned int protocol=1;protocol<=2;protocol++)
          {success(child,speed,power,protocol);sessions++;}
  unsigned int command_sessions=0;
  for(unsigned int child=0;child<2;child++)
    for(unsigned int speed=1;speed<=3;speed++)
      for(unsigned int power=0;power<2;power++)
        for(unsigned int protocol=1;protocol<=2;protocol++)
          {command_session(child,speed,power,protocol);command_sessions++;}
  printf("Pi 4B actual board HID runtime passed: %u port/Hub/LS/FS/HS/power/keyboard/mouse sessions, 4 same-board restarts, %u isolated open/wire/PCIe/power/Halt/owner faults, CPU backpressure with retained PM peer and closed-controller reservation; %u owner-free input checks.\n",sessions,faults,owner_free_checks);
  printf("Pi 4B actual usbhid/board/worker/input/USB/PM passed: %u explicit register/start/watch/status/stop/unregister sessions, character reads of keys/mouse, CPU-only register/start request and confirmed retirement.\n",command_sessions);
  puts("Pi 4B actual usbhid failed reader close passed: file retained, one hardware Halt, no renewal or retirement, watchdog and controller reservation retained.");
  return 0;
}
