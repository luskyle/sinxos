/****************************************************************************
 * drivers/thermal/bcm2711_thermal_monitor.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "bcm2711_thermal_monitor.h"

static bool valid(const struct bcm2711_thermal_monitor_s *monitor)
{
  return monitor != NULL && monitor->identity == monitor;
}

static bool config_valid(
  const struct bcm2711_thermal_monitor_config_s *config)
{
  return config != NULL && config->sample_period_us != 0 &&
         config->sample_period_us <= (uint64_t)INT64_MAX &&
         config->maximum_failures != 0 &&
         config->maximum_failures <=
           BCM2711_THERMAL_MONITOR_MAX_FAILURES &&
         config->warning_clear_millidegrees <
           config->warning_millidegrees &&
         config->warning_millidegrees <
           config->critical_millidegrees &&
         config->critical_clear_millidegrees <
           config->critical_millidegrees;
}

static uint8_t next_level(uint8_t previous, int32_t millidegrees,
                          const struct bcm2711_thermal_monitor_config_s *config)
{
  if (previous == BCM2711_THERMAL_MONITOR_CRITICAL &&
      millidegrees > config->critical_clear_millidegrees)
    {
      return BCM2711_THERMAL_MONITOR_CRITICAL;
    }
  if (millidegrees >= config->critical_millidegrees)
    {
      return BCM2711_THERMAL_MONITOR_CRITICAL;
    }
  if (millidegrees >= config->warning_millidegrees)
    {
      return BCM2711_THERMAL_MONITOR_WARNING;
    }
  if ((previous == BCM2711_THERMAL_MONITOR_WARNING ||
       previous == BCM2711_THERMAL_MONITOR_CRITICAL) &&
      millidegrees > config->warning_clear_millidegrees)
    {
      return BCM2711_THERMAL_MONITOR_WARNING;
    }
  return BCM2711_THERMAL_MONITOR_NORMAL;
}

static int entered_action(uint8_t previous, uint8_t current)
{
  if (previous == current)
    {
      return BCM2711_THERMAL_MONITOR_SAMPLED;
    }
  switch (current)
    {
      case BCM2711_THERMAL_MONITOR_NORMAL:
        return BCM2711_THERMAL_MONITOR_ENTERED_NORMAL;
      case BCM2711_THERMAL_MONITOR_WARNING:
        return BCM2711_THERMAL_MONITOR_ENTERED_WARNING;
      case BCM2711_THERMAL_MONITOR_CRITICAL:
        return BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL;
      default:
        return BCM2711_THERMAL_MONITOR_SAMPLED;
    }
}

static bool sample_due(const struct bcm2711_thermal_monitor_s *monitor,
                       uint64_t now_us)
{
  if (monitor->immediate)
    {
      return true;
    }
  return (int64_t)(now_us - monitor->next_sample_us) >= 0;
}

int bcm2711_thermal_monitor_initialize(
  struct bcm2711_thermal_monitor_s *monitor,
  const struct bcm2711_thermal_s *sensor,
  const struct bcm2711_thermal_monitor_config_s *config)
{
  if (monitor == NULL || sensor == NULL ||
      monitor->identity != NULL || !config_valid(config) ||
      bcm2711_thermal_validate(sensor) < 0)
    {
      return -EINVAL;
    }
  memset(monitor, 0, sizeof(*monitor));
  monitor->sensor = *sensor;
  monitor->config = *config;
  monitor->immediate = true;
  monitor->level = BCM2711_THERMAL_MONITOR_STARTING;
  monitor->identity = monitor;
  return 0;
}

int bcm2711_thermal_monitor_poll(
  struct bcm2711_thermal_monitor_s *monitor, uint64_t now_us,
  int32_t *millidegrees, uint8_t *level)
{
  if (!valid(monitor))
    {
      return -ENODEV;
    }
  if (millidegrees == NULL || level == NULL)
    {
      return -EINVAL;
    }
  if (monitor->level == BCM2711_THERMAL_MONITOR_FAULT)
    {
      return BCM2711_THERMAL_MONITOR_FAULT_ACTIVE;
    }
  if (!sample_due(monitor, now_us))
    {
      return BCM2711_THERMAL_MONITOR_WAIT;
    }
  monitor->immediate = false;
  monitor->next_sample_us = now_us + monitor->config.sample_period_us;
  monitor->sample_attempts++;
  int temperature;
  int ret = bcm2711_thermal_read_millidegrees(&monitor->sensor, &temperature);
  if (ret < 0)
    {
      monitor->sample_valid = false;
      monitor->last_error = ret;
      if (monitor->consecutive_failures < UINT8_MAX)
        {
          monitor->consecutive_failures++;
        }
      if (monitor->consecutive_failures >=
          monitor->config.maximum_failures)
        {
          monitor->level = BCM2711_THERMAL_MONITOR_FAULT;
          return BCM2711_THERMAL_MONITOR_ENTERED_FAULT;
        }
      return BCM2711_THERMAL_MONITOR_SAMPLE_FAILED;
    }
  uint8_t previous = monitor->level;
  uint8_t current = next_level(previous, temperature, &monitor->config);
  monitor->millidegrees = temperature;
  monitor->last_error = 0;
  monitor->consecutive_failures = 0;
  monitor->sample_valid = true;
  monitor->level = current;
  *millidegrees = temperature;
  *level = current;
  return entered_action(previous, current);
}

int bcm2711_thermal_monitor_status(
  const struct bcm2711_thermal_monitor_s *monitor,
  struct bcm2711_thermal_monitor_status_s *status)
{
  if (monitor == NULL || status == NULL)
    {
      return -EINVAL;
    }
  if (!valid(monitor))
    {
      return -ENODEV;
    }
  status->level = monitor->level;
  status->sample_valid = monitor->sample_valid;
  status->millidegrees = monitor->sample_valid ? monitor->millidegrees : 0;
  status->last_error = monitor->last_error;
  status->consecutive_failures = monitor->consecutive_failures;
  status->sample_attempts = monitor->sample_attempts;
  return 0;
}

int bcm2711_thermal_monitor_recover(
  struct bcm2711_thermal_monitor_s *monitor, uint64_t now_us)
{
  if (!valid(monitor))
    {
      return -ENODEV;
    }
  if (monitor->level != BCM2711_THERMAL_MONITOR_FAULT)
    {
      return -EINVAL;
    }
  monitor->next_sample_us = now_us;
  monitor->millidegrees = 0;
  monitor->last_error = 0;
  monitor->level = BCM2711_THERMAL_MONITOR_STARTING;
  monitor->consecutive_failures = 0;
  monitor->immediate = true;
  monitor->sample_valid = false;
  return 0;
}

int bcm2711_thermal_monitor_uninitialize(
  struct bcm2711_thermal_monitor_s *monitor)
{
  if (!valid(monitor))
    {
      return -ENODEV;
    }
  memset(monitor, 0, sizeof(*monitor));
  return 0;
}
