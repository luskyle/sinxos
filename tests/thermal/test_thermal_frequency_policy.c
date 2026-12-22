/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_thermal_frequency.h"
#include "sinxos/arch/irq.h"

_Thread_local bool test_irq;
_Thread_local unsigned int critical_depth;
static char g_log[32];
static unsigned int g_log_size;
static struct raspi4b_cpu_frequency_config_s g_cpu_config;
static struct raspi4b_thermal_guard_config_s g_guard_config;
static int g_cpu_init_error;
static int g_cpu_uninit_error;
static int g_cpu_start_error;
static int g_cpu_stop_error;
static int g_cpu_recover_error;
static int g_cpu_set_error;
static int g_guard_init_error;
static int g_guard_start_error;
static int g_guard_stop_error;
static int g_guard_recover_error;
static int g_guard_uninit_error;
static uint32_t g_current_hz = 600000000u;

static void log_event(char event)
{
  assert(g_log_size + 1u < sizeof(g_log));
  g_log[g_log_size++] = event;
  g_log[g_log_size] = 0;
}

int raspi4b_cpu_frequency_initialize(
  struct raspi4b_cpu_frequency_s *controller,
  const struct raspi4b_cpu_frequency_config_s *config)
{
  assert(controller != NULL && config != NULL && !test_irq);
  if (g_cpu_init_error < 0) return g_cpu_init_error;
  memset(controller, 0, sizeof(*controller));
  controller->identity = controller;
  controller->config = *config;
  g_cpu_config = *config;
  log_event('C');
  return 0;
}

int raspi4b_cpu_frequency_uninitialize(
  struct raspi4b_cpu_frequency_s *controller)
{
  assert(controller != NULL && controller->identity == controller);
  if (g_cpu_uninit_error < 0) return g_cpu_uninit_error;
  if (controller->started || controller->fault) return -EBUSY;
  memset(controller, 0, sizeof(*controller));
  log_event('c');
  return 0;
}

int raspi4b_cpu_frequency_start(struct raspi4b_cpu_frequency_s *controller)
{
  assert(controller != NULL && controller->identity == controller);
  if (g_cpu_start_error < 0)
    {
      if (g_cpu_start_error == -EUCLEAN) controller->fault = true;
      return g_cpu_start_error;
    }
  controller->started = true;
  controller->session.original_hz = g_current_hz;
  controller->session.current_hz = g_current_hz;
  log_event('s');
  return 0;
}

int raspi4b_cpu_frequency_stop(struct raspi4b_cpu_frequency_s *controller)
{
  assert(controller != NULL && controller->identity == controller);
  if (controller->fault) return -EUCLEAN;
  if (g_cpu_stop_error < 0)
    {
      controller->fault = true;
      return g_cpu_stop_error;
    }
  controller->started = false;
  g_current_hz = controller->session.original_hz;
  log_event('S');
  return 0;
}

int raspi4b_cpu_frequency_recover_close(
  struct raspi4b_cpu_frequency_s *controller)
{
  assert(controller != NULL && controller->identity == controller);
  if (!controller->fault) return -EINVAL;
  if (g_cpu_recover_error < 0) return g_cpu_recover_error;
  controller->fault = false;
  controller->started = false;
  g_current_hz = controller->session.original_hz;
  log_event('R');
  return 0;
}

int raspi4b_cpu_frequency_set_level(
  struct raspi4b_cpu_frequency_s *controller, uint8_t level,
  uint32_t *actual_hz)
{
  assert(controller != NULL && controller->identity == controller &&
         actual_hz != NULL);
  if (!controller->started || controller->fault) return -EINVAL;
  if (g_cpu_set_error < 0)
    {
      controller->fault = true;
      return g_cpu_set_error;
    }
  controller->level = level;
  *actual_hz = g_current_hz;
  log_event('a');
  return 0;
}

int raspi4b_cpu_frequency_status(
  const struct raspi4b_cpu_frequency_s *controller,
  struct raspi4b_cpu_frequency_status_s *status)
{
  assert(controller != NULL && controller->identity == controller &&
         status != NULL);
  *status = (struct raspi4b_cpu_frequency_status_s)
    { controller->config.normal_hz, controller->config.warning_hz,
      controller->config.critical_hz, controller->session.original_hz,
      controller->session.current_hz, controller->requests,
      controller->last_error, controller->level, controller->started,
      controller->fault };
  return 0;
}

