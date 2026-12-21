/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_pwm_session.h"

static bool g_interrupt;
static int g_init_error;
static bool g_init_retained;
static int g_apply_error;
static bool g_apply_fault;
static int g_restore_error;
static int g_close_error;
static int g_recover_error;
static uint32_t g_parent_hz = 27000000u;
static unsigned int g_init_calls;
static unsigned int g_apply_calls;
static unsigned int g_restore_calls;
static unsigned int g_close_calls;
static unsigned int g_recover_calls;
static struct bcm2711_pwm_config_s g_last_config;

bool up_interrupt_context(void)
{
  return g_interrupt;
}

int raspi4b_pwm_device_initialize_board(
  struct raspi4b_pwm_device_s *device, unsigned int instance,
  uint32_t max_clock_hz)
{
  (void)max_clock_hz;
  g_init_calls++;
  memset(device, 0, sizeof(*device));
  if (g_init_error < 0)
    {
      if (g_init_retained)
        {
          device->identity = device;
          device->bus.identity = &device->bus;
          device->bus.error = g_init_error;
          device->fault = true;
        }
      return g_init_error;
    }
  device->identity = device;
  device->instance = instance;
  device->ready = true;
  device->bus.identity = &device->bus;
  device->bus.ready = true;
  device->bus.parent_hz = g_parent_hz;
  return 0;
}

int raspi4b_pwm_device_apply(struct raspi4b_pwm_device_s *device,
                             const struct bcm2711_pwm_config_s *config)
{
  assert(device != NULL && device->identity == device && config != NULL);
  g_apply_calls++;
  g_last_config = *config;
  if (g_apply_error < 0 && g_apply_fault)
    {
      device->bus.fault = true;
    }
  return g_apply_error;
}

int raspi4b_pwm_device_restore(struct raspi4b_pwm_device_s *device)
{
  assert(device != NULL && device->identity == device);
  g_restore_calls++;
  return g_restore_error;
}

int raspi4b_pwm_device_close(struct raspi4b_pwm_device_s *device)
{
  assert(device != NULL && device->identity == device);
  g_close_calls++;
  if (g_close_error == 0)
    {
      memset(device, 0, sizeof(*device));
    }
  return g_close_error;
}

int raspi4b_pwm_device_recover_close(struct raspi4b_pwm_device_s *device)
{
  assert(device != NULL && device->identity == device);
  g_recover_calls++;
  if (g_recover_error == 0)
    {
      memset(device, 0, sizeof(*device));
    }
  return g_recover_error;
}

static void reset(void)
{
  g_interrupt = false;
  g_init_error = 0;
  g_init_retained = false;
  g_apply_error = 0;
  g_apply_fault = false;
  g_restore_error = 0;
  g_close_error = 0;
  g_recover_error = 0;
  g_parent_hz = 27000000u;
  g_init_calls = 0;
  g_apply_calls = 0;
  g_restore_calls = 0;
  g_close_calls = 0;
  g_recover_calls = 0;
  memset(&g_last_config, 0, sizeof(g_last_config));
}

