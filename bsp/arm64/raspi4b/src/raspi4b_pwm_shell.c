/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pwm_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "raspi4b_pwm_session.h"
#include "raspi4b_pwm_shell.h"

static struct raspi4b_pwm_session_s g_session;

static int parse_u32(const char *text, uint32_t *value)
{
  uint32_t result = 0;
  if (text == NULL || *text == '\0' || value == NULL)
    {
      return -EINVAL;
    }
  for (const char *p = text; *p != '\0'; p++)
    {
      if (*p < '0' || *p > '9')
        {
          return -EINVAL;
        }
      uint32_t digit = (uint32_t)(*p - '0');
      if (result > (UINT32_MAX - digit) / 10u)
        {
          return -ERANGE;
        }
      result = result * 10u + digit;
    }
  *value = result;
  return 0;
}

static int reply(const struct sinxos_shell_io_s *io, const char *action,
                 int ret)
{
  char text[96];
  const char *label = action != NULL && strlen(action) <= 24u ? action :
                      "invalid";
  if (ret > 0)
    {
      ret = -EIO;
    }
  int length = snprintf(text, sizeof(text), "PWM %s error=%d\n", label, ret);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret;
}

static int status_command(const struct sinxos_shell_io_s *io)
{
  struct raspi4b_pwm_session_status_s status;
  int ret = raspi4b_pwm_session_status(&g_session, &status);
  if (ret == -ENODEV)
    {
      const char text[] = "PWM session=0 error=0\n";
      io->write(io->arg, text, sizeof(text) - 1u);
      return 0;
    }
  if (ret < 0)
    {
      return reply(io, "status", ret);
    }

  char text[384];
  int length = snprintf(
    text, sizeof(text),
    "PWM session=1 instance=%u ready=%u configured=%u fault=%u max_clock_hz=%lu parent_hz=%lu last_error=%d ch0=%s range=%lu duty=%lu inverted=%u idle_high=%u ch1=%s range=%lu duty=%lu inverted=%u idle_high=%u error=0\n",
    status.instance, status.ready ? 1u : 0u,
    status.configured ? 1u : 0u, status.fault ? 1u : 0u,
    (unsigned long)status.max_clock_hz, (unsigned long)status.parent_hz,
    status.last_error,
    status.config.channel[0].enabled ? "on" : "off",
    (unsigned long)status.config.channel[0].range,
    (unsigned long)status.config.channel[0].duty,
    status.config.channel[0].inverted ? 1u : 0u,
    status.config.channel[0].idle_high ? 1u : 0u,
    status.config.channel[1].enabled ? "on" : "off",
    (unsigned long)status.config.channel[1].range,
    (unsigned long)status.config.channel[1].duty,
    status.config.channel[1].inverted ? 1u : 0u,
    status.config.channel[1].idle_high ? 1u : 0u);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
      return 0;
    }
  return length < 0 ? -EIO : -EOVERFLOW;
}

static int open_command(const struct sinxos_shell_io_s *io, int argc,
                        char *argv[])
{
  uint32_t instance;
  uint32_t max_clock_hz;
  if (argc != 4)
    {
      return reply(io, "usage", -EINVAL);
    }
  int ret = parse_u32(argv[2], &instance);
  if (ret == 0)
    {
      ret = parse_u32(argv[3], &max_clock_hz);
    }
  if (ret == 0 && (instance > 1u || max_clock_hz == 0))
    {
      ret = -EINVAL;
    }
  if (ret < 0)
    {
      return reply(io, "usage", ret);
    }
  return reply(io, "open",
               raspi4b_pwm_session_open(&g_session, instance, max_clock_hz));
}

static int session_for_instance(
  unsigned int instance, struct raspi4b_pwm_session_status_s *status)
{
  int ret = raspi4b_pwm_session_status(&g_session, status);
  if (ret < 0)
    {
      return ret;
    }
  if (!status->open || status->instance != instance)
    {
      return -ENODEV;
    }
  return 0;
}