int raspi4b_thermal_guard_initialize(
  struct raspi4b_thermal_guard_s *guard,
  const struct raspi4b_thermal_guard_config_s *config)
{
  assert(guard != NULL && config != NULL && !test_irq);
  if (g_guard_init_error < 0) return g_guard_init_error;
  memset(guard, 0, sizeof(*guard));
  guard->identity = guard;
  guard->worker.stats.state = RASPI4B_THERMAL_WORKER_IDLE;
  guard->action = config->action;
  guard->action_argument = config->action_argument;
  g_guard_config = *config;
  log_event('G');
  return 0;
}

int raspi4b_thermal_guard_start(struct raspi4b_thermal_guard_s *guard)
{
  assert(guard != NULL && guard->identity == guard);
  if (g_guard_start_error < 0)
    {
      if (g_guard_start_error == -EUCLEAN)
        guard->worker.stats.state = RASPI4B_THERMAL_WORKER_FAILED;
      return g_guard_start_error;
    }
  guard->worker.stats.state = RASPI4B_THERMAL_WORKER_RUNNING;
  log_event('g');
  return 0;
}

int raspi4b_thermal_guard_stop(struct raspi4b_thermal_guard_s *guard)
{
  assert(guard != NULL && guard->identity == guard);
  if (g_guard_stop_error < 0) return g_guard_stop_error;
  if (guard->worker.stats.state == RASPI4B_THERMAL_WORKER_FAILED)
    return -EUCLEAN;
  guard->worker.stats.state = RASPI4B_THERMAL_WORKER_CLOSED;
  log_event('t');
  return 0;
}

int raspi4b_thermal_guard_recover(struct raspi4b_thermal_guard_s *guard)
{
  assert(guard != NULL && guard->identity == guard);
  if (g_guard_recover_error < 0) return g_guard_recover_error;
  guard->worker.stats.state = RASPI4B_THERMAL_WORKER_CLOSED;
  log_event('r');
  return 0;
}

int raspi4b_thermal_guard_snapshot(
  const struct raspi4b_thermal_guard_s *guard,
  struct raspi4b_thermal_guard_event_s *events,
  struct raspi4b_thermal_worker_stats_s *stats)
{
  assert(guard != NULL && guard->identity == guard && events != NULL &&
         stats != NULL);
  *events = guard->events;
  *stats = guard->worker.stats;
  return 0;
}

int raspi4b_thermal_guard_uninitialize(struct raspi4b_thermal_guard_s *guard)
{
  assert(guard != NULL && guard->identity == guard);
  if (g_guard_uninit_error < 0) return g_guard_uninit_error;
  if (guard->worker.stats.state == RASPI4B_THERMAL_WORKER_RUNNING)
    return -EBUSY;
  memset(guard, 0, sizeof(*guard));
  log_event('U');
  return 0;
}

static void reset_model(void)
{
  g_log_size = 0;
  g_log[0] = 0;
  g_cpu_init_error = 0;
  g_cpu_uninit_error = 0;
  g_cpu_start_error = 0;
  g_cpu_stop_error = 0;
  g_cpu_recover_error = 0;
  g_cpu_set_error = 0;
  g_guard_init_error = 0;
  g_guard_start_error = 0;
  g_guard_stop_error = 0;
  g_guard_recover_error = 0;
  g_guard_uninit_error = 0;
  g_current_hz = 600000000u;
}

static struct raspi4b_thermal_frequency_config_s config(void)
{
  return (struct raspi4b_thermal_frequency_config_s)
    { { 1500000000u, 1000000000u, 600000000u },
      80000, 75000, 85000, 80000, 1000, 3 };
}

