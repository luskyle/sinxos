/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/libs/shell.h"
#include "bsp/arm64/raspi4b/src/raspi4b_pwm_session.h"
#include "bsp/arm64/raspi4b/src/raspi4b_pwm_shell.h"

static struct raspi4b_pwm_session_status_s g_status;
static int g_status_error;
static int g_open_error;
static int g_apply_error;
static int g_restore_error;
static int g_close_error;
static int g_recover_error;
static unsigned int g_status_calls;
static unsigned int g_open_calls;
static unsigned int g_apply_calls;
static unsigned int g_restore_calls;
static unsigned int g_close_calls;
static unsigned int g_recover_calls;
static unsigned int g_open_instance;
static uint32_t g_open_max_clock;
static unsigned int g_apply_channel;
static uint32_t g_apply_range;
static uint32_t g_apply_duty;
static bool g_apply_inverted;
static bool g_apply_idle_high;
static bool g_apply_enabled;
static char g_output[768];
static size_t g_length;

int raspi4b_pwm_session_open(struct raspi4b_pwm_session_s *session,
                             unsigned int instance,
                             uint32_t max_clock_hz)
{
  assert(session != NULL);
  g_open_calls++;
  g_open_instance = instance;
  g_open_max_clock = max_clock_hz;
  return g_open_error;
}

int raspi4b_pwm_session_apply(struct raspi4b_pwm_session_s *session,
                              unsigned int channel, uint32_t range,
                              uint32_t duty, bool inverted, bool idle_high,
                              bool enabled)
{
  assert(session != NULL);
  g_apply_calls++;
  g_apply_channel = channel;
  g_apply_range = range;
  g_apply_duty = duty;
  g_apply_inverted = inverted;
  g_apply_idle_high = idle_high;
  g_apply_enabled = enabled;
  return g_apply_error;
}

int raspi4b_pwm_session_restore(struct raspi4b_pwm_session_s *session)
{
  assert(session != NULL);
  g_restore_calls++;
  return g_restore_error;
}

int raspi4b_pwm_session_close(struct raspi4b_pwm_session_s *session)
{
  assert(session != NULL);
  g_close_calls++;
  return g_close_error;
}

int raspi4b_pwm_session_recover_close(struct raspi4b_pwm_session_s *session)
{
  assert(session != NULL);
  g_recover_calls++;
  return g_recover_error;
}

int raspi4b_pwm_session_status(
  const struct raspi4b_pwm_session_s *session,
  struct raspi4b_pwm_session_status_s *status)
{
  assert(session != NULL && status != NULL);
  g_status_calls++;
  if (g_status_error < 0)
    {
      return g_status_error;
    }
  *status = g_status;
  return 0;
}

static void write_output(void *arg, const char *data, size_t length)
{
  assert(arg == (void *)0x1234u && g_length + length < sizeof(g_output));
  memcpy(g_output + g_length, data, length);
  g_length += length;
  g_output[g_length] = '\0';
}

static void reset(void)
{
  memset(&g_status, 0, sizeof(g_status));
  g_status_error = 0;
  g_open_error = 0;
  g_apply_error = 0;
  g_restore_error = 0;
  g_close_error = 0;
  g_recover_error = 0;
  g_status_calls = 0;
  g_open_calls = 0;
  g_apply_calls = 0;
  g_restore_calls = 0;
  g_close_calls = 0;
  g_recover_calls = 0;
  g_open_instance = 99;
  g_open_max_clock = 0;
  g_apply_channel = 99;
  g_apply_range = 0;
  g_apply_duty = 0;
  g_apply_inverted = false;
  g_apply_idle_high = false;
  g_apply_enabled = false;
  memset(g_output, 0, sizeof(g_output));
  g_length = 0;
}

static void open_status(unsigned int instance)
{
  g_status.open = true;
  g_status.ready = true;
  g_status.instance = instance;
  g_status.max_clock_hz = 27000000u;
  g_status.parent_hz = 27000000u;
}