int main(void)
{
  struct raspi4b_pwm_session_s first;
  struct raspi4b_pwm_session_s second;
  struct raspi4b_pwm_session_status_s status;
  struct raspi4b_pwm_session_status_s untouched;
  memset(&first, 0, sizeof(first));
  memset(&second, 0, sizeof(second));

  reset();
  assert(raspi4b_pwm_session_open(NULL, 0, 27000000u) == -EINVAL);
  assert(raspi4b_pwm_session_open(&first, 2, 27000000u) == -EINVAL);
  assert(raspi4b_pwm_session_open(&first, 0, 0) == -EINVAL);
  assert(g_init_calls == 0);
  g_interrupt = true;
  assert(raspi4b_pwm_session_open(&first, 0, 27000000u) == -EPERM);
  assert(g_init_calls == 0);
  g_interrupt = false;

  memset(&second, 0, sizeof(second));
  g_init_error = -EIO;
  assert(raspi4b_pwm_session_open(&first, 0, 27000000u) == -EIO);
  assert(first.identity == NULL && g_init_calls == 1);
  g_init_error = 0;
  assert(raspi4b_pwm_session_open(&first, 0, 27000000u) == 0);
  assert(raspi4b_pwm_session_open(&second, 1, 27000000u) == -EBUSY);
  assert(second.identity == NULL && g_init_calls == 2);
  assert(raspi4b_pwm_session_close(&first) == 0);
  assert(g_close_calls == 1 && first.identity == NULL);
  g_close_calls = 0;

  reset();
  g_init_error = -EUCLEAN;
  g_init_retained = true;
  assert(raspi4b_pwm_session_open(&first, 1, 27000000u) == -EUCLEAN);
  assert(first.identity == &first && first.fault && !first.ready);
  assert(raspi4b_pwm_session_status(NULL, &status) == -ENODEV);
  assert(raspi4b_pwm_session_status(&first, NULL) == -EINVAL);
  assert(raspi4b_pwm_session_status(&first, &status) == 0);
  assert(status.open && !status.ready && status.fault &&
         !status.configured && status.instance == 1 &&
         status.last_error == -EUCLEAN);
  assert(raspi4b_pwm_session_open(&second, 0, 27000000u) == -EBUSY);
  assert(raspi4b_pwm_session_close(&first) == -EUCLEAN);
  assert(g_close_calls == 0);
  assert(raspi4b_pwm_session_recover_close(&first) == 0);
  assert(g_recover_calls == 1 && first.identity == NULL);

  reset();
  memset(&first, 0, sizeof(first));
  memset(&status, 0xaa, sizeof(status));
  untouched = status;
  assert(raspi4b_pwm_session_status(&first, &status) == -ENODEV);
  assert(memcmp(&status, &untouched, sizeof(status)) == 0);
  assert(raspi4b_pwm_session_open(&first, 0, 27000000u) == 0);
  assert(raspi4b_pwm_session_apply(NULL, 0, 10, 5, false, false, true) ==
         -ENODEV);
  assert(raspi4b_pwm_session_restore(NULL) == -ENODEV);
  assert(raspi4b_pwm_session_close(NULL) == -ENODEV);
  assert(raspi4b_pwm_session_recover_close(NULL) == -ENODEV);
  assert(raspi4b_pwm_session_status(&first, &status) == 0);
  assert(status.open && status.ready && !status.configured &&
         !status.fault && status.parent_hz == 27000000u &&
         status.config.channel[0].range == 2u &&
         status.config.channel[1].range == 2u &&
         !status.config.channel[0].enabled &&
         !status.config.channel[1].enabled);

  assert(raspi4b_pwm_session_apply(&first, 2, 100, 50, false, false,
                                   true) == -EINVAL);
  assert(raspi4b_pwm_session_apply(&first, 0, 1, 0, false, false,
                                   true) == -EINVAL);
  assert(raspi4b_pwm_session_apply(&first, 0, 100, 101, false, false,
                                   true) == -EINVAL);
  assert(g_apply_calls == 0);
  g_interrupt = true;
  assert(raspi4b_pwm_session_apply(&first, 0, 100, 25, false, false,
                                   true) == -EPERM);
  assert(g_apply_calls == 0);
  g_interrupt = false;

  assert(raspi4b_pwm_session_apply(&first, 0, 1000, 250, true, true,
                                   true) == 0);
  assert(g_apply_calls == 1);
  assert(g_last_config.channel[0].range == 1000 &&
         g_last_config.channel[0].duty == 250 &&
         g_last_config.channel[0].enabled &&
         g_last_config.channel[0].inverted &&
         g_last_config.channel[0].idle_high &&
         g_last_config.channel[1].range == 2u &&
         !g_last_config.channel[1].enabled);
  assert(raspi4b_pwm_session_apply(&first, 1, 2000, 2000, false, false,
                                   true) == 0);
  assert(g_apply_calls == 2);
  assert(g_last_config.channel[0].range == 1000 &&
         g_last_config.channel[0].duty == 250 &&
         g_last_config.channel[0].enabled &&
         g_last_config.channel[1].range == 2000 &&
         g_last_config.channel[1].duty == 2000 &&
         g_last_config.channel[1].enabled);
  assert(raspi4b_pwm_session_status(&first, &status) == 0);
  assert(status.configured && !status.fault && !status.last_error &&
         status.config.channel[0].range == 1000 &&
         status.config.channel[1].range == 2000);

  g_apply_error = -EIO;
  assert(raspi4b_pwm_session_apply(&first, 1, 1500, 100, false, false,
                                   true) == -EIO);
  assert(g_apply_calls == 3);
  assert(raspi4b_pwm_session_status(&first, &status) == 0);
  assert(!status.configured && !status.fault &&
         status.last_error == -EIO &&
         status.config.channel[0].range == 2u &&
         status.config.channel[1].range == 2u);
  g_apply_error = 0;
  assert(raspi4b_pwm_session_apply(&first, 0, 100, 50, false, false,
                                   true) == 0);

  g_restore_error = -EUCLEAN;
  assert(raspi4b_pwm_session_restore(&first) == -EUCLEAN);
  assert(g_restore_calls == 1);
  assert(raspi4b_pwm_session_status(&first, &status) == 0);
  assert(status.fault && !status.configured &&
         status.last_error == -EUCLEAN);
  unsigned int calls = g_apply_calls;
  assert(raspi4b_pwm_session_apply(&first, 0, 100, 50, false, false,
                                   true) == -EUCLEAN);
  assert(g_apply_calls == calls);
  assert(raspi4b_pwm_session_close(&first) == -EUCLEAN);
  assert(g_close_calls == 0);
  g_restore_error = 0;
  assert(raspi4b_pwm_session_recover_close(&first) == 0);
  assert(g_recover_calls == 1 && first.identity == NULL);

  reset();
  memset(&first, 0, sizeof(first));
  assert(raspi4b_pwm_session_open(&first, 0, 27000000u) == 0);
  assert(raspi4b_pwm_session_apply(&first, 0, 100, 50, false, false,
                                   true) == 0);
  assert(raspi4b_pwm_session_restore(&first) == 0);
  assert(g_restore_calls == 1);
  assert(raspi4b_pwm_session_status(&first, &status) == 0);
  assert(status.open && status.ready && !status.configured && !status.fault &&
         status.config.channel[0].range == 2u &&
         status.config.channel[0].duty == 0);
  assert(raspi4b_pwm_session_recover_close(&first) == -EINVAL);
  assert(g_recover_calls == 0);
  assert(raspi4b_pwm_session_close(&first) == 0);
  assert(g_close_calls == 1 && first.identity == NULL);

  reset();
  memset(&first, 0, sizeof(first));
  assert(raspi4b_pwm_session_open(&first, 0, 27000000u) == 0);
  g_apply_error = -EUCLEAN;
  g_apply_fault = true;
  assert(raspi4b_pwm_session_apply(&first, 0, 100, 50, false, false,
                                   true) == -EUCLEAN);
  g_apply_error = 0;
  g_apply_fault = false;
  assert(raspi4b_pwm_session_status(&first, &status) == 0);
  assert(status.fault && !status.configured);
  g_interrupt = true;
  assert(raspi4b_pwm_session_recover_close(&first) == -EPERM);
  assert(g_recover_calls == 0);
  g_interrupt = false;
  assert(raspi4b_pwm_session_recover_close(&first) == 0);
  assert(g_recover_calls == 1 && first.identity == NULL);

  reset();
  memset(&first, 0, sizeof(first));
  assert(raspi4b_pwm_session_open(&first, 0, 27000000u) == 0);
  g_close_error = -EIO;
  assert(raspi4b_pwm_session_close(&first) == -EIO);
  assert(first.identity == &first && first.fault);
  assert(raspi4b_pwm_session_close(&first) == -EUCLEAN);
  assert(g_close_calls == 1);
  g_close_error = 0;
  assert(raspi4b_pwm_session_recover_close(&first) == 0);
  assert(g_recover_calls == 1 && first.identity == NULL);

  puts("Pi 4B PWM session tests passed.");
  return 0;
}
