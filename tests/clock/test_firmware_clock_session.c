/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/clock/firmware_clock.h"
#include "drivers/mailbox/bcm2835_mailbox.h"
#include "sinxos/arch/irq.h"

static bool g_interrupt;
static uint32_t g_minimum_hz;
static uint32_t g_maximum_hz;
static uint32_t g_rate_hz;
static uint32_t g_clamp_hz;
static unsigned int g_calls;
static unsigned int g_fail_at;
static int g_set_error;
static bool g_set_error_active;
static bool g_confirm_fail;
static bool g_set_happened;

bool up_interrupt_context(void) { return g_interrupt; }

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words)
{
  assert(base == 0xfe00b880u && bus_address == 0xc0100000u &&
         value != NULL && value_words == 2 && response_words != NULL);
  g_calls++;
  if (g_fail_at != 0 && g_calls == g_fail_at)
    {
      return -ETIMEDOUT;
    }
  assert(value[0] == FIRMWARE_CLOCK_ARM);
  *response_words = 2;
  switch (tag)
    {
      case 0x00030002u:
        if (g_confirm_fail && g_set_happened)
          {
            g_confirm_fail = false;
            g_set_happened = false;
            return -ETIMEDOUT;
          }
        value[1] = g_rate_hz;
        return 0;
      case 0x00030004u:
        value[1] = g_maximum_hz;
        return 0;
      case 0x00030007u:
        value[1] = g_minimum_hz;
        return 0;
      case 0x00030047u:
        value[1] = g_rate_hz;
        return 0;
      case 0x00038002u:
        if (g_set_error_active)
          {
            g_set_error_active = false;
            return g_set_error;
          }
        g_rate_hz = g_clamp_hz != 0 ? g_clamp_hz : value[1];
        g_set_happened = true;
        value[1] = g_rate_hz;
        return 0;
      default:
        assert(0 && "unexpected firmware clock tag");
        return -EINVAL;
    }
}

static void reset_model(void)
{
  g_minimum_hz = 200000000u;
  g_maximum_hz = 800000000u;
  g_rate_hz = 600000000u;
  g_clamp_hz = 0;
  g_calls = 0;
  g_fail_at = 0;
  g_set_error = 0;
  g_set_error_active = false;
  g_confirm_fail = false;
  g_set_happened = false;
}

static bool acquired(const struct firmware_clock_session_s *session)
{
  struct firmware_clock_session_status_s status;
  assert(firmware_clock_session_status(session, &status) == 0);
  return status.acquired;
}

