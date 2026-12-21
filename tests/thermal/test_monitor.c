/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers/thermal/bcm2711_thermal_monitor.h"

#define BASE 0xfd5d2000u

static uint32_t status_register;
static unsigned int read_calls;

uint32_t getreg32(unsigned long address)
{
  assert(address == BASE + BCM2711_THERMAL_REG_OFFSET);
  read_calls++;
  return status_register;
}

static void set_temperature(unsigned int millidegrees)
{
  assert(millidegrees <= 0x3ffu);
  status_register = (1u << 16) | millidegrees;
}

static void invalidate_sensor(void)
{
  status_register = 0;
}

static const struct bcm2711_thermal_s g_sensor =
{
  .base = BASE,
  .size = 0xf00,
  .slope = 1,
  .offset = 0
};

static const struct bcm2711_thermal_monitor_config_s g_config =
{
  .warning_millidegrees = 700,
  .warning_clear_millidegrees = 600,
  .critical_millidegrees = 900,
  .critical_clear_millidegrees = 800,
  .sample_period_us = 1000,
  .maximum_failures = 3
};

static void initialize(struct bcm2711_thermal_monitor_s *monitor)
{
  memset(monitor, 0, sizeof(*monitor));
  assert(!bcm2711_thermal_monitor_initialize(monitor, &g_sensor, &g_config));
}

static void initialization_and_validation(void)
{
  struct bcm2711_thermal_monitor_s monitor;
  struct bcm2711_thermal_monitor_config_s config = g_config;
  struct bcm2711_thermal_s sensor = g_sensor;
  memset(&monitor, 0, sizeof(monitor));
  read_calls = 0;
  assert(bcm2711_thermal_monitor_initialize(NULL, &sensor, &config) ==
         -EINVAL);
  assert(bcm2711_thermal_monitor_initialize(&monitor, NULL, &config) ==
         -EINVAL);
  assert(bcm2711_thermal_monitor_initialize(&monitor, &sensor, NULL) ==
         -EINVAL);
  sensor.base = 0;
  assert(bcm2711_thermal_monitor_initialize(&monitor, &sensor, &config) ==
         -EINVAL);
  sensor = g_sensor;
  config.sample_period_us = 0;
  assert(bcm2711_thermal_monitor_initialize(&monitor, &sensor, &config) ==
         -EINVAL);
  config.sample_period_us = (uint64_t)INT64_MAX + 1u;
  assert(bcm2711_thermal_monitor_initialize(&monitor, &sensor, &config) ==
         -EINVAL);
  config = g_config;
  config.maximum_failures = 0;
  assert(bcm2711_thermal_monitor_initialize(&monitor, &sensor, &config) ==
         -EINVAL);
  config.maximum_failures = BCM2711_THERMAL_MONITOR_MAX_FAILURES + 1u;
  assert(bcm2711_thermal_monitor_initialize(&monitor, &sensor, &config) ==
         -EINVAL);
  config = g_config;
  config.warning_clear_millidegrees = config.warning_millidegrees;
  assert(bcm2711_thermal_monitor_initialize(&monitor, &sensor, &config) ==
         -EINVAL);
  config = g_config;
  config.warning_millidegrees = config.critical_millidegrees;
  assert(bcm2711_thermal_monitor_initialize(&monitor, &sensor, &config) ==
         -EINVAL);
  config = g_config;
  config.critical_clear_millidegrees = config.critical_millidegrees;
  assert(bcm2711_thermal_monitor_initialize(&monitor, &sensor, &config) ==
         -EINVAL);
  assert(read_calls == 0);

  initialize(&monitor);
  assert(bcm2711_thermal_monitor_initialize(&monitor, &g_sensor, &g_config) ==
         -EINVAL);
  struct bcm2711_thermal_monitor_status_s status;
  assert(!bcm2711_thermal_monitor_status(&monitor, &status) &&
         status.level == BCM2711_THERMAL_MONITOR_STARTING &&
         !status.sample_valid && status.millidegrees == 0 &&
         status.last_error == 0 && status.consecutive_failures == 0 &&
         status.sample_attempts == 0);
  int32_t temperature = 1234;
  uint8_t level = 99;
  assert(bcm2711_thermal_monitor_poll(NULL, 0, &temperature, &level) ==
         -ENODEV);
  assert(bcm2711_thermal_monitor_poll(&monitor, 0, NULL, &level) == -EINVAL);
  assert(bcm2711_thermal_monitor_poll(&monitor, 0, &temperature, NULL) ==
         -EINVAL);
  assert(bcm2711_thermal_monitor_status(NULL, &status) == -EINVAL);
  assert(bcm2711_thermal_monitor_status(&monitor, NULL) == -EINVAL);
  struct bcm2711_thermal_monitor_s uninitialized;
  memset(&uninitialized, 0, sizeof(uninitialized));
  assert(bcm2711_thermal_monitor_status(&uninitialized, &status) == -ENODEV);
  assert(bcm2711_thermal_monitor_recover(&monitor, 0) == -EINVAL);
  assert(bcm2711_thermal_monitor_uninitialize(NULL) == -ENODEV);
  assert(!bcm2711_thermal_monitor_uninitialize(&monitor));
  assert(!memcmp(&monitor, &uninitialized, sizeof(monitor)));
  assert(bcm2711_thermal_monitor_uninitialize(&monitor) == -ENODEV);
  assert(read_calls == 0);
}

