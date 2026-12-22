/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_thermal_frequency.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/clock.h"
#include "sinxos/string.h"

#include "raspi4b_thermal_frequency.h"

static bool valid(const struct raspi4b_thermal_frequency_s *policy)
{
  return policy != NULL && policy->identity == policy;
}

int raspi4b_thermal_frequency_action(
  void *argument, const struct bcm2711_thermal_monitor_status_s *status,
  uint8_t action)
{
  if (argument == NULL || status == NULL)
    {
      return -EINVAL;
    }
  uint8_t level;
  switch (action)
    {
      case BCM2711_THERMAL_MONITOR_ENTERED_NORMAL:
        level = RASPI4B_CPU_FREQUENCY_NORMAL;
        break;
      case BCM2711_THERMAL_MONITOR_ENTERED_WARNING:
        level = RASPI4B_CPU_FREQUENCY_WARNING;
        break;
      case BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL:
      case BCM2711_THERMAL_MONITOR_ENTERED_FAULT:
        level = RASPI4B_CPU_FREQUENCY_CRITICAL;
        break;
      default:
        return 0;
    }
  uint32_t actual;
  return raspi4b_cpu_frequency_set_level(argument, level, &actual);
}

int raspi4b_thermal_frequency_initialize(
  struct raspi4b_thermal_frequency_s *policy,
  const struct raspi4b_thermal_frequency_config_s *config)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (policy == NULL || config == NULL)
    {
      return -EINVAL;
    }
  if (policy->identity != NULL)
    {
      return -EBUSY;
    }
  memset(policy, 0, sizeof(*policy));
  int ret = raspi4b_cpu_frequency_initialize(&policy->cpu, &config->rates);
  if (ret < 0)
    {
      return ret;
    }
  struct raspi4b_thermal_guard_config_s guard =
    {
      config->warning_millidegrees,
      config->warning_clear_millidegrees,
      config->critical_millidegrees,
      config->critical_clear_millidegrees,
      config->sample_ticks,
      config->maximum_failures,
      raspi4b_thermal_frequency_action,
      &policy->cpu
    };
  ret = raspi4b_thermal_guard_initialize(&policy->guard, &guard);
  if (ret < 0)
    {
      (void)raspi4b_cpu_frequency_uninitialize(&policy->cpu);
      memset(policy, 0, sizeof(*policy));
      return ret;
    }
  policy->identity = policy;
  return 0;
}