int main(void)
{
  const struct sinxos_shell_io_s io =
    { .arg = (void *)0x1234u, .write = write_output };
  struct sinxos_shell_io_s bad_io = { .arg = NULL, .write = NULL };
  char *status[] = { "pwm", "status" };
  char *usage[] = { "pwm", "other" };
  char *open_ok[] = { "pwm", "open", "0", "27000000" };
  char *open_bad[] = { "pwm", "open", "x", "27000000" };
  char *open_over[] = { "pwm", "open", "0", "4294967296" };
  char *open_instance[] = { "pwm", "open", "2", "27000000" };
  char *open_zero[] = { "pwm", "open", "0", "0" };
  char *open_short[] = { "pwm", "open", "0" };
  char *set_ok[] = { "pwm", "set", "0", "1", "100", "25",
                     "inverted", "idle-high", "on" };
  char *set_off[] = { "pwm", "set", "0", "0", "50", "0",
                      "normal", "idle-low", "off" };
  char *set_channel[] = { "pwm", "set", "0", "2", "100", "25",
                          "normal", "idle-low", "on" };
  char *set_range[] = { "pwm", "set", "0", "0", "1", "0",
                        "normal", "idle-low", "on" };
  char *set_duty[] = { "pwm", "set", "0", "0", "100", "101",
                       "normal", "idle-low", "on" };
  char *set_polarity[] = { "pwm", "set", "0", "0", "100", "25",
                           "invalid", "idle-low", "on" };
  char *set_idle[] = { "pwm", "set", "0", "0", "100", "25",
                       "normal", "invalid", "on" };
  char *set_enable[] = { "pwm", "set", "0", "0", "100", "25",
                         "normal", "idle-low", "invalid" };
  char *set_instance[] = { "pwm", "set", "1", "0", "100", "25",
                           "normal", "idle-low", "on" };
  char *set_short[] = { "pwm", "set", "0" };
  char *restore_ok[] = { "pwm", "restore", "0" };
  char *close_ok[] = { "pwm", "close", "0" };
  char *recover_ok[] = { "pwm", "recover", "0" };
  char *simple_short[] = { "pwm", "restore" };
  char *simple_instance[] = { "pwm", "restore", "1" };
  char *simple_bad[] = { "pwm", "restore", "x" };

  reset();
  g_status_error = -ENODEV;
  assert(g_raspi4b_pwm_command.handler(&io, 2, status) == 0);
  assert(strcmp(g_output, "PWM session=0 error=0\n") == 0);
  assert(g_status_calls == 1);

  reset();
  g_status_error = -EIO;
  assert(g_raspi4b_pwm_command.handler(&io, 2, status) == -EIO);
  assert(strcmp(g_output, "PWM status error=-5\n") == 0);

  reset();
  open_status(0);
  g_status.configured = true;
  g_status.config.channel[0] = (struct bcm2711_pwm_channel_s)
    { .range = 1000, .duty = 250, .enabled = true, .inverted = true,
      .idle_high = true };
  g_status.config.channel[1] = (struct bcm2711_pwm_channel_s)
    { .range = 2000, .duty = 100, .enabled = false };
  assert(g_raspi4b_pwm_command.handler(&io, 2, status) == 0);
  assert(strstr(g_output, "PWM session=1 instance=0 ready=1 configured=1") !=
         NULL);
  assert(strstr(g_output, "max_clock_hz=27000000 parent_hz=27000000") !=
         NULL);
  assert(strstr(g_output,
         "ch0=on range=1000 duty=250 inverted=1 idle_high=1") != NULL);
  assert(strstr(g_output,
         "ch1=off range=2000 duty=100 inverted=0 idle_high=0 error=0") !=
         NULL);

  reset();
  assert(g_raspi4b_pwm_command.handler(NULL, 2, status) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&bad_io, 2, status) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 2, NULL) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 1, status) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 2, usage) == -EINVAL);
  assert(strcmp(g_output, "PWM usage error=-22\n") == 0);

  reset();
  assert(g_raspi4b_pwm_command.handler(&io, 3, open_short) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 4, open_bad) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 4, open_over) == -ERANGE);
  assert(g_raspi4b_pwm_command.handler(&io, 4, open_instance) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 4, open_zero) == -EINVAL);
  assert(g_open_calls == 0);
  g_length = 0;
  memset(g_output, 0, sizeof(g_output));
  assert(g_raspi4b_pwm_command.handler(&io, 4, open_ok) == 0);
  assert(g_open_calls == 1 && g_open_instance == 0 &&
         g_open_max_clock == 27000000u);
  assert(strcmp(g_output, "PWM open error=0\n") == 0);

  reset();
  g_open_error = -EBUSY;
  assert(g_raspi4b_pwm_command.handler(&io, 4, open_ok) == -EBUSY);
  assert(strcmp(g_output, "PWM open error=-16\n") == 0);
  reset();
  g_open_error = 1;
  assert(g_raspi4b_pwm_command.handler(&io, 4, open_ok) == -EIO);
  assert(strcmp(g_output, "PWM open error=-5\n") == 0);

  reset();
  open_status(0);
  assert(g_raspi4b_pwm_command.handler(&io, 8, set_short) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 9, set_channel) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 9, set_range) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 9, set_duty) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 9, set_polarity) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 9, set_idle) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 9, set_enable) == -EINVAL);
  assert(g_apply_calls == 0 && g_status_calls == 0);
  assert(g_raspi4b_pwm_command.handler(&io, 9, set_instance) == -ENODEV);
  assert(g_status_calls == 1 && g_apply_calls == 0);

  reset();
  open_status(0);
  assert(g_raspi4b_pwm_command.handler(&io, 9, set_ok) == 0);
  assert(g_apply_calls == 1 && g_apply_channel == 1 &&
         g_apply_range == 100 && g_apply_duty == 25 &&
         g_apply_inverted && g_apply_idle_high && g_apply_enabled);
  assert(strcmp(g_output, "PWM set error=0\n") == 0);
  reset();
  open_status(0);
  assert(g_raspi4b_pwm_command.handler(&io, 9, set_off) == 0);
  assert(!g_apply_inverted && !g_apply_idle_high && !g_apply_enabled &&
         g_apply_range == 50 && g_apply_duty == 0);
  reset();
  open_status(0);
  g_apply_error = -EIO;
  assert(g_raspi4b_pwm_command.handler(&io, 9, set_ok) == -EIO);
  assert(strcmp(g_output, "PWM set error=-5\n") == 0);

  reset();
  open_status(0);
  assert(g_raspi4b_pwm_command.handler(&io, 3, restore_ok) == 0);
  assert(g_restore_calls == 1);
  assert(g_raspi4b_pwm_command.handler(&io, 3, close_ok) == 0);
  assert(g_close_calls == 1);
  assert(g_raspi4b_pwm_command.handler(&io, 3, recover_ok) == 0);
  assert(g_recover_calls == 1);
  assert(g_raspi4b_pwm_command.handler(&io, 3, simple_instance) == -ENODEV);
  assert(g_restore_calls == 1);
  assert(g_raspi4b_pwm_command.handler(&io, 2, simple_short) == -EINVAL);
  assert(g_raspi4b_pwm_command.handler(&io, 3, simple_bad) == -EINVAL);
  reset();
  open_status(0);
  g_restore_error = -EUCLEAN;
  assert(g_raspi4b_pwm_command.handler(&io, 3, restore_ok) == -EUCLEAN);
  assert(strcmp(g_output, "PWM restore error=-117\n") == 0);

  puts("Pi 4B PWM shell tests passed.");
  return 0;
}
