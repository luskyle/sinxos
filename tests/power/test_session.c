/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "drivers/mailbox/bcm2835_mailbox.h"
#include "drivers/power/raspi_firmware_power_session.h"

static bool g_exists;
static bool g_state_on;
static int g_get_error;
static int g_set_error;
static bool g_ignore_set;
static unsigned int g_reads;
static unsigned int g_writes;
static bool g_interrupt;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words_out)
{
  assert(base == 0xfe00b880u && bus_address == 0xc0100000u &&
         value_words == 2 && value[0] == 6u);
  if (tag == 0x00030030u)
    {
      g_reads++;
      if (g_get_error < 0)
        {
          return g_get_error;
        }
    }
  else
    {
      assert(tag == 0x00038030u && value[1] <= 1u);
      g_writes++;
      if (g_set_error < 0)
        {
          return g_set_error;
        }
      if (!g_ignore_set)
        {
          g_state_on = value[1] != 0;
        }
      /* Firmware SET is followed by a GET in the provider. */
      *response_words_out = 2;
      value[0] = 6;
      value[1] = 1;
      return 0;
    }
  *response_words_out = 2;
  value[0] = 6;
  value[1] = g_exists ? (g_state_on ? 1u : 0u) : UINT32_MAX;
  return 0;
}

static void reset(void)
{
  g_exists = true;
  g_state_on = false;
  g_get_error = 0;
  g_set_error = 0;
  g_ignore_set = false;
  g_reads = 0;
  g_writes = 0;
  g_interrupt = false;
}

