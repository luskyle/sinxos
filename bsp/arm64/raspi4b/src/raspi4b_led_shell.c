/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_led_shell.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stdio.h"
#include "sinxos/string.h"

#include "raspi4b_led.h"
#include "raspi4b_led_shell.h"

static struct raspi4b_leds_s g_session;

static int emit_reply(const struct sinxos_shell_io_s *io, const char *action,
                      int ret)
{
  char text[80];
  const char *label = action != NULL && strlen(action) <= 24u ?
                      action : "invalid";
  int length = snprintf(text, sizeof(text), "LEDS %s error=%d\n", label, ret);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return ret > 0 ? -EIO : ret;
}

static int status(const struct sinxos_shell_io_s *io)
{
  bool act;
  bool pwr;
  int ret = raspi4b_led_get(RASPI4B_LED_ACT, &act);
  if (ret == 0)
    {
      ret = raspi4b_led_get(RASPI4B_LED_PWR, &pwr);
    }
  if (ret < 0)
    {
      return emit_reply(io, "status", ret);
    }
  char text[96];
  int length = snprintf(text, sizeof(text),
                        "LEDS ACT=%s PWR=%s session=%u error=0\n",
                        act ? "on" : "off", pwr ? "on" : "off",
                        g_session.active ? 1u : 0u);
  if (length > 0 && (size_t)length < sizeof(text))
    {
      io->write(io->arg, text, (size_t)length);
    }
  return 0;
}

static int event(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  unsigned int led;
  bool on;
  if (argc != 3 || (strcmp(argv[1], "act") != 0 &&
                    strcmp(argv[1], "pwr") != 0))
    {
      return -EINVAL;
    }
  if (strcmp(argv[2], "on") == 0)
    {
      on = true;
    }
  else if (strcmp(argv[2], "off") == 0)
    {
      on = false;
    }
  else
    {
      return -EINVAL;
    }
  led = strcmp(argv[1], "act") == 0 ? RASPI4B_LED_ACT : RASPI4B_LED_PWR;
  return emit_reply(io, argv[1], raspi4b_leds_set(&g_session, led, on));
}

static int command(const struct sinxos_shell_io_s *io, int argc, char *argv[])
{
  if (io == NULL || io->write == NULL || argv == NULL || argc < 2)
    {
      return -EINVAL;
    }
  if (argc == 2 && strcmp(argv[1], "status") == 0)
    {
      return status(io);
    }
  if (argc == 2 && strcmp(argv[1], "open") == 0)
    {
      return emit_reply(io, "open", raspi4b_leds_open(&g_session));
    }
  if (argc == 2 && strcmp(argv[1], "restore") == 0)
    {
      return emit_reply(io, "restore", raspi4b_leds_close(&g_session));
    }
  if ((strcmp(argv[1], "act") == 0 || strcmp(argv[1], "pwr") == 0))
    {
      int ret = event(io, argc, argv);
      return ret == -EINVAL ? emit_reply(io, "usage", ret) : ret;
    }
  return emit_reply(io, "usage", -EINVAL);
}

const struct sinxos_shell_command_s g_raspi4b_led_command =
{
  "leds",
  "Control the explicit Raspberry Pi 4B ACT/PWR LED session",
  "leds status|open|restore|act on|off|pwr on|off",
  "status is read-only. open snapshots both on-board LEDs only when both are "
  "already GPIO outputs. act/pwr require an open session and verify readback. "
  "restore closes by restoring both original states; failure keeps the session "
  "active for retry. No LED is changed during boot.",
  command
};