int main(void)
{
  struct firmware_clock_s clock =
    { 0xfe00b880u, 0xc0100000u };
  struct firmware_clock_session_s session;
  struct firmware_clock_session_s other;
  struct firmware_clock_session_status_s status;
  uint32_t actual;

  memset(&session, 0, sizeof(session));
  reset_model();
  assert(firmware_clock_session_initialize(NULL, &clock,
           FIRMWARE_CLOCK_ARM, 400000000u, 800000000u) == -EINVAL);
  assert(firmware_clock_session_initialize(&session, NULL,
           FIRMWARE_CLOCK_ARM, 400000000u, 800000000u) == -EINVAL);
  struct firmware_clock_s bad = { 0, 0xc0100000u };
  assert(firmware_clock_session_initialize(&session, &bad,
           FIRMWARE_CLOCK_ARM, 400000000u, 800000000u) == -EINVAL);
  assert(firmware_clock_session_initialize(&session, &clock, 0,
           400000000u, 800000000u) == -EINVAL);
  assert(firmware_clock_session_initialize(&session, &clock,
           FIRMWARE_CLOCK_ARM, 0, 800000000u) == -EINVAL);
  assert(firmware_clock_session_initialize(&session, &clock,
           FIRMWARE_CLOCK_ARM, 800000001u, 800000000u) == -EINVAL);
  assert(g_calls == 0);
  assert(firmware_clock_session_initialize(&session, &clock,
           FIRMWARE_CLOCK_ARM, 400000000u, 800000000u) == 0);
  assert(session.identity == &session && g_calls == 0);
  assert(firmware_clock_session_initialize(&session, &clock,
           FIRMWARE_CLOCK_ARM, 400000000u, 800000000u) == -EBUSY);
  assert(firmware_clock_session_status(&session, &status) == 0 &&
         !status.acquired && !status.fault && status.original_hz == 0);
  assert(firmware_clock_session_status(NULL, &status) == -EINVAL);
  assert(firmware_clock_session_status(&session, NULL) == -EINVAL);
  assert(firmware_clock_session_set_rate(&session, 700000000u,
           &actual) == -EINVAL);
  assert(firmware_clock_session_release(&session) == -EINVAL);
  assert(firmware_clock_session_recover_close(&session) == -EINVAL);

  reset_model();
  assert(firmware_clock_session_acquire(&session) == 0 &&
         g_calls == 5 && acquired(&session));
  assert(firmware_clock_session_recover_close(&session) == -EINVAL);
  assert(firmware_clock_session_status(&session, &status) == 0 &&
         status.clock_id == FIRMWARE_CLOCK_ARM &&
         status.minimum_hz == 400000000u &&
         status.maximum_hz == 800000000u &&
         status.original_hz == 600000000u &&
         status.current_hz == 600000000u && status.updates == 0);
  memset(&other, 0, sizeof(other));
  assert(firmware_clock_session_initialize(&other, &clock,
           FIRMWARE_CLOCK_ARM, 400000000u, 800000000u) == 0);
  assert(firmware_clock_session_acquire(&other) == -EBUSY);
  assert(g_calls == 5 && firmware_clock_session_uninitialize(&session) ==
         -EBUSY);
  assert(firmware_clock_session_uninitialize(&other) == 0);

  g_interrupt = true;
  assert(firmware_clock_session_set_rate(&session, 700000000u,
           &actual) == -EPERM);
  assert(firmware_clock_session_release(&session) == -EPERM);
  assert(firmware_clock_session_recover_close(&session) == -EPERM);
  assert(firmware_clock_session_uninitialize(&session) == -EPERM);
  g_interrupt = false;

  session.busy = true;
  assert(firmware_clock_session_acquire(&session) == -EBUSY);
  assert(firmware_clock_session_set_rate(&session, 700000000u,
           &actual) == -EBUSY);
  assert(firmware_clock_session_release(&session) == -EBUSY);
  assert(firmware_clock_session_recover_close(&session) == -EBUSY);
  assert(firmware_clock_session_uninitialize(&session) == -EBUSY);
  session.busy = false;

  assert(firmware_clock_session_set_rate(NULL, 700000000u,
           &actual) == -ENODEV);
  assert(firmware_clock_session_set_rate(&session, 700000000u,
           NULL) == -EINVAL);
  assert(firmware_clock_session_set_rate(&session, 0,
           &actual) == -EINVAL);
  g_calls = 0;
  actual = 0xdeadbeefu;
  assert(firmware_clock_session_set_rate(&session, 399999999u,
           &actual) == -ERANGE && g_calls == 0 &&
         actual == 0xdeadbeefu && !session.fault);
  assert(firmware_clock_session_set_rate(&session, 800000001u,
           &actual) == -ERANGE && g_calls == 0 &&
         actual == 0xdeadbeefu && !session.fault);

  g_calls = 0;
  assert(firmware_clock_session_set_rate(&session, 700000000u,
           &actual) == 0 && actual == 700000000u && g_calls == 7 &&
         session.current_hz == 700000000u && session.updates == 1);
  g_clamp_hz = 650000000u;
  g_calls = 0;
  assert(firmware_clock_session_set_rate(&session, 750000000u,
           &actual) == 0 && actual == 650000000u && g_calls == 7 &&
         session.current_hz == 650000000u && session.updates == 2);
  g_clamp_hz = 0;

  g_clamp_hz = 350000000u;
  g_calls = 0;
  actual = 0xdeadbeefu;
  assert(firmware_clock_session_set_rate(&session, 700000000u,
           &actual) == -EUCLEAN && actual == 0xdeadbeefu &&
         g_calls == 7 && session.fault &&
         session.current_hz == 650000000u && session.updates == 2);
  assert(firmware_clock_session_set_rate(&session, 700000000u,
           &actual) == -EUCLEAN);
  assert(firmware_clock_session_release(&session) == -EUCLEAN);
  g_clamp_hz = 0;
  g_calls = 0;
  assert(firmware_clock_session_recover_close(&session) == 0 &&
         g_calls == 7 && !session.acquired && !session.fault &&
         session.current_hz == 600000000u &&
         !acquired(&session));
  assert(firmware_clock_session_recover_close(&session) == -EINVAL);

  reset_model();
  assert(firmware_clock_session_acquire(&session) == 0);
  g_calls = 0;
  actual = 0xdeadbeefu;
  g_set_error_active = true;
  g_set_error = -EIO;
  assert(firmware_clock_session_set_rate(&session, 700000000u,
           &actual) == -EIO && actual == 0xdeadbeefu &&
         session.fault && session.current_hz == 600000000u);
  assert(firmware_clock_session_recover_close(&session) == 0 &&
         !session.fault && !session.acquired);

  reset_model();
  assert(firmware_clock_session_acquire(&session) == 0);
  g_calls = 0;
  g_confirm_fail = true;
  actual = 0xdeadbeefu;
  assert(firmware_clock_session_set_rate(&session, 700000000u,
           &actual) == -EUCLEAN && actual == 0xdeadbeefu &&
         session.fault && session.current_hz == 600000000u &&
         g_rate_hz == 700000000u);
  assert(firmware_clock_session_recover_close(&session) == 0 &&
         g_rate_hz == 600000000u && !acquired(&session));

  reset_model();
  assert(firmware_clock_session_acquire(&session) == 0);
  assert(firmware_clock_session_set_rate(&session, 700000000u,
           &actual) == 0);
  g_clamp_hz = 590000000u;
  g_calls = 0;
  assert(firmware_clock_session_release(&session) == -EUCLEAN &&
         g_calls == 7 && session.fault && session.acquired &&
         session.current_hz == 700000000u);
  g_clamp_hz = 0;
  assert(firmware_clock_session_recover_close(&session) == 0 &&
         g_rate_hz == 600000000u && !acquired(&session));
  assert(firmware_clock_session_uninitialize(&session) == 0 &&
         session.identity == NULL);
  assert(firmware_clock_session_uninitialize(&session) == -ENODEV);

  reset_model();
  memset(&other, 0, sizeof(other));
  assert(firmware_clock_session_initialize(&other, &clock,
           FIRMWARE_CLOCK_ARM, 100000000u, 800000000u) == 0);
  assert(firmware_clock_session_acquire(&other) == -ERANGE &&
         g_calls == 5 && !acquired(&other));
  assert(firmware_clock_session_uninitialize(&other) == 0);
  reset_model();
  assert(firmware_clock_session_initialize(&other, &clock,
           FIRMWARE_CLOCK_ARM, 400000000u, 900000000u) == 0);
  assert(firmware_clock_session_acquire(&other) == -ERANGE);
  assert(firmware_clock_session_uninitialize(&other) == 0);
  reset_model();
  assert(firmware_clock_session_initialize(&other, &clock,
           FIRMWARE_CLOCK_ARM, 700000000u, 800000000u) == 0);
  assert(firmware_clock_session_acquire(&other) == -ERANGE);
  assert(firmware_clock_session_uninitialize(&other) == 0);

  reset_model();
  assert(firmware_clock_session_initialize(&other, &clock,
           FIRMWARE_CLOCK_ARM, 400000000u, 800000000u) == 0);
  g_fail_at = 3;
  assert(firmware_clock_session_acquire(&other) == -ETIMEDOUT &&
         !acquired(&other) && other.last_error == -ETIMEDOUT);
  g_fail_at = 0;
  assert(firmware_clock_session_acquire(&other) == 0 && acquired(&other));
  reset_model();
  assert(firmware_clock_session_initialize(&session, &clock,
           FIRMWARE_CLOCK_ARM, 400000000u, 800000000u) == 0);
  assert(firmware_clock_session_acquire(&session) == -EBUSY);
  assert(firmware_clock_session_release(&other) == 0);
  assert(firmware_clock_session_acquire(&session) == 0);
  assert(firmware_clock_session_uninitialize(&other) == 0);
  assert(firmware_clock_session_release(&session) == 0);
  assert(firmware_clock_session_uninitialize(&session) == 0);

  puts("Firmware clock session tests passed.");
  return 0;
}