int main(void)
{
  struct raspi_firmware_power_s power;
  struct raspi_firmware_power_session_s session;
  assert(raspi_firmware_power_initialize(&power, 0xfe00b880u,
                                          0xc0100000u) == 0);

  reset();
  memset(&session, 0, sizeof(session));
  assert(raspi_firmware_power_session_initialize(NULL, &power, 0x20u, 5) ==
         -EINVAL);
  assert(raspi_firmware_power_session_initialize(&session, NULL, 0x20u, 5) ==
         -EINVAL);
  assert(raspi_firmware_power_session_initialize(&session, &power, 0x20u, 6) ==
         -EINVAL);
  assert(raspi_firmware_power_session_initialize(&session, &power, 0x20u, 5) ==
         0);
  assert(session.identity == &session && session.ready &&
         !session.original_on && !session.current_on &&
         g_reads == 1 && g_writes == 0);
  assert(raspi_firmware_power_session_initialize(&session, &power, 0x20u, 5) ==
         -EBUSY);

  assert(raspi_firmware_power_session_set(&session, false) == 0 &&
         g_writes == 0 && g_reads == 2);
  assert(raspi_firmware_power_session_set(&session, true) == 0 &&
         g_state_on && session.current_on && g_writes == 1);
  assert(raspi_firmware_power_session_set(&session, true) == 0 &&
         g_writes == 1);
  assert(raspi_firmware_power_session_restore(&session) == 0 &&
         !g_state_on && !session.current_on && !session.fault &&
         g_writes == 2);
  assert(raspi_firmware_power_session_set(&session, true) == 0);
  assert(raspi_firmware_power_session_close(&session) == 0 &&
         !g_state_on && session.identity == NULL && session.ready == false);
  assert(raspi_firmware_power_session_close(&session) == -ENODEV);

  /* An external state change is never overwritten by healthy operations. */
  reset();
  memset(&session, 0, sizeof(session));
  assert(raspi_firmware_power_session_initialize(&session, &power, 0x20u, 5) ==
         0);
  assert(raspi_firmware_power_session_set(&session, true) == 0);
  g_state_on = false;
  assert(raspi_firmware_power_session_set(&session, false) == -EUCLEAN &&
         session.fault && g_writes == 1);
  assert(raspi_firmware_power_session_close(&session) == -EUCLEAN);
  assert(raspi_firmware_power_session_recover_close(&session) == 0 &&
         g_writes == 1 && session.identity == NULL);

  reset();
  memset(&session, 0, sizeof(session));
  assert(raspi_firmware_power_session_initialize(&session, &power, 0x20u, 5) ==
         0);
  assert(raspi_firmware_power_session_set(&session, true) == 0);
  g_state_on = false;
  assert(raspi_firmware_power_session_close(&session) == -EUCLEAN &&
         session.fault && g_writes == 1);
  assert(raspi_firmware_power_session_recover_close(&session) == 0 &&
         session.identity == NULL);

  /* Firmware SET errors or silent no-op responses latch FAULT. */
  reset();
  memset(&session, 0, sizeof(session));
  assert(raspi_firmware_power_session_initialize(&session, &power, 0x20u, 5) ==
         0);
  g_set_error = -ETIMEDOUT;
  assert(raspi_firmware_power_session_set(&session, true) == -ETIMEDOUT &&
         session.fault && !g_state_on && g_writes == 1);
  g_set_error = 0;
  assert(raspi_firmware_power_session_recover_close(&session) == 0 &&
         !g_state_on && g_writes == 1);

  reset();
  memset(&session, 0, sizeof(session));
  assert(raspi_firmware_power_session_initialize(&session, &power, 0x20u, 5) ==
         0);
  g_ignore_set = true;
  assert(raspi_firmware_power_session_set(&session, true) == -EUCLEAN &&
         session.fault && g_writes == 1);
  g_ignore_set = false;
  assert(raspi_firmware_power_session_recover_close(&session) == 0 &&
         !g_state_on && g_writes == 1);

  reset();
  memset(&session, 0, sizeof(session));
  assert(raspi_firmware_power_session_initialize(&session, &power, 0x20u, 5) ==
         0);
  assert(raspi_firmware_power_session_set(&session, true) == 0);
  g_set_error = -EIO;
  assert(raspi_firmware_power_session_close(&session) == -EIO &&
         session.fault && session.identity == &session && g_state_on);
  g_set_error = 0;
  assert(raspi_firmware_power_session_recover_close(&session) == 0 &&
         !g_state_on && g_writes == 3);

  /* Original-on domain and read failures. */
  reset();
  g_state_on = true;
  memset(&session, 0, sizeof(session));
  assert(raspi_firmware_power_session_initialize(&session, &power, 0x20u, 5) ==
         0);
  assert(raspi_firmware_power_session_set(&session, false) == 0 &&
         !g_state_on);
  assert(raspi_firmware_power_session_close(&session) == 0 && g_state_on);

  reset();
  memset(&session, 0, sizeof(session));
  assert(raspi_firmware_power_session_initialize(&session, &power, 0x20u, 5) ==
         0);
  g_get_error = -EIO;
  assert(raspi_firmware_power_session_set(&session, true) == -EIO &&
         session.fault && g_writes == 0);
  g_get_error = 0;
  assert(raspi_firmware_power_session_recover_close(&session) == 0);

  reset();
  g_exists = false;
  memset(&session, 0, sizeof(session));
  assert(raspi_firmware_power_session_initialize(&session, &power, 0x20u, 5) ==
         -ENODEV && session.identity == NULL && g_writes == 0);

  reset();
  memset(&session, 0, sizeof(session));
  assert(raspi_firmware_power_session_initialize(&session, &power, 0x20u, 5) ==
         0);
  struct raspi_firmware_power_session_s copy = session;
  assert(raspi_firmware_power_session_set(&copy, true) == -ENODEV);
  g_interrupt = true;
  assert(raspi_firmware_power_session_set(&session, true) == -EPERM);
  assert(raspi_firmware_power_session_restore(&session) == -EPERM);
  assert(raspi_firmware_power_session_close(&session) == -EPERM);
  assert(raspi_firmware_power_session_recover_close(&session) == -EPERM);
  g_interrupt = false;
  assert(raspi_firmware_power_session_close(&session) == 0);

  puts("Raspberry Pi firmware power-domain session tests passed.");
  return 0;
}
