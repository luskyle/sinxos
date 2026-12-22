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

#define MAX_TAGS 64u

static bool g_enabled;
static bool g_exists;
static uint32_t g_state_extra;
static uint32_t g_rate;
static uint32_t g_minimum;
static uint32_t g_maximum;
static int g_fail_at;
static int g_set_error;
static bool g_ignore_set;
static bool g_report_requested;
static unsigned int g_bad_words_at;
static unsigned int g_bad_id_at;
static uint32_t g_state_response_extra;
static bool g_state_response_nonexistent;
static bool g_state_response_disable;
static unsigned int g_calls;
static uint32_t g_tags[MAX_TAGS];
static bool g_interrupt;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

static void reset_mock(void)
{
  g_enabled = false;
  g_exists = true;
  g_state_extra = 0;
  g_rate = 600000000u;
  g_minimum = 200000000u;
  g_maximum = 800000000u;
  g_fail_at = 0;
  g_set_error = 0;
  g_ignore_set = false;
  g_report_requested = false;
  g_bad_words_at = 0;
  g_bad_id_at = 0;
  g_state_response_extra = 0;
  g_state_response_nonexistent = false;
  g_state_response_disable = false;
  g_calls = 0;
  memset(g_tags, 0, sizeof(g_tags));
  g_interrupt = false;
}

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words)
{
  unsigned int call = g_calls + 1u;
  uint32_t state;
  uint32_t request_id;

  assert(base == 0xfe00b880u && bus_address == 0xc0100000u &&
         value != NULL && value_words == 2 && response_words != NULL);
  assert(g_calls < MAX_TAGS);
  g_tags[g_calls++] = tag;
  request_id = value[0];
  if ((int)call == g_fail_at)
    {
      return -EIO;
    }

  *response_words = call == g_bad_words_at ? 1u : 2u;
  value[0] = call == g_bad_id_at ? FIRMWARE_CLOCK_EMMC : value[0];
  switch (tag)
    {
      case 0x00030001u:
        assert(request_id == FIRMWARE_CLOCK_V3D);
        state = (g_state_response_nonexistent || !g_exists) ? 2u :
                (g_enabled ? 1u : 0u);
        value[1] = state | g_state_extra | g_state_response_extra;
        return 0;

      case 0x00038001u:
        assert(request_id == FIRMWARE_CLOCK_V3D && value[1] <= 1u);
        if (g_set_error != 0)
          {
            return g_set_error;
          }
        if (!g_ignore_set)
          {
            g_enabled = value[1] != 0;
          }
        state = (g_state_response_nonexistent || !g_exists) ? 2u :
                (g_report_requested ? value[1] :
                 (g_ignore_set ? 0u : (g_enabled ? 1u : 0u)));
        if (g_state_response_disable)
          {
            state &= ~1u;
          }
        value[1] = state | g_state_response_extra;
        return 0;

      case 0x00030002u:
        assert(request_id == FIRMWARE_CLOCK_V3D);
        value[1] = g_rate;
        return 0;

      case 0x00038002u:
        assert(request_id == FIRMWARE_CLOCK_V3D);
        g_rate = value[1];
        return 0;

      case 0x00030004u:
        assert(request_id == FIRMWARE_CLOCK_V3D);
        value[1] = g_maximum;
        return 0;

      case 0x00030007u:
        assert(request_id == FIRMWARE_CLOCK_V3D);
        value[1] = g_minimum;
        return 0;

      default:
        assert(0 && "unexpected firmware clock tag");
        return -EINVAL;
    }
}

static struct firmware_clock_s clock(void)
{
  return (struct firmware_clock_s)
    {
      .mailbox_base = 0xfe00b880u,
      .mailbox_bus_address = 0xc0100000u
    };
}