int main(void)
{
  struct raspi4b_thermal_frequency_s policy;
  struct raspi4b_thermal_frequency_config_s cfg = config();
  struct raspi4b_thermal_frequency_status_s status;
  struct bcm2711_thermal_monitor_status_s monitor = { 0 };

  reset_model();
  memset(&policy, 0, sizeof(policy));
  test_irq = false;
  critical_depth = 0;
  assert(raspi4b_thermal_frequency_initialize(NULL, &cfg) == -EINVAL);
  assert(raspi4b_thermal_frequency_initialize(&policy, NULL) == -EINVAL);
  g_cpu_init_error = -ENODEV;
  assert(raspi4b_thermal_frequency_initialize(&policy, &cfg) == -ENODEV &&
         policy.identity == NULL);
  reset_model();
  g_guard_init_error = -ENOMEM;
  assert(raspi4b_thermal_frequency_initialize(&policy, &cfg) == -ENOMEM &&
         policy.identity == NULL && strcmp(g_log, "Cc") == 0);
  reset_model();
  assert(raspi4b_thermal_frequency_initialize(&policy, &cfg) == 0 &&
         strcmp(g_log, "CG") == 0 && policy.identity == &policy &&
         g_cpu_config.normal_hz == 1500000000u &&
         g_guard_config.action == raspi4b_thermal_frequency_action &&
         g_guard_config.action_argument == &policy.cpu);
  assert(raspi4b_thermal_frequency_initialize(&policy, &cfg) == -EBUSY);

  g_log_size = 0;
  g_log[0] = 0;
  assert(raspi4b_thermal_frequency_start(&policy) == 0 &&
         strcmp(g_log, "sg") == 0 && policy.started);
  assert(raspi4b_thermal_frequency_start(&policy) == -EBUSY);
  g_log_size = 0;
  g_log[0] = 0;
  assert(raspi4b_thermal_frequency_stop(&policy) == 0 &&
         strcmp(g_log, "tS") == 0 && !policy.started &&
         g_current_hz == 600000000u);
  assert(raspi4b_thermal_frequency_stop(&policy) == -EINVAL);

  g_log_size = 0;
  g_log[0] = 0;
  g_cpu_start_error = -ERANGE;
  assert(raspi4b_thermal_frequency_start(&policy) == -ERANGE &&
         strcmp(g_log, "") == 0 && !policy.started && !policy.fault);
  reset_model();
  g_guard_start_error = -EIO;
  assert(raspi4b_thermal_frequency_start(&policy) == -EIO &&
         strcmp(g_log, "sS") == 0 && !policy.started && !policy.fault);
  reset_model();
  g_guard_start_error = -EUCLEAN;
  assert(raspi4b_thermal_frequency_start(&policy) == -EUCLEAN &&
         strcmp(g_log, "srS") == 0 && !policy.started && !policy.fault);
  reset_model();
  g_guard_start_error = -EUCLEAN;
  g_guard_recover_error = -EIO;
  assert(raspi4b_thermal_frequency_start(&policy) == -EUCLEAN &&
         policy.fault && !policy.started);
  g_guard_recover_error = 0;
  g_guard_stop_error = 0;
  assert(raspi4b_thermal_frequency_recover_close(&policy) == 0 &&
         strcmp(g_log, "sSr") == 0 && !policy.fault);

  reset_model();
  assert(raspi4b_thermal_frequency_start(&policy) == 0);
  g_log_size = 0;
  g_log[0] = 0;
  assert(g_guard_config.action(g_guard_config.action_argument, &monitor,
           BCM2711_THERMAL_MONITOR_ENTERED_CRITICAL) == 0 &&
         strcmp(g_log, "a") == 0);
  g_cpu_set_error = -EUCLEAN;
  assert(g_guard_config.action(g_guard_config.action_argument, &monitor,
           BCM2711_THERMAL_MONITOR_ENTERED_FAULT) == -EUCLEAN &&
         policy.cpu.fault);
  assert(raspi4b_thermal_frequency_status(&policy, &status) == 0 &&
         status.fault && status.cpu.fault && status.started);
  assert(raspi4b_thermal_frequency_stop(&policy) == -EUCLEAN &&
         policy.fault && policy.started);
  g_cpu_recover_error = 0;
  assert(raspi4b_thermal_frequency_recover_close(&policy) == 0 &&
         !policy.fault && !policy.started && !policy.cpu.fault);

  reset_model();
  assert(raspi4b_thermal_frequency_start(&policy) == 0);
  policy.guard.worker.stats.state = RASPI4B_THERMAL_WORKER_FAILED;
  assert(raspi4b_thermal_frequency_stop(&policy) == -EUCLEAN &&
         policy.fault && policy.started && policy.cpu.started);
  assert(raspi4b_thermal_frequency_recover_close(&policy) == 0 &&
         !policy.fault && !policy.started && !policy.cpu.started);

  test_irq = true;
  assert(raspi4b_thermal_frequency_start(&policy) == -EPERM);
  assert(raspi4b_thermal_frequency_stop(&policy) == -EPERM);
  assert(raspi4b_thermal_frequency_recover_close(&policy) == -EPERM);
  assert(raspi4b_thermal_frequency_uninitialize(&policy) == -EPERM);
  test_irq = false;
  g_log_size = 0;
  g_log[0] = 0;
  assert(raspi4b_thermal_frequency_uninitialize(&policy) == 0 &&
         policy.identity == NULL && strcmp(g_log, "Uc") == 0);
  assert(raspi4b_thermal_frequency_uninitialize(&policy) == -ENODEV);

  puts("Pi 4B thermal frequency policy tests passed.");
  return 0;
}
