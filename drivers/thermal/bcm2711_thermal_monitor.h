/****************************************************************************
 * drivers/thermal/bcm2711_thermal_monitor.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "bcm2711_thermal.h"

#define BCM2711_THERMAL_MONITOR_MAX_FAILURES 16u

enum bcm2711_thermal_monitor_level_e
{
  BCM2711_THERMAL_MONITOR_STARTING = 0,
  BCM2711_THERMAL_MONITOR_NORMAL,
  BCM2711_THERMAL_MONITOR_WARNING,
  BCM2711_THERMAL_MONITOR_CRITICAL,
  BCM2711_THERMAL_MONITOR_FAULT
};

enum bcm2711_thermal_monitor_action_e
{
  BCM2711_THERMAL_MONITOR_WAIT = 0,
  BCM2711_THERMAL_MONITOR_SAMPLED,
  BCM2711_THERMAL_MONITOR_SAMPLE_FAILED,
  BCM2711_THERMAL_MONITOR_ENTERED_NORMAL,
  BCM2711_THERMAL_MONITOR_ENTERED_WARNING,
  BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL,
  BCM2711_THERMAL_MONITOR_ENTERED_FAULT,
  BCM2711_THERMAL_MONITOR_FAULT_ACTIVE
};

struct bcm2711_thermal_monitor_config_s
{
  int32_t warning_millidegrees;
  int32_t warning_clear_millidegrees;
  int32_t critical_millidegrees;
  int32_t critical_clear_millidegrees;
  uint64_t sample_period_us;
  uint8_t maximum_failures; /* 1..16 consecutive failed samples. */
};

struct bcm2711_thermal_monitor_status_s
{
  uint8_t level;
  bool sample_valid;
  int32_t millidegrees;
  int last_error;
  uint8_t consecutive_failures;
  uint64_t sample_attempts;
};

struct bcm2711_thermal_monitor_s
{
  struct bcm2711_thermal_monitor_s *identity;
  struct bcm2711_thermal_s sensor;
  struct bcm2711_thermal_monitor_config_s config;
  uint64_t next_sample_us;
  uint64_t sample_attempts;
  int32_t millidegrees;
  int last_error;
  uint8_t level;
  uint8_t consecutive_failures;
  bool immediate;
  bool sample_valid;
};

/* Validate one sensor and monotonic thresholds:
 * warning_clear < warning < critical and critical_clear < critical. The
 * sample period must be 1..INT64_MAX microseconds and maximum_failures 1..16.
 * No sample is read during initialization. */
int bcm2711_thermal_monitor_initialize(
  struct bcm2711_thermal_monitor_s *monitor,
  const struct bcm2711_thermal_s *sensor,
  const struct bcm2711_thermal_monitor_config_s *config);

/* Perform at most one due sensor read. WAIT and steady FAULT perform no read;
 * successful samples publish temperature and level. A failed sample publishes
 * SAMPLE_FAILED until the bounded failure count reaches FAULT. The first due
 * sample and reads scheduled across uint64 counter wrap are supported. */
int bcm2711_thermal_monitor_poll(
  struct bcm2711_thermal_monitor_s *monitor, uint64_t now_us,
  int32_t *millidegrees, uint8_t *level);

/* Copy the latest level, last-success temperature, errno and failure count. */
int bcm2711_thermal_monitor_status(
  const struct bcm2711_thermal_monitor_s *monitor,
  struct bcm2711_thermal_monitor_status_s *status);

/* Explicitly leave FAULT. The next poll performs one immediate healthy read;
 * thresholds are evaluated again from STARTING and stale temperature is
 * discarded. Other states return -EINVAL. */
int bcm2711_thermal_monitor_recover(
  struct bcm2711_thermal_monitor_s *monitor, uint64_t now_us);

/* Erase configuration, last sample and binding without touching hardware. */
int bcm2711_thermal_monitor_uninitialize(
  struct bcm2711_thermal_monitor_s *monitor);
