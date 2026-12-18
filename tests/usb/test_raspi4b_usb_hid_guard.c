/****************************************************************************
 * tests/usb/test_raspi4b_usb_hid_guard.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Actual selected-port BSP/owner/helper/Hub/HID/xHCI and PM coordinator/raw
 * watchdog. Only kernel, clock, MMIO/DMA and target wire replies are modeled.
 ****************************************************************************/

#define TEST_REAL_PM_GUARD 1
#define RASPI4B_HID_DIAGNOSTIC_TEST_MAIN unused_diagnostic_main
#include "test_raspi4b_usb_hid_diagnostic.c"
#include <sys/wait.h>
#include <unistd.h>
#include "drivers/watchdog/bcm2835_pm_guard.h"

static struct bcm2835_pm_guard_status_s guard_status(
  struct bcm2835_pm_wdt_s *wdt)
{
  struct bcm2835_pm_guard_status_s status;
  assert(bcm2835_pm_guard_status(wdt, &status) == 0);
  return status;
}

static void peer_init(struct bcm2835_pm_wdt_s *peer)
{
  assert(bcm2835_pm_wdt_initialize(peer, XHCI_PM_BASE, XHCI_PM_SIZE) == 0);
  assert(bcm2835_pm_wdt_start(peer, 15) == 0);
}

static void shared_success(void)
{
  unsigned int sessions = 0;
  for (unsigned int child = 0; child < 2; child++)
    for (unsigned int speed = 1; speed <= 3; speed++)
      for (unsigned int power = 0; power < 2; power++)
        for (unsigned int protocol = 1; protocol <= 2; protocol++)
          {
            diagnostic_fault = NONE;
            diagnostic_prepare(child, speed, power, protocol);
            struct bcm2835_pm_wdt_s peer;
            peer_init(&peer);
            uint64_t deadline = guard_status(&peer).earliest_counter;
            struct raspi4b_xhci_hid_result_s result;
            assert(raspi4b_xhci_hid_selftest(&plan, &result) == 0);
            assert(result.events == 2 && result.crc == plan.expected_crc);
            assert(result.host.guard_released && !result.host.watchdog_stopped);
            assert(!result.host.session_retained && !raspi4b_usb_hid_retained());
            assert(!xhci.running && watchdog && !raspi4b_xhci_owner_held());
            struct bcm2835_pm_guard_status_s status = guard_status(&peer);
            assert(status.clients == 1 && status.retained && !status.fault);
            assert(status.earliest_counter == deadline && pm_expiry <= deadline);
            assert(bcm2835_pm_wdt_keepalive(&peer) == 0);
            assert(bcm2835_pm_wdt_stop(&peer) == 0);
            assert(!watchdog && !guard_status(&peer).clients);
            sessions++;
          }
  printf("Pi 4B actual USB + PM coordinator passed: %u shared root/Hub LS/FS/HS keyboard/mouse sessions; USB guard released with peer still protected.\n",
         sessions);
}

static void retained_failure(void)
{
  diagnostic_fault = HALT_STUCK;
  diagnostic_prepare(true, 2, false, 1);
  struct bcm2835_pm_wdt_s peer;
  peer_init(&peer);
  struct raspi4b_xhci_hid_result_s result;
  assert(raspi4b_xhci_hid_selftest(&plan, &result) < 0);
  assert(!result.host.guard_released && !result.host.watchdog_stopped);
  assert(watchdog && result.host.session_retained);
  struct bcm2835_pm_guard_status_s status = guard_status(&peer);
  assert(status.clients == 2 && status.retained && !status.fault);
  fake.elapsed_us += 100000u;
  assert(bcm2835_pm_wdt_keepalive(&peer) == 0);
  status = guard_status(&peer);
  /* The peer has a fresh 15 seconds now: the other retained lease must
   * determine this older earliest deadline, independently of peer health.
   */
  assert(status.earliest_counter < test_read_cntvct_el0() + 15000000u);
  /* Let the peer renew for longer than USB's remaining original deadline.
   * Its healthy renewals may never hide the failed USB client's deadline.
   */
  while (test_read_cntvct_el0() + 1000000u < status.earliest_counter)
    {
      fake.elapsed_us += 1000000u;
      assert(bcm2835_pm_wdt_keepalive(&peer) == 0);
      assert(pm_expiry <= status.earliest_counter);
    }
  fake.elapsed_us += status.earliest_counter - test_read_cntvct_el0();
  unsigned int writes = pm_writes;
  assert(bcm2835_pm_wdt_keepalive(&peer) == -ETIMEDOUT);
  assert(pm_writes == writes && guard_status(&peer).fault);
  assert(bcm2835_pm_wdt_stop(&peer) == -EUCLEAN && pm_writes == writes);
}

int main(void)
{
  shared_success();
  pid_t child = fork();
  assert(child >= 0);
  if (child == 0) { retained_failure(); _exit(0); }
  int result;
  assert(waitpid(child, &result, 0) == child && WIFEXITED(result) &&
         WEXITSTATUS(result) == 0);
  puts("Pi 4B actual USB + PM failure passed: failed Halt retains USB lease; peer cannot feed past original deadline.");
  return 0;
}
