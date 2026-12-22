/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_cpu_frequency.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_clock.h"
#include "raspi4b_cpu_frequency.h"

static bool valid(const struct raspi4b_cpu_frequency_s *controller)
{
  return controller != NULL && controller->identity == controller;
}

static int target_rate(const struct raspi4b_cpu_frequency_s *controller,
                       uint8_t level, uint32_t *target_hz)
{
  switch (level)
    {
      case RASPI4B_CPU_FREQUENCY_ORIGINAL:
        *target_hz = controller->session.original_hz;
        return 0;
      case RASPI4B_CPU_FREQUENCY_NORMAL:
        *target_hz = controller->config.normal_hz;
        return 0;
      case RASPI4B_CPU_FREQUENCY_WARNING:
        *target_hz = controller->config.warning_hz;
        return 0;
      case RASPI4B_CPU_FREQUENCY_CRITICAL:
        *target_hz = controller->config.critical_hz;
        return 0;
      default:
        return -EINVAL;
    }
}

int raspi4b_cpu_frequency_initialize(
  struct raspi4b_cpu_frequency_s *controller,
  const struct raspi4b_cpu_frequency_config_s *config)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (controller == NULL || config == NULL || config->critical_hz == 0 ||
      config->critical_hz > config->warning_hz ||
      config->warning_hz > config->normal_hz)
    {
      return -EINVAL;
    }
  if (controller->identity != NULL)
    {
      return -EBUSY;
    }
  struct firmware_clock_s clock;
  int ret = raspi4b_clock_firmware_provider(&clock);
  if (ret < 0)
    {
      return ret;
    }
  ret = firmware_clock_session_initialize(&controller->session, &clock,
                                          FIRMWARE_CLOCK_ARM,
                                          config->critical_hz,
                                          config->normal_hz);
  if (ret < 0)
    {
      return ret;
    }
  controller->config = *config;
  controller->level = RASPI4B_CPU_FREQUENCY_ORIGINAL;
  controller->identity = controller;
  return 0;
}

int raspi4b_cpu_frequency_start(struct raspi4b_cpu_frequency_s *controller)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(controller))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (controller->busy || controller->started)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (controller->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  controller->busy = true;
  leave_critical_section(flags);

  int ret = firmware_clock_session_acquire(&controller->session);
  flags = enter_critical_section();
  controller->busy = false;
  if (ret == 0)
    {
      controller->started = true;
      controller->level = RASPI4B_CPU_FREQUENCY_ORIGINAL;
      controller->requests = 0;
      controller->last_error = 0;
    }
  else
    {
      controller->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}

int raspi4b_cpu_frequency_set_level(
  struct raspi4b_cpu_frequency_s *controller, uint8_t level,
  uint32_t *actual_hz)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(controller))
    {
      return -ENODEV;
    }
  if (actual_hz == NULL)
    {
      return -EINVAL;
    }
  irqstate_t flags = enter_critical_section();
  if (controller->busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (!controller->started)
    {
      leave_critical_section(flags);
      return -EINVAL;
    }
  if (controller->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  uint32_t target;
  int ret = target_rate(controller, level, &target);
  if (ret < 0)
    {
      leave_critical_section(flags);
      return ret;
    }
  controller->busy = true;
  leave_critical_section(flags);

  uint32_t actual = 0;
  ret = firmware_clock_session_set_rate(&controller->session, target,
                                         &actual);
  if (ret == 0)
    {
      if ((level == RASPI4B_CPU_FREQUENCY_WARNING ||
           level == RASPI4B_CPU_FREQUENCY_CRITICAL) && actual > target)
        {
          ret = -EUCLEAN;
        }
      else if (level == RASPI4B_CPU_FREQUENCY_ORIGINAL &&
               actual != controller->session.original_hz)
        {
          ret = -EUCLEAN;
        }
    }

  flags = enter_critical_section();
  controller->busy = false;
  if (ret == 0)
    {
      controller->level = level;
      controller->requests++;
      controller->last_error = 0;
      *actual_hz = actual;
    }
  else
    {
      controller->fault = true;
      controller->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}

int raspi4b_cpu_frequency_stop(struct raspi4b_cpu_frequency_s *controller)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(controller))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (controller->busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (controller->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  if (!controller->started)
    {
      leave_critical_section(flags);
      return -EINVAL;
    }
  controller->busy = true;
  leave_critical_section(flags);

  int ret = firmware_clock_session_release(&controller->session);
  flags = enter_critical_section();
  controller->busy = false;
  if (ret == 0)
    {
      controller->started = false;
      controller->level = RASPI4B_CPU_FREQUENCY_ORIGINAL;
      controller->last_error = 0;
    }
  else
    {
      controller->fault = true;
      controller->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}

int raspi4b_cpu_frequency_recover_close(
  struct raspi4b_cpu_frequency_s *controller)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(controller))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (controller->busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (!controller->fault || !controller->started)
    {
      leave_critical_section(flags);
      return -EINVAL;
    }
  bool session_fault = controller->session.fault;
  controller->busy = true;
  leave_critical_section(flags);

  int ret = session_fault ?
            firmware_clock_session_recover_close(&controller->session) :
            firmware_clock_session_release(&controller->session);
  flags = enter_critical_section();
  controller->busy = false;
  if (ret == 0)
    {
      controller->started = false;
      controller->fault = false;
      controller->level = RASPI4B_CPU_FREQUENCY_ORIGINAL;
      controller->last_error = 0;
    }
  else
    {
      controller->fault = true;
      controller->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}

int raspi4b_cpu_frequency_status(
  const struct raspi4b_cpu_frequency_s *controller,
  struct raspi4b_cpu_frequency_status_s *status)
{
  if (!valid(controller) || status == NULL)
    {
      return controller == NULL || status == NULL ? -EINVAL : -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  *status = (struct raspi4b_cpu_frequency_status_s)
    { controller->config.normal_hz, controller->config.warning_hz,
      controller->config.critical_hz, controller->session.original_hz,
      controller->session.current_hz, controller->requests,
      controller->last_error, controller->level, controller->started,
      controller->fault };
  leave_critical_section(flags);
  return 0;
}

int raspi4b_cpu_frequency_uninitialize(
  struct raspi4b_cpu_frequency_s *controller)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(controller))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (controller->busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (controller->started || controller->fault)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  controller->busy = true;
  leave_critical_section(flags);

  int ret = firmware_clock_session_uninitialize(&controller->session);
  flags = enter_critical_section();
  if (ret == 0)
    {
      memset(controller, 0, sizeof(*controller));
    }
  else
    {
      controller->busy = false;
      controller->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}
