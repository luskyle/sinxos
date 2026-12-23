/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_vec.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_clock.h"
#include "raspi4b_pm.h"
#include "raspi4b_vec.h"

static bool vec_session_valid(const struct raspi4b_vec_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->base == RASPI4B_VEC_CPU_BASE &&
         session->size == RASPI4B_VEC_WINDOW_SIZE &&
         session->irq == RASPI4B_VEC_IRQ &&
         session->clock_id == RASPI4B_VEC_CLOCK_ID &&
         session->clock_target_hz == RASPI4B_VEC_CLOCK_HZ &&
         session->power_domain == RASPI4B_VEC_POWER_DOMAIN;
}

static bool vec_native_offset(uint32_t offset)
{
  if ((offset & 3u) != 0u || offset >= RASPI4B_VEC_WINDOW_SIZE)
    {
      return false;
    }
  switch (offset)
    {
      case 0x0c0u:
      case 0x0c4u:
      case 0x104u:
      case 0x108u:
      case 0x10cu:
      case 0x144u:
      case 0x148u:
      case 0x180u:
      case 0x184u:
      case 0x188u:
      case 0x18cu:
      case 0x1a0u:
      case 0x204u:
      case 0x208u:
      case 0x210u:
      case 0x214u:
        return true;

      default:
        return false;
    }
}

static int vec_native_read32(void *context, uintptr_t base, uint32_t offset,
                             uint32_t *value)
{
  struct raspi4b_vec_s *session = context;
  uint32_t result;

  if (!vec_session_valid(session) || value == NULL || base != session->base ||
      !vec_native_offset(offset))
    {
      return -EINVAL;
    }
  result = getreg32(session->base + offset);
  if (result == UINT32_MAX)
    {
      return -EIO;
    }
  *value = result;
  return 0;
}

static int vec_native_write32(void *context, uintptr_t base, uint32_t offset,
                              uint32_t value)
{
  struct raspi4b_vec_s *session = context;

  if (!vec_session_valid(session) || base != session->base ||
      !vec_native_offset(offset))
    {
      return -EINVAL;
    }
  putreg32(value, session->base + offset);
  return 0;
}

static void vec_native_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static const struct bcm2711_vec_ops_s g_vec_native_ops =
{
  .read32 = vec_native_read32,
  .write32 = vec_native_write32,
  .barrier = vec_native_barrier,
  .context = NULL
};

static int vec_fault(struct raspi4b_vec_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
}

int raspi4b_vec_bind(struct raspi4b_vec_s *session,
                     const struct raspi4b_vec_resources_s *resources,
                     const struct firmware_clock_s *firmware_clock,
                     struct raspi_firmware_power_s *power)
{
  struct bcm2711_vec_ops_s ops = g_vec_native_ops;
  int ret;