static void cadence_and_hysteresis(void)
{
  struct bcm2711_thermal_monitor_s monitor;
  struct bcm2711_thermal_monitor_status_s status;
  int32_t temperature;
  uint8_t level;
  read_calls = 0;
  initialize(&monitor);
  set_temperature(650);
  assert(bcm2711_thermal_monitor_poll(&monitor, 0, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_NORMAL && temperature == 650 &&
         level == BCM2711_THERMAL_MONITOR_NORMAL && read_calls == 1);
  assert(!bcm2711_thermal_monitor_status(&monitor, &status) &&
         status.sample_valid && status.millidegrees == 650 &&
         status.sample_attempts == 1);
  temperature = 1234;
  level = 99;
  assert(bcm2711_thermal_monitor_poll(&monitor, 999, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_WAIT && temperature == 1234 && level == 99 &&
         read_calls == 1);
  set_temperature(700);
  assert(bcm2711_thermal_monitor_poll(&monitor, 1000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_WARNING && temperature == 700 &&
         level == BCM2711_THERMAL_MONITOR_WARNING);
  set_temperature(700);
  assert(bcm2711_thermal_monitor_poll(&monitor, 2000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_SAMPLED &&
         level == BCM2711_THERMAL_MONITOR_WARNING);
  set_temperature(650);
  assert(bcm2711_thermal_monitor_poll(&monitor, 3000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_SAMPLED &&
         level == BCM2711_THERMAL_MONITOR_WARNING);
  set_temperature(600);
  assert(bcm2711_thermal_monitor_poll(&monitor, 4000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_NORMAL &&
         level == BCM2711_THERMAL_MONITOR_NORMAL);
  set_temperature(699);
  assert(bcm2711_thermal_monitor_poll(&monitor, 5000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_SAMPLED &&
         level == BCM2711_THERMAL_MONITOR_NORMAL);
  set_temperature(700);
  assert(bcm2711_thermal_monitor_poll(&monitor, 6000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_WARNING);
  set_temperature(900);
  assert(bcm2711_thermal_monitor_poll(&monitor, 7000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL &&
         level == BCM2711_THERMAL_MONITOR_CRITICAL);
  set_temperature(801);
  assert(bcm2711_thermal_monitor_poll(&monitor, 8000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_SAMPLED &&
         level == BCM2711_THERMAL_MONITOR_CRITICAL);
  set_temperature(800);
  assert(bcm2711_thermal_monitor_poll(&monitor, 9000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_WARNING &&
         level == BCM2711_THERMAL_MONITOR_WARNING);
  set_temperature(650);
  assert(bcm2711_thermal_monitor_poll(&monitor, 10000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_SAMPLED &&
         level == BCM2711_THERMAL_MONITOR_WARNING);
  set_temperature(600);
  assert(bcm2711_thermal_monitor_poll(&monitor, 11000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_NORMAL);
  set_temperature(900);
  assert(bcm2711_thermal_monitor_poll(&monitor, 12000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL);
  set_temperature(750);
  assert(bcm2711_thermal_monitor_poll(&monitor, 13000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_WARNING);
  set_temperature(599);
  assert(bcm2711_thermal_monitor_poll(&monitor, 14000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_NORMAL);
  assert(!bcm2711_thermal_monitor_uninitialize(&monitor));
}

static void failures_fault_and_recovery(void)
{
  struct bcm2711_thermal_monitor_s monitor;
  struct bcm2711_thermal_monitor_status_s status;
  int32_t temperature = 1234;
  uint8_t level = 99;
  read_calls = 0;
  initialize(&monitor);
  set_temperature(750);
  assert(bcm2711_thermal_monitor_poll(&monitor, 0, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_WARNING && temperature == 750 &&
         level == BCM2711_THERMAL_MONITOR_WARNING);
  invalidate_sensor();
  assert(bcm2711_thermal_monitor_poll(&monitor, 1000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_SAMPLE_FAILED && temperature == 750 &&
         level == BCM2711_THERMAL_MONITOR_WARNING);
  assert(!bcm2711_thermal_monitor_status(&monitor, &status) &&
         !status.sample_valid && status.millidegrees == 0 &&
         status.last_error == -EIO && status.consecutive_failures == 1 &&
         status.sample_attempts == 2 &&
         status.level == BCM2711_THERMAL_MONITOR_WARNING);
  set_temperature(650);
  assert(bcm2711_thermal_monitor_poll(&monitor, 2000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_SAMPLED &&
         level == BCM2711_THERMAL_MONITOR_WARNING && temperature == 650);
  assert(!bcm2711_thermal_monitor_status(&monitor, &status) &&
         status.sample_valid && status.last_error == 0 &&
         status.consecutive_failures == 0 && status.sample_attempts == 3);
  invalidate_sensor();
  assert(bcm2711_thermal_monitor_poll(&monitor, 3000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_SAMPLE_FAILED &&
         monitor.consecutive_failures == 1);
  assert(bcm2711_thermal_monitor_poll(&monitor, 4000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_SAMPLE_FAILED &&
         monitor.consecutive_failures == 2);
  assert(bcm2711_thermal_monitor_poll(&monitor, 5000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_FAULT &&
         monitor.level == BCM2711_THERMAL_MONITOR_FAULT);
  unsigned int reads = read_calls;
  assert(bcm2711_thermal_monitor_poll(&monitor, 6000, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_FAULT_ACTIVE && read_calls == reads &&
         temperature == 650 && level == BCM2711_THERMAL_MONITOR_WARNING);
  assert(!bcm2711_thermal_monitor_recover(&monitor, 7000));
  assert(monitor.millidegrees == 0 && monitor.next_sample_us == 7000);
  assert(!bcm2711_thermal_monitor_status(&monitor, &status) &&
         status.level == BCM2711_THERMAL_MONITOR_STARTING &&
         !status.sample_valid && status.last_error == 0 &&
         status.consecutive_failures == 0 && status.sample_attempts == 6);
  set_temperature(650);
  temperature = 1234;
  level = 99;
  assert(bcm2711_thermal_monitor_poll(&monitor, 6999, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_NORMAL && temperature == 650 &&
         level == BCM2711_THERMAL_MONITOR_NORMAL && read_calls == 7);
  assert(!bcm2711_thermal_monitor_uninitialize(&monitor));

  struct bcm2711_thermal_monitor_config_s immediate = g_config;
  immediate.maximum_failures = 1;
  memset(&monitor, 0, sizeof(monitor));
  assert(!bcm2711_thermal_monitor_initialize(&monitor, &g_sensor,
                                             &immediate));
  invalidate_sensor();
  assert(bcm2711_thermal_monitor_poll(&monitor, 0, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_FAULT);
  assert(!bcm2711_thermal_monitor_uninitialize(&monitor));
}

static void counter_wrap_and_gap(void)
{
  struct bcm2711_thermal_monitor_s monitor;
  int32_t temperature;
  uint8_t level;
  read_calls = 0;
  initialize(&monitor);
  set_temperature(650);
  assert(bcm2711_thermal_monitor_poll(&monitor, UINT64_MAX - 500,
                                      &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_ENTERED_NORMAL);
  assert(monitor.next_sample_us == 499 && read_calls == 1);
  assert(bcm2711_thermal_monitor_poll(&monitor, 498, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_WAIT && read_calls == 1);
  assert(bcm2711_thermal_monitor_poll(&monitor, 499, &temperature, &level) ==
         BCM2711_THERMAL_MONITOR_SAMPLED && read_calls == 2);
  assert(bcm2711_thermal_monitor_poll(&monitor, 100000, &temperature,
                                      &level) ==
         BCM2711_THERMAL_MONITOR_SAMPLED && read_calls == 3 &&
         monitor.next_sample_us == 101000);
  assert(!bcm2711_thermal_monitor_uninitialize(&monitor));
}

int main(void)
{
  initialization_and_validation();
  cadence_and_hysteresis();
  failures_fault_and_recovery();
  counter_wrap_and_gap();
  puts("BCM2711 thermal monitor tests passed.");
  return 0;
}
