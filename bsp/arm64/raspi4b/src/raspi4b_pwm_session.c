/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pwm_session.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_pwm_session.h"

static struct raspi4b_pwm_session_s *g_pwm_session_owner;

static bool valid(const struct raspi4b_pwm_session_s *session)
{
  return session != NULL && session->identity == session &&
         g_pwm_session_owner == session;
}

static bool device_faulted(const struct raspi4b_pwm_session_s *session)
{
  return session->device.fault || session->device.bus.fault ||
         session->device.bus.core.fault ||
         session->device.bus.cleanup_error != 0;
}

static void default_config(struct bcm2711_pwm_config_s *config)
{
  memset(config, 0, sizeof(*config));
  for (unsigned int i = 0; i < BCM2711_PWM_CHANNELS; i++)
    {
      config->channel[i].range = 2u;
    }
}

static int normalize_error(int ret)
{
  return ret > 0 ? -EIO : ret;
}

int raspi4b_pwm_session_open(struct raspi4b_pwm_session_s *session,
                             unsigned int instance,
                             uint32_t max_clock_hz)
{
  int ret;
  if (session == NULL || instance > 1u || max_clock_hz == 0)
    {
      return -EINVAL;
    }
  if (g_pwm_session_owner != NULL)
    {
      return -EBUSY;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }

  memset(session, 0, sizeof(*session));
  ret = raspi4b_pwm_device_initialize_board(&session->device, instance,
                                            max_clock_hz);
  if (ret < 0)
    {
      if (session->device.identity != NULL)
        {
          session->identity = session;
          session->instance = instance;
          session->max_clock_hz = max_clock_hz;
          session->last_error = ret;
          session->fault = true;
          g_pwm_session_owner = session;
        }
      else
        {
          memset(session, 0, sizeof(*session));
        }
      return ret;
    }

  session->identity = session;
  session->instance = instance;
  session->max_clock_hz = max_clock_hz;
  session->ready = true;
  default_config(&session->config);
  g_pwm_session_owner = session;
  return 0;
}

int raspi4b_pwm_session_apply(struct raspi4b_pwm_session_s *session,
                              unsigned int channel, uint32_t range,
                              uint32_t duty, bool inverted, bool idle_high,
                              bool enabled)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (!session->ready)
    {
      return session->fault ? -EUCLEAN : -ENODEV;
    }
  if (session->fault || device_faulted(session))
    {
      session->fault = true;
      return -EUCLEAN;
    }
  if (channel >= BCM2711_PWM_CHANNELS || range < 2u || duty > range)
    {
      return -EINVAL;
    }

  struct bcm2711_pwm_config_s next = session->config;
  next.channel[channel] = (struct bcm2711_pwm_channel_s)
    {
      .range = range,
      .duty = duty,
      .enabled = enabled,
      .inverted = inverted,
      .idle_high = idle_high
    };
  int ret = normalize_error(
    raspi4b_pwm_device_apply(&session->device, &next));
  if (ret < 0)
    {
      session->last_error = ret;
      session->configured = false;
      if (ret == -EUCLEAN || device_faulted(session))
        {
          session->fault = true;
        }
      else
        {
          /* The composed PWM core restores its original quiescent snapshot
           * after a successful cleanup of a failed programming transaction.
           */
          default_config(&session->config);
        }
      return ret;
    }

  session->config = next;
  session->configured = true;
  session->last_error = 0;
  return 0;
}

int raspi4b_pwm_session_restore(struct raspi4b_pwm_session_s *session)
{
  int ret;
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (!session->ready)
    {
      return session->fault ? -EUCLEAN : -ENODEV;
    }
  if (session->fault || device_faulted(session))
    {
      session->fault = true;
      return -EUCLEAN;
    }

  ret = normalize_error(raspi4b_pwm_device_restore(&session->device));
  if (ret < 0)
    {
      session->last_error = ret;
      session->fault = true;
      session->configured = false;
      return ret;
    }
  default_config(&session->config);
  session->configured = false;
  session->last_error = 0;
  return 0;
}

int raspi4b_pwm_session_close(struct raspi4b_pwm_session_s *session)
{
  int ret;
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (session->fault || device_faulted(session))
    {
      session->fault = true;
      return -EUCLEAN;
    }

  ret = normalize_error(raspi4b_pwm_device_close(&session->device));
  if (ret < 0)
    {
      session->last_error = ret;
      session->fault = true;
      session->configured = false;
      return ret;
    }
  memset(session, 0, sizeof(*session));
  g_pwm_session_owner = NULL;
  return 0;
}

int raspi4b_pwm_session_recover_close(struct raspi4b_pwm_session_s *session)
{
  int ret;
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(session))
    {
      return -ENODEV;
    }
  if (!session->fault && !device_faulted(session))
    {
      return -EINVAL;
    }

  ret = normalize_error(raspi4b_pwm_device_recover_close(&session->device));
  if (ret < 0)
    {
      session->last_error = ret;
      session->fault = true;
      session->configured = false;
      return ret;
    }
  memset(session, 0, sizeof(*session));
  g_pwm_session_owner = NULL;
  return 0;
}

int raspi4b_pwm_session_status(
  const struct raspi4b_pwm_session_s *session,
  struct raspi4b_pwm_session_status_s *status)
{
  if (status == NULL)
    {
      return -EINVAL;
    }
  if (!valid(session))
    {
      return -ENODEV;
    }

  struct raspi4b_pwm_session_status_s result;
  memset(&result, 0, sizeof(result));
  result.open = true;
  result.ready = session->ready;
  result.configured = session->configured;
  result.fault = session->fault || device_faulted(session);
  result.config = session->config;
  result.instance = session->instance;
  result.max_clock_hz = session->max_clock_hz;
  result.last_error = session->last_error;
  if (session->device.bus.identity != NULL)
    {
      result.parent_hz = session->device.bus.parent_hz;
    }
  *status = result;
  return 0;
}
