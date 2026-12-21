/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_led.h"
#include "bsp/arm64/raspi4b/src/raspi4b_led_shell.h"

static struct
{
  bool led[RASPI4B_LED_COUNT];
  bool original[RASPI4B_LED_COUNT];
  bool active;
  int get_error;
  int open_error;
  int set_error;
  int close_error;
  unsigned int get_calls;
  unsigned int open_calls;
  unsigned int set_calls;
  unsigned int close_calls;
  unsigned int last_led;
  bool last_on;
} g_model;

static char g_output[512];
static size_t g_output_length;

static void write_output(void *argument, const char *data, size_t length)
{
  assert(argument == g_output);
  assert(g_output_length + length < sizeof(g_output));
  memcpy(g_output + g_output_length, data, length);
  g_output_length += length;
  g_output[g_output_length] = '\0';
}

int raspi4b_led_get(unsigned int led, bool *on)
{
  assert(led < RASPI4B_LED_COUNT && on != NULL);
  g_model.get_calls++;
  if (g_model.get_error < 0)
    {
      return g_model.get_error;
    }
  *on = g_model.led[led];
  return 0;
}

int raspi4b_leds_open(struct raspi4b_leds_s *session)
{
  assert(session != NULL);
  g_model.open_calls++;
  if (g_model.open_error < 0)
    {
      return g_model.open_error;
    }
  if (g_model.active)
    {
      return -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  memcpy(session->original, g_model.led, sizeof(g_model.led));
  memcpy(g_model.original, g_model.led, sizeof(g_model.led));
  session->active = true;
  g_model.active = true;
  return 0;
}

int raspi4b_leds_set(struct raspi4b_leds_s *session, unsigned int led,
                     bool on)
{
  assert(session != NULL && led < RASPI4B_LED_COUNT);
  g_model.set_calls++;
  g_model.last_led = led;
  g_model.last_on = on;
  if (!g_model.active)
    {
      return -ENODEV;
    }
  if (g_model.set_error < 0)
    {
      return g_model.set_error;
    }
  g_model.led[led] = on;
  return 0;
}

int raspi4b_leds_close(struct raspi4b_leds_s *session)
{
  assert(session != NULL);
  g_model.close_calls++;
  if (!g_model.active)
    {
      return -ENODEV;
    }
  if (g_model.close_error < 0)
    {
      return g_model.close_error;
    }
  g_model.active = false;
  memcpy(g_model.led, g_model.original, sizeof(g_model.led));
  memset(session, 0, sizeof(*session));
  return 0;
}

static int run(char *line)
{
  char *argv[8];
  int argc = 0;
  char *cursor = line;
  while (*cursor != '\0')
    {
      while (*cursor == ' ')
        {
          cursor++;
        }
      if (*cursor == '\0')
        {
          break;
        }
      assert(argc < 8);
      argv[argc++] = cursor;
      while (*cursor != '\0' && *cursor != ' ')
        {
          cursor++;
        }
      if (*cursor == ' ')
        {
          *cursor++ = '\0';
        }
    }
  struct sinxos_shell_io_s io = { .arg = g_output, .write = write_output };
  g_output_length = 0;
  g_output[0] = '\0';
  return g_raspi4b_led_command.handler(&io, argc, argv);
}

int main(void)
{
  memset(&g_model, 0, sizeof(g_model));
  g_model.led[RASPI4B_LED_PWR] = true;
  assert(strcmp(g_raspi4b_led_command.name, "leds") == 0);
  assert(g_raspi4b_led_command.handler(NULL, 1, NULL) == -EINVAL);

  char line[64];
  strcpy(line, "leds status");
  assert(run(line) == 0);
  assert(strcmp(g_output,
                "LEDS ACT=off PWR=on session=0 error=0\n") == 0);
  assert(g_model.set_calls == 0);
  strcpy(line, "leds open");
  assert(run(line) == 0 && g_model.active);
  assert(strcmp(g_output, "LEDS open error=0\n") == 0);
  strcpy(line, "leds open");
  assert(run(line) == -EBUSY && strcmp(g_output,
                                      "LEDS open error=-16\n") == 0);
  strcpy(line, "leds act on");
  assert(run(line) == 0 && g_model.led[RASPI4B_LED_ACT]);
  assert(g_model.last_led == RASPI4B_LED_ACT && g_model.last_on);
  strcpy(line, "leds pwr off");
  assert(run(line) == 0 && !g_model.led[RASPI4B_LED_PWR]);
  assert(g_model.last_led == RASPI4B_LED_PWR && !g_model.last_on);
  strcpy(line, "leds status");
  assert(run(line) == 0 && strcmp(g_output,
                "LEDS ACT=on PWR=off session=1 error=0\n") == 0);
  g_model.set_error = -EBUSY;
  strcpy(line, "leds act off");
  assert(run(line) == -EBUSY && g_model.led[RASPI4B_LED_ACT]);
  g_model.set_error = 0;
  strcpy(line, "leds act maybe");
  assert(run(line) == -EINVAL && strcmp(g_output,
                                        "LEDS usage error=-22\n") == 0);
  strcpy(line, "leds ACT on");
  assert(run(line) == -EINVAL);
  strcpy(line, "leds unknown");
  assert(run(line) == -EINVAL);

  g_model.close_error = -EIO;
  strcpy(line, "leds restore");
  assert(run(line) == -EIO && g_model.active &&
         g_model.led[RASPI4B_LED_ACT]);
  g_model.close_error = 0;
  strcpy(line, "leds restore");
  assert(run(line) == 0 && !g_model.active &&
         !g_model.led[RASPI4B_LED_ACT] && g_model.led[RASPI4B_LED_PWR]);
  strcpy(line, "leds restore");
  assert(run(line) == -ENODEV);

  g_model.open_error = -EPERM;
  strcpy(line, "leds open");
  assert(run(line) == -EPERM && strcmp(g_output,
                                       "LEDS open error=-1\n") == 0);
  g_model.open_error = 0;
  g_model.get_error = -ETIMEDOUT;
  strcpy(line, "leds status");
  assert(run(line) == -ETIMEDOUT &&
         strcmp(g_output, "LEDS status error=-110\n") == 0);
  g_model.get_error = 0;
  assert(g_model.open_calls == 3 && g_model.close_calls == 3);

  puts("LED shell command tests passed.");
  return 0;
}