  if (session == NULL || resources == NULL || firmware_clock == NULL ||
      power == NULL)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }
  if (!resources->present || !resources->active ||
      resources->base != RASPI4B_VEC_CPU_BASE ||
      resources->size != RASPI4B_VEC_WINDOW_SIZE ||
      resources->irq != RASPI4B_VEC_IRQ ||
      resources->clock_id != RASPI4B_VEC_CLOCK_ID ||
      resources->power_domain != RASPI4B_VEC_POWER_DOMAIN)
    {
      return -ENODEV;
    }

  memset(session, 0, sizeof(*session));
  session->firmware_clock = *firmware_clock;
  session->power = power;
  session->base = resources->base;
  session->size = resources->size;
  session->irq = resources->irq;
  session->clock_id = resources->clock_id;
  session->clock_target_hz = RASPI4B_VEC_CLOCK_HZ;
  session->power_domain = resources->power_domain;
  ops.context = session;
  ret = bcm2711_vec_initialize(&session->controller, &ops,
                               session->base);
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
      return ret;
    }
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi4b_vec_initialize(struct raspi4b_vec_s *session)
{
  struct raspi4b_vec_resources_s resources;
  struct firmware_clock_s firmware_clock;
  struct raspi_firmware_power_s *power;
  int ret;

  if (session == NULL)
    {
      return -EINVAL;
    }
  ret = raspi4b_vec_resources_parse(fdt_get(), fdt_get_size(),
                                    &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (!resources.present || !resources.active)
    {
      return -ENODEV;
    }
  ret = raspi4b_clock_firmware_provider(&firmware_clock);
  if (ret < 0)
    {
      return ret;
    }
  power = raspi4b_pm_firmware_power();
  if (power == NULL)
    {
      return -ENODEV;
    }
  return raspi4b_vec_bind(session, &resources, &firmware_clock, power);
}

static int vec_clock_prepare(struct raspi4b_vec_s *session)
{
  struct firmware_clock_limits_s limits;
  uint32_t minimum;
  uint32_t maximum;
  bool enabled;
  int ret;

  ret = firmware_clock_get_limits(&session->firmware_clock,
                                  session->clock_id, &limits);
  if (ret < 0)
    {
      return ret;
    }
  if (limits.configured_hz == 0u ||
      limits.minimum_hz > limits.configured_hz ||
      limits.maximum_hz < limits.configured_hz ||
      limits.minimum_hz > session->clock_target_hz ||
      limits.maximum_hz < session->clock_target_hz)
    {
      return -ERANGE;
    }
  minimum = limits.configured_hz < session->clock_target_hz ?
            limits.configured_hz : session->clock_target_hz;
  maximum = limits.configured_hz > session->clock_target_hz ?
            limits.configured_hz : session->clock_target_hz;
  ret = firmware_clock_session_initialize(&session->clock_session,
                                          &session->firmware_clock,
                                          session->clock_id,
                                          minimum, maximum);
  if (ret < 0)
    {
      return ret;
    }
  session->clock_minimum_hz = minimum;
  session->clock_maximum_hz = maximum;
  session->clock_initialized = true;
  ret = firmware_clock_session_acquire(&session->clock_session);
  if (ret < 0)
    {
      return ret;
    }
  session->clock_acquired = true;
  session->clock_original_hz = session->clock_session.original_hz;
  ret = firmware_clock_get_state(&session->firmware_clock,
                                 session->clock_id, &enabled);
  if (ret < 0)
    {
      return ret;
    }
  session->clock_original_enabled = enabled;
  session->clock_enabled = enabled;
  session->clock_state_known = true;
  return 0;
}

static int vec_clock_start(struct raspi4b_vec_s *session)
{
  uint32_t actual_hz = 0;
  bool enabled = false;
  int ret;

  session->clock_touched = true;
  ret = firmware_clock_session_set_rate(&session->clock_session,
                                        session->clock_target_hz,
                                        &actual_hz);
  if (ret < 0)
    {
      return ret;
    }
  if (actual_hz != session->clock_target_hz)
    {
      return -EUCLEAN;
    }
  ret = firmware_clock_set_state(&session->firmware_clock,
                                 session->clock_id, true, &enabled);
  if (ret < 0)
    {
      return ret;
    }
  if (!enabled)
    {
      return -EUCLEAN;
    }
  session->clock_enabled = true;
  return 0;
}

static int vec_clock_disable(struct raspi4b_vec_s *session, bool healthy)
{
  bool enabled = true;
  int ret;

  if (!session->clock_touched || !session->clock_state_known)
    {
      return 0;
    }
  ret = firmware_clock_get_state(&session->firmware_clock,
                                 session->clock_id, &enabled);
  if (ret < 0)
    {
      return ret;
    }
  if (healthy && enabled != session->clock_enabled)
    {
      return -EUCLEAN;
    }
  if (enabled)
    {
      ret = firmware_clock_set_state(&session->firmware_clock,
                                     session->clock_id, false, &enabled);
      if (ret < 0)
        {
          return ret;
        }
      if (enabled)
        {
          return -EUCLEAN;
        }
    }
  session->clock_enabled = false;
  return 0;
}

static int vec_clock_set_original_state(struct raspi4b_vec_s *session)
{
  bool enabled = !session->clock_original_enabled;
  int ret;

  if (!session->clock_state_known ||
      session->clock_enabled == session->clock_original_enabled)
    {
      return 0;
    }
  ret = firmware_clock_set_state(&session->firmware_clock,
                                 session->clock_id,
                                 session->clock_original_enabled,
                                 &enabled);
  if (ret < 0)
    {
      return ret;
    }
  if (enabled != session->clock_original_enabled)
    {
      return -EUCLEAN;
    }
  session->clock_enabled = enabled;
  return 0;
}

static int vec_clock_restore(struct raspi4b_vec_s *session, bool recover)
{
  uint32_t actual_hz = 0;
  int ret;

  ret = vec_clock_disable(session, !recover);
  if (ret < 0)
    {
      return ret;
    }
  if (session->clock_acquired)
    {
      if (session->clock_session.fault)
        {
          ret = firmware_clock_session_recover_close(
            &session->clock_session);
        }
      else
        {
          if (session->clock_session.current_hz !=
              session->clock_original_hz)
            {
              ret = firmware_clock_session_set_rate(
                &session->clock_session,
                session->clock_original_hz, &actual_hz);
              if (ret == 0 &&
                  actual_hz != session->clock_original_hz)
                {
                  ret = -EUCLEAN;
                }
            }
          else
            {
              ret = 0;
            }
          if (ret == 0 && !session->clock_session.fault)
            {
              ret = vec_clock_set_original_state(session);
            }
          if (ret == 0)
            {
              ret = firmware_clock_session_release(
                &session->clock_session);
            }
        }
      if (ret < 0)
        {
          return ret;
        }
      session->clock_acquired = false;
    }
  return vec_clock_set_original_state(session);
}

int raspi4b_vec_prepare(struct raspi4b_vec_s *session,
                        enum bcm2711_vec_mode_e mode,
                        const struct bcm2711_vec_timing_s *timing)
{
  int ret;

  if (!vec_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault)
    {
      return -EUCLEAN;
    }
  if (session->controller.active || session->prepared ||
      session->power_initialized || session->clock_initialized ||
      session->clock_acquired)
    {
      return -EBUSY;
    }
  ret = bcm2711_vec_validate_timing(mode, timing);
  if (ret < 0)
    {
      return ret;
    }
  session->mode = mode;
  session->timing = *timing;

  ret = raspi_firmware_power_session_initialize(
    &session->power_session, session->power,
    UINT32_C(1) << session->power_domain, session->power_domain);
  if (ret < 0)
    {
      return vec_fault(session, ret);
    }
  session->power_initialized = true;
  ret = vec_clock_prepare(session);
  if (ret < 0)
    {
      return vec_fault(session, ret);
    }
  ret = raspi_firmware_power_session_set(&session->power_session, true);
  if (ret < 0)
    {
      return vec_fault(session, ret);
    }
  ret = vec_clock_start(session);
  if (ret < 0)
    {
      return vec_fault(session, ret);
    }
  session->prepared = true;
  session->last_error = 0;
  return 0;
}

int raspi4b_vec_enable(struct raspi4b_vec_s *session)
{
  int ret;

  if (!vec_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault)
    {
      return -EUCLEAN;
    }
  if (session->controller.active)
    {
      return -EBUSY;
    }
  if (!session->prepared || !session->power_initialized ||
      !session->clock_acquired)
    {
      return -EINVAL;
    }

  session->prepared = false;
  ret = bcm2711_vec_start(&session->controller, session->mode,
                          &session->timing);
  if (ret < 0)
    {
      return vec_fault(session, ret);
    }
  session->last_error = 0;
  return 0;
}

int raspi4b_vec_start(struct raspi4b_vec_s *session,
                      enum bcm2711_vec_mode_e mode,
                      const struct bcm2711_vec_timing_s *timing)
{
  int ret;

  ret = raspi4b_vec_prepare(session, mode, timing);
  if (ret < 0)
    {
      return ret;
    }
  return raspi4b_vec_enable(session);
}

int raspi4b_vec_disable(struct raspi4b_vec_s *session)
{
  int ret;

  if (!vec_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault)
    {
      return -EUCLEAN;
    }
  if (!session->controller.active)
    {
      return -ENODEV;
    }
  ret = bcm2711_vec_stop(&session->controller);
  if (ret < 0)
    {
      return vec_fault(session, ret);
    }
  session->prepared = true;
  session->last_error = 0;
  return 0;
}

static void vec_clear_ownership(struct raspi4b_vec_s *session)
{
  memset(&session->clock_session, 0, sizeof(session->clock_session));
  memset(&session->power_session, 0, sizeof(session->power_session));
  session->clock_minimum_hz = 0u;
  session->clock_maximum_hz = 0u;
  session->clock_original_hz = 0u;
  session->power_initialized = false;
  session->clock_initialized = false;
  session->clock_acquired = false;
  session->prepared = false;
  session->clock_state_known = false;
  session->clock_touched = false;
  session->clock_original_enabled = false;
  session->clock_enabled = false;
}

int raspi4b_vec_release(struct raspi4b_vec_s *session)
{
  int ret;

  if (!vec_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault)
    {
      return -EUCLEAN;
    }
  if (session->controller.active)
    {
      return -EBUSY;
    }
  if (!session->prepared && !session->power_initialized &&
      !session->clock_initialized && !session->clock_acquired)
    {
      return -EINVAL;
    }

  ret = vec_clock_restore(session, false);
  if (ret == 0 && session->power_initialized)
    {
      ret = raspi_firmware_power_session_close(&session->power_session);
    }
  if (ret < 0)
    {
      return vec_fault(session, ret);
    }
  vec_clear_ownership(session);
  session->last_error = 0;
  return 0;
}

int raspi4b_vec_stop(struct raspi4b_vec_s *session)
{
  int ret;

  if (!vec_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault)
    {
      return -EUCLEAN;
    }
  if (session->controller.active)
    {
      ret = raspi4b_vec_disable(session);
      if (ret < 0)
        {
          return ret;
        }
    }
  else if (!session->prepared)
    {
      return -ENODEV;
    }
  return raspi4b_vec_release(session);
}

int raspi4b_vec_recover_output(struct raspi4b_vec_s *session)
{
  int ret;

  if (!vec_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!session->controller.active && !session->controller.fault)
    {
      return 0;
    }
  ret = bcm2711_vec_recover_close(&session->controller);
  if (ret < 0)
    {
      return vec_fault(session, ret);
    }
  if (session->power_initialized || session->clock_acquired)
    {
      session->prepared = true;
    }
  return 0;
}

int raspi4b_vec_recover_close(struct raspi4b_vec_s *session)
{
  int ret;

  if (!vec_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!session->fault && !session->controller.fault)
    {
      if (session->controller.active || session->prepared ||
          session->power_initialized || session->clock_initialized ||
          session->clock_acquired)
        {
          return raspi4b_vec_stop(session);
        }
      return 0;
    }

  ret = raspi4b_vec_recover_output(session);
  if (ret < 0)
    {
      return ret;
    }
  if (session->power_initialized || session->clock_initialized ||
      session->clock_acquired || session->clock_state_known)
    {
      ret = vec_clock_restore(session, true);
      if (ret < 0)
        {
          return vec_fault(session, ret);
        }
    }
  if (session->power_initialized)
    {
      ret = raspi_firmware_power_session_recover_close(
        &session->power_session);
      if (ret < 0)
        {
          return vec_fault(session, ret);
        }
    }
  vec_clear_ownership(session);
  session->fault = false;
  session->controller.fault = false;
  session->last_error = 0;
  return 0;
}

int raspi4b_vec_close(struct raspi4b_vec_s *session)
{
  int ret;

  if (!vec_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault)
    {
      return -EUCLEAN;
    }
  if (session->controller.active || session->prepared ||
      session->power_initialized || session->clock_acquired)
    {
      ret = raspi4b_vec_stop(session);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (session->power_initialized || session->clock_initialized ||
      session->clock_acquired || session->clock_state_known)
    {
      return -EBUSY;
    }
  ret = bcm2711_vec_uninitialize(&session->controller);
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