static void test_stateless(void)
{
  struct firmware_clock_s fw = clock();
  bool actual = true;

  reset_mock();
  assert(firmware_clock_set_state(NULL, FIRMWARE_CLOCK_V3D, true,
                                  &actual) == -EINVAL);
  assert(firmware_clock_set_state(&fw, 0, true, &actual) == -EINVAL);
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_COUNT, true,
                                  &actual) == -EINVAL);
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_V3D, true,
                                  NULL) == -EINVAL);
  assert(g_calls == 0);

  reset_mock();
  g_exists = false;
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_V3D, true,
                                  &actual) == -ENODEV);
  assert(actual);
  reset_mock();
  g_state_response_nonexistent = true;
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_V3D, true,
                                  &actual) == -ENODEV);
  reset_mock();
  g_state_response_extra = 4u;
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_V3D, true,
                                  &actual) == -EIO);
  reset_mock();
  g_bad_words_at = 1u;
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_V3D, true,
                                  &actual) == -EUCLEAN);
  reset_mock();
  g_bad_id_at = 1u;
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_V3D, true,
                                  &actual) == -EUCLEAN);
  reset_mock();
  g_state_response_disable = true;
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_V3D, true,
                                  &actual) == -EUCLEAN);

  reset_mock();
  g_set_error = -ETIMEDOUT;
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_V3D, true,
                                  &actual) == -ETIMEDOUT);
  reset_mock();
  g_ignore_set = true;
  g_report_requested = true;
  actual = true;
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_V3D, true,
                                  &actual) == -EAGAIN);
  assert(actual && !g_enabled);
  reset_mock();
  g_fail_at = 2;
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_V3D, true,
                                  &actual) == -EIO);

  reset_mock();
  actual = false;
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_V3D, true,
                                  &actual) == 0);
  assert(actual && g_enabled && g_calls == 2u &&
         g_tags[0] == 0x00038001u && g_tags[1] == 0x00030001u);
  reset_mock();
  g_enabled = true;
  actual = true;
  assert(firmware_clock_set_state(&fw, FIRMWARE_CLOCK_V3D, false,
                                  &actual) == 0);
  assert(!actual && !g_enabled);

  reset_mock();
  g_state_response_nonexistent = true;
  actual = true;
  assert(firmware_clock_get_state(&fw, FIRMWARE_CLOCK_V3D,
                                  &actual) == -ENODEV);
  assert(actual);
  reset_mock();
  g_state_extra = 8u;
  assert(firmware_clock_get_state(&fw, FIRMWARE_CLOCK_V3D,
                                  &actual) == -EIO);
}