static int set_command(const struct sinxos_shell_io_s *io, int argc,
                       char *argv[])
{
  uint32_t instance;
  uint32_t channel;
  uint32_t range;
  uint32_t duty;
  bool inverted;
  bool idle_high;
  bool enabled;
  if (argc != 9)
    {
      return reply(io, "usage", -EINVAL);
    }
  int ret = parse_u32(argv[2], &instance);
  if (ret == 0)
    {
      ret = parse_u32(argv[3], &channel);
    }
  if (ret == 0)
    {
      ret = parse_u32(argv[4], &range);
    }
  if (ret == 0)
    {
      ret = parse_u32(argv[5], &duty);
    }
  if (ret < 0)
    {
      return reply(io, "usage", ret);
    }
  if (strcmp(argv[6], "normal") == 0)
    {
      inverted = false;
    }
  else if (strcmp(argv[6], "inverted") == 0)
    {
      inverted = true;
    }
  else
    {
      return reply(io, "usage", -EINVAL);
    }
  if (strcmp(argv[7], "idle-low") == 0)
    {
      idle_high = false;
    }
  else if (strcmp(argv[7], "idle-high") == 0)
    {
      idle_high = true;
    }
  else
    {
      return reply(io, "usage", -EINVAL);
    }
  if (strcmp(argv[8], "on") == 0)
    {
      enabled = true;
    }
  else if (strcmp(argv[8], "off") == 0)
    {
      enabled = false;
    }
  else
    {
      return reply(io, "usage", -EINVAL);
    }

  if (instance > 1u || channel > 1u || range < 2u || duty > range)
    {
      return reply(io, "usage", -EINVAL);
    }
  struct raspi4b_pwm_session_status_s status;
  ret = session_for_instance((unsigned int)instance, &status);
  if (ret < 0)
    {
      return reply(io, "set", ret);
    }
  return reply(io, "set",
               raspi4b_pwm_session_apply(
                 &g_session, (unsigned int)channel, range, duty, inverted,
                 idle_high, enabled));
}

static int simple_command(const struct sinxos_shell_io_s *io, int argc,
                          char *argv[], const char *action)
{
  uint32_t instance;
  if (argc != 3)
    {
      return reply(io, "usage", -EINVAL);
    }
  int ret = parse_u32(argv[2], &instance);
  if (ret < 0 || instance > 1u)
    {
      return reply(io, "usage", ret < 0 ? ret : -EINVAL);
    }
  struct raspi4b_pwm_session_status_s status;
  ret = session_for_instance((unsigned int)instance, &status);
  if (ret < 0)
    {
      return reply(io, action, ret);
    }
  if (strcmp(action, "restore") == 0)
    {
      return reply(io, action,
                   raspi4b_pwm_session_restore(&g_session));
    }
  if (strcmp(action, "close") == 0)
    {
      return reply(io, action, raspi4b_pwm_session_close(&g_session));
    }
  return reply(io, action,
               raspi4b_pwm_session_recover_close(&g_session));
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  if (io == NULL || io->write == NULL || argv == NULL || argc < 2)
    {
      return -EINVAL;
    }
  if (argc == 2 && strcmp(argv[1], "status") == 0)
    {
      return status_command(io);
    }
  if (strcmp(argv[1], "open") == 0)
    {
      return open_command(io, argc, argv);
    }
  if (strcmp(argv[1], "set") == 0)
    {
      return set_command(io, argc, argv);
    }
  if (strcmp(argv[1], "restore") == 0 ||
      strcmp(argv[1], "close") == 0 ||
      strcmp(argv[1], "recover") == 0)
    {
      return simple_command(io, argc, argv, argv[1]);
    }
  return reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_pwm_command =
{
  "pwm",
  "Control an explicit Raspberry Pi 4B PWM session",
  "pwm status|open 0|1 max_hz|set 0|1 0|1 range duty normal|inverted idle-low|idle-high on|off|restore 0|1|close 0|1|recover 0|1",
  "No PWM output or pin change occurs during boot. open claims the fixed-"
  "oscillator CPRMAN lease and snapshots the selected PWM instance. set "
  "programs both channels after strict range/duty checks. restore stops both "
  "outputs while keeping the session; close releases all resources; recover "
  "is explicit for a fault-retained session and never replays a request.",
  command
};