int raspi4b_thermal_frequency_start(
  struct raspi4b_thermal_frequency_s *policy)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(policy))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (policy->busy || policy->started)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (policy->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  policy->busy = true;
  leave_critical_section(flags);

  bool retained = false;
  int ret = raspi4b_cpu_frequency_start(&policy->cpu);
  if (ret == -EUCLEAN)
    {
      retained = true;
    }
  if (ret == 0)
    {
      ret = raspi4b_thermal_guard_start(&policy->guard);
      if (ret < 0)
        {
          if (ret == -EUCLEAN &&
              raspi4b_thermal_guard_recover(&policy->guard) < 0)
            {
              retained = true;
            }
          int cleanup = raspi4b_cpu_frequency_stop(&policy->cpu);
          if (cleanup < 0)
            {
              retained = true;
            }
        }
    }

  flags = enter_critical_section();
  policy->busy = false;
  if (ret == 0)
    {
      policy->started = true;
      policy->last_error = 0;
    }
  else
    {
      if (retained)
        {
          ret = -EUCLEAN;
        }
      policy->fault = retained;
      policy->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}

int raspi4b_thermal_frequency_stop(
  struct raspi4b_thermal_frequency_s *policy)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(policy))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (policy->busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (!policy->started)
    {
      leave_critical_section(flags);
      return -EINVAL;
    }
  if (policy->fault)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  policy->busy = true;
  leave_critical_section(flags);

  int ret = raspi4b_thermal_guard_stop(&policy->guard);
  if (ret == 0)
    {
      ret = raspi4b_cpu_frequency_stop(&policy->cpu);
    }
  flags = enter_critical_section();
  policy->busy = false;
  if (ret == 0)
    {
      policy->started = false;
      policy->last_error = 0;
    }
  else
    {
      policy->fault = true;
      policy->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}

int raspi4b_thermal_frequency_recover_close(
  struct raspi4b_thermal_frequency_s *policy)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(policy))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (policy->busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (!policy->fault && !policy->cpu.fault)
    {
      leave_critical_section(flags);
      return -EINVAL;
    }
  policy->busy = true;
  leave_critical_section(flags);

  int ret = raspi4b_thermal_guard_stop(&policy->guard);
  if (ret == -EUCLEAN)
    {
      ret = raspi4b_thermal_guard_recover(&policy->guard);
    }
  if (ret == 0 && (policy->cpu.started || policy->cpu.fault))
    {
      ret = policy->cpu.fault ?
            raspi4b_cpu_frequency_recover_close(&policy->cpu) :
            raspi4b_cpu_frequency_stop(&policy->cpu);
    }

  flags = enter_critical_section();
  policy->busy = false;
  if (ret == 0)
    {
      policy->started = false;
      policy->fault = false;
      policy->last_error = 0;
    }
  else
    {
      policy->fault = true;
      policy->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}

int raspi4b_thermal_frequency_status(
  const struct raspi4b_thermal_frequency_s *policy,
  struct raspi4b_thermal_frequency_status_s *status)
{
  if (!valid(policy) || status == NULL)
    {
      return policy == NULL || status == NULL ? -EINVAL : -ENODEV;
    }
  struct raspi4b_thermal_frequency_status_s local;
  memset(&local, 0, sizeof(local));
  int ret = raspi4b_cpu_frequency_status(&policy->cpu, &local.cpu);
  if (ret == 0)
    {
      ret = raspi4b_thermal_guard_snapshot(&policy->guard, &local.guard,
                                           &local.worker);
    }
  if (ret < 0)
    {
      return ret;
    }
  irqstate_t flags = enter_critical_section();
  local.last_error = policy->last_error;
  local.started = policy->started;
  local.fault = policy->fault || local.cpu.fault ||
                local.worker.state == RASPI4B_THERMAL_WORKER_FAILED;
  leave_critical_section(flags);
  *status = local;
  return 0;
}

int raspi4b_thermal_frequency_uninitialize(
  struct raspi4b_thermal_frequency_s *policy)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(policy))
    {
      return -ENODEV;
    }
  irqstate_t flags = enter_critical_section();
  if (policy->busy)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  if (policy->started || policy->fault || policy->cpu.fault)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  policy->busy = true;
  leave_critical_section(flags);

  int ret = raspi4b_thermal_guard_uninitialize(&policy->guard);
  if (ret == 0)
    {
      ret = raspi4b_cpu_frequency_uninitialize(&policy->cpu);
    }
  flags = enter_critical_section();
  if (ret == 0)
    {
      memset(policy, 0, sizeof(*policy));
    }
  else
    {
      policy->busy = false;
      policy->last_error = ret;
    }
  leave_critical_section(flags);
  return ret;
}

#ifdef CONFIG_RASPI4B_THERMAL_FREQUENCY_BOOT
static struct raspi4b_thermal_frequency_s g_thermal_frequency;

int raspi4b_thermal_frequency_boot_start(void)
{
  const struct raspi4b_thermal_frequency_config_s config =
    {
      .rates = { 1500000000u, 1000000000u, 600000000u },
      .warning_millidegrees = 80000,
      .warning_clear_millidegrees = 75000,
      .critical_millidegrees = 85000,
      .critical_clear_millidegrees = 80000,
      .sample_ticks =
        (unsigned long)(USEC_PER_TICK != 0 ? 1000000u / USEC_PER_TICK : 1u),
      .maximum_failures = 3
    };
  int ret = raspi4b_thermal_frequency_initialize(&g_thermal_frequency,
                                                &config);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_thermal_frequency_start(&g_thermal_frequency);
  if (ret < 0)
    {
      (void)raspi4b_thermal_frequency_uninitialize(&g_thermal_frequency);
    }
  return ret;
}
#endif