static void test_sessions(void)
{
  struct firmware_clock_s fw = clock();
  struct firmware_clock_state_session_s session;
  struct firmware_clock_state_session_s other;
  struct firmware_clock_session_s rate;

  reset_mock();
  memset(&session, 0, sizeof(session));
  assert(firmware_clock_state_session_initialize(NULL, &fw,
           FIRMWARE_CLOCK_V3D) == -EINVAL);
  assert(firmware_clock_state_session_initialize(&session, NULL,
           FIRMWARE_CLOCK_V3D) == -EINVAL);
  assert(firmware_clock_state_session_initialize(&session, &fw, 0) ==
         -EINVAL);
  assert(firmware_clock_state_session_initialize(&session, &fw,
           FIRMWARE_CLOCK_COUNT) == -EINVAL);
  assert(g_calls == 0);
  assert(firmware_clock_state_session_initialize(&session, &fw,
           FIRMWARE_CLOCK_V3D) == 0);
  assert(session.identity == &session && session.ready && g_calls == 0);
  assert(firmware_clock_state_session_initialize(&session, &fw,
           FIRMWARE_CLOCK_V3D) == -EBUSY);

  assert(firmware_clock_state_session_set(&session, true) == -EINVAL);
  assert(firmware_clock_state_session_restore(&session) == -EINVAL);
  assert(firmware_clock_state_session_recover_close(&session) == -EINVAL);
  assert(firmware_clock_state_session_acquire(&session) == 0 &&
         session.acquired && !session.original_enabled &&
         !session.current_enabled && g_calls == 1u &&
         g_tags[0] == 0x00030001u);

  memset(&other, 0, sizeof(other));
  assert(firmware_clock_state_session_initialize(&other, &fw,
           FIRMWARE_CLOCK_V3D) == 0);
  assert(firmware_clock_state_session_acquire(&other) == -EBUSY);
  memset(&rate, 0, sizeof(rate));
  assert(firmware_clock_session_initialize(&rate, &fw,
           FIRMWARE_CLOCK_V3D, 400000000u, 800000000u) == 0);
  assert(firmware_clock_session_acquire(&rate) == -EBUSY && g_calls == 1u);

  g_calls = 0;
  assert(firmware_clock_state_session_set(&session, true) == 0);
  assert(g_enabled && session.current_enabled && g_calls == 3u &&
         g_tags[0] == 0x00030001u && g_tags[1] == 0x00038001u &&
         g_tags[2] == 0x00030001u);
  g_calls = 0;
  assert(firmware_clock_state_session_set(&session, true) == 0 &&
         g_calls == 1u && g_tags[0] == 0x00030001u);

  g_enabled = false;
  assert(firmware_clock_state_session_set(&session, false) == -EUCLEAN &&
         session.fault && session.last_error != 0);
  g_calls = 0;
  assert(firmware_clock_state_session_recover_close(&session) == 0 &&
         !session.acquired && !session.fault && g_calls == 1u);

  g_calls = 0;
  assert(firmware_clock_session_acquire(&rate) == 0 &&
         rate.acquired);
  assert(firmware_clock_state_session_acquire(&session) == -EBUSY);
  assert(firmware_clock_session_release(&rate) == 0 && !rate.acquired);
  assert(firmware_clock_state_session_acquire(&session) == 0);

  reset_mock();
  assert(firmware_clock_state_session_restore(&session) == 0 &&
         !session.acquired && !g_enabled && g_calls == 1u);
  assert(firmware_clock_state_session_acquire(&session) == 0);
  g_calls = 0;
  g_set_error = -EIO;
  assert(firmware_clock_state_session_set(&session, true) == -EIO &&
         session.fault);
  g_set_error = 0;
  assert(firmware_clock_state_session_recover_close(&session) == 0 &&
         !session.acquired && !g_enabled);

  reset_mock();
  assert(firmware_clock_state_session_acquire(&session) == 0);
  g_calls = 0;
  g_ignore_set = true;
  g_report_requested = true;
  assert(firmware_clock_state_session_set(&session, true) == -EAGAIN &&
         session.fault);
  g_ignore_set = false;
  g_report_requested = false;
  assert(firmware_clock_state_session_recover_close(&session) == 0 &&
         !g_enabled);

  reset_mock();
  g_enabled = true;
  assert(firmware_clock_state_session_acquire(&session) == 0 &&
         session.original_enabled && session.current_enabled);
  g_calls = 0;
  assert(firmware_clock_state_session_set(&session, false) == 0 &&
         !g_enabled);
  assert(firmware_clock_state_session_restore(&session) == 0 &&
         g_enabled && !session.acquired);

  reset_mock();
  assert(firmware_clock_state_session_acquire(&session) == 0);
  g_calls = 0;
  assert(firmware_clock_state_session_set(&session, true) == 0);
  g_enabled = false;
  assert(firmware_clock_state_session_restore(&session) == -EUCLEAN &&
         session.fault);
  assert(firmware_clock_state_session_recover_close(&session) == 0 &&
         !session.acquired && !g_enabled);

  reset_mock();
  assert(firmware_clock_state_session_acquire(&session) == 0);
  g_calls = 0;
  g_fail_at = 3;
  assert(firmware_clock_state_session_set(&session, true) == -EIO &&
         session.fault);
  g_fail_at = 0;
  assert(firmware_clock_state_session_recover_close(&session) == 0 &&
         !g_enabled);

  reset_mock();
  assert(firmware_clock_state_session_acquire(&session) == 0);
  session.busy = true;
  assert(firmware_clock_state_session_acquire(&session) == -EBUSY);
  assert(firmware_clock_state_session_set(&session, true) == -EBUSY);
  assert(firmware_clock_state_session_restore(&session) == -EBUSY);
  assert(firmware_clock_state_session_recover_close(&session) == -EBUSY);
  session.busy = false;
  g_interrupt = true;
  assert(firmware_clock_state_session_initialize(&other, &fw,
           FIRMWARE_CLOCK_V3D) == -EPERM);
  assert(firmware_clock_state_session_acquire(&session) == -EPERM);
  assert(firmware_clock_state_session_set(&session, true) == -EPERM);
  assert(firmware_clock_state_session_restore(&session) == -EPERM);
  assert(firmware_clock_state_session_recover_close(&session) == -EPERM);
  g_interrupt = false;
  assert(firmware_clock_state_session_restore(&session) == 0);

  g_calls = 0;
  g_state_response_nonexistent = true;
  assert(firmware_clock_state_session_acquire(&other) == -ENODEV &&
         !other.acquired && g_calls == 1u);

  puts("Firmware clock state session tests passed.");
}

int main(void)
{
  test_stateless();
  test_sessions();
  return 0;
}
