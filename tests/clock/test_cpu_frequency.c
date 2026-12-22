/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bsp/arm64/raspi4b/src/raspi4b_cpu_frequency.h"
#include "drivers/mailbox/bcm2835_mailbox.h"
#include "sinxos/arch/irq.h"

static bool g_interrupt;
static int g_provider_error;
static uint32_t g_minimum_hz;
static uint32_t g_maximum_hz;
static uint32_t g_rate_hz;
static uint32_t g_clamp_hz;
static unsigned int g_calls;
static int g_set_error;
static bool g_set_error_active;

bool up_interrupt_context(void) { return g_interrupt; }

int raspi4b_clock_firmware_provider(struct firmware_clock_s *provider)
{
  assert(provider != NULL);
  if (g_provider_error < 0)
    {
      return g_provider_error;
    }
  *provider = (struct firmware_clock_s)
    { 0xfe00b880u, 0xc0100000u };
  return 0;
}

int bcm2835_mailbox_property(uintptr_t base, uint32_t bus_address,
                             uint32_t tag, uint32_t *value,
                             unsigned int value_words,
                             unsigned int *response_words)
{
  assert(base == 0xfe00b880u && bus_address == 0xc0100000u &&
         value != NULL && value_words == 2 && response_words != NULL &&
         value[0] == FIRMWARE_CLOCK_ARM);
  g_calls++;
  *response_words = 2;
  switch (tag)
    {
      case 0x00030002u:
        value[1] = g_rate_hz;
        return 0;
      case 0x00030004u:
        value[1] = g_maximum_hz;
        return 0;
      case 0x00030007u:
        value[1] = g_minimum_hz;
        return 0;
      case 0x00038002u:
        if (g_set_error_active)
          {
            g_set_error_active = false;
            return g_set_error;
          }
        g_rate_hz = g_clamp_hz != 0 ? g_clamp_hz : value[1];
        value[1] = g_rate_hz;
        return 0;
      default:
        assert(0 && "unexpected CPU clock tag");
        return -EINVAL;
    }
}

static void reset_model(void)
{
  g_minimum_hz = 200000000u;
  g_maximum_hz = 800000000u;
  g_rate_hz = 600000000u;
  g_clamp_hz = 0;
  g_calls = 0;
  g_set_error = 0;
  g_set_error_active = false;
}

int main(void)
{
  struct raspi4b_cpu_frequency_s cpu;
  struct raspi4b_cpu_frequency_config_s config =
    { 750000000u, 650000000u, 550000000u };
  struct raspi4b_cpu_frequency_status_s status;
  uint32_t actual;

  memset(&cpu, 0, sizeof(cpu));
  reset_model();
  g_provider_error = -ENODEV;
  assert(raspi4b_cpu_frequency_initialize(&cpu, &config) == -ENODEV);
  g_provider_error = 0;
  assert(raspi4b_cpu_frequency_initialize(NULL, &config) == -EINVAL);
  assert(raspi4b_cpu_frequency_initialize(&cpu, NULL) == -EINVAL);
  struct raspi4b_cpu_frequency_config_s bad = config;
  bad.critical_hz = 0;
  assert(raspi4b_cpu_frequency_initialize(&cpu, &bad) == -EINVAL);
  bad = config;
  bad.critical_hz = 660000000u;
  assert(raspi4b_cpu_frequency_initialize(&cpu, &bad) == -EINVAL);
  bad = config;
  bad.warning_hz = 760000000u;
  assert(raspi4b_cpu_frequency_initialize(&cpu, &bad) == -EINVAL);
  assert(raspi4b_cpu_frequency_initialize(&cpu, &config) == 0 &&
         cpu.identity == &cpu && g_calls == 0);
  assert(raspi4b_cpu_frequency_initialize(&cpu, &config) == -EBUSY);
  assert(raspi4b_cpu_frequency_status(&cpu, &status) == 0 &&
         !status.started && !status.fault && status.original_hz == 0);
  assert(raspi4b_cpu_frequency_status(NULL, &status) == -EINVAL);
  assert(raspi4b_cpu_frequency_status(&cpu, NULL) == -EINVAL);
  assert(raspi4b_cpu_frequency_set_level(&cpu,
           RASPI4B_CPU_FREQUENCY_NORMAL, &actual) == -EINVAL);
  assert(raspi4b_cpu_frequency_stop(&cpu) == -EINVAL);
  assert(raspi4b_cpu_frequency_recover_close(&cpu) == -EINVAL);

  g_interrupt = true;
  assert(raspi4b_cpu_frequency_start(&cpu) == -EPERM);
  assert(raspi4b_cpu_frequency_stop(&cpu) == -EPERM);
  assert(raspi4b_cpu_frequency_recover_close(&cpu) == -EPERM);
  assert(raspi4b_cpu_frequency_uninitialize(&cpu) == -EPERM);
  g_interrupt = false;

  reset_model();
  assert(raspi4b_cpu_frequency_start(&cpu) == 0 && g_calls == 5 &&
         cpu.started && !cpu.fault);
  assert(raspi4b_cpu_frequency_status(&cpu, &status) == 0 &&
         status.started && !status.fault &&
         status.original_hz == 600000000u &&
         status.current_hz == 600000000u &&
         status.level == RASPI4B_CPU_FREQUENCY_ORIGINAL &&
         status.requests == 0);
  assert(raspi4b_cpu_frequency_start(&cpu) == -EBUSY);
  cpu.busy = true;
  assert(raspi4b_cpu_frequency_set_level(&cpu,
           RASPI4B_CPU_FREQUENCY_NORMAL, &actual) == -EBUSY);
  assert(raspi4b_cpu_frequency_stop(&cpu) == -EBUSY);
  assert(raspi4b_cpu_frequency_recover_close(&cpu) == -EBUSY);
  cpu.busy = false;

  g_calls = 0;
  actual = 0xdeadbeefu;
  assert(raspi4b_cpu_frequency_set_level(&cpu, 99u,
           &actual) == -EINVAL && g_calls == 0);
  assert(raspi4b_cpu_frequency_set_level(&cpu,
           RASPI4B_CPU_FREQUENCY_NORMAL, NULL) == -EINVAL);
  assert(raspi4b_cpu_frequency_set_level(&cpu,
           RASPI4B_CPU_FREQUENCY_NORMAL, &actual) == 0 &&
         actual == 750000000u && cpu.requests == 1 &&
         cpu.level == RASPI4B_CPU_FREQUENCY_NORMAL && g_rate_hz ==
         750000000u);

  g_clamp_hz = 640000000u;
  assert(raspi4b_cpu_frequency_set_level(&cpu,
           RASPI4B_CPU_FREQUENCY_WARNING, &actual) == 0 &&
         actual == 640000000u && cpu.requests == 2 &&
         cpu.level == RASPI4B_CPU_FREQUENCY_WARNING);
  g_clamp_hz = 660000000u;
  actual = 0xdeadbeefu;
  assert(raspi4b_cpu_frequency_set_level(&cpu,
           RASPI4B_CPU_FREQUENCY_WARNING, &actual) == -EUCLEAN &&
         actual == 0xdeadbeefu && cpu.fault && cpu.started &&
         cpu.last_error == -EUCLEAN && g_rate_hz == 660000000u);
  assert(raspi4b_cpu_frequency_status(&cpu, &status) == 0 &&
         status.fault && status.started &&
         status.level == RASPI4B_CPU_FREQUENCY_WARNING &&
         status.current_hz == 660000000u);
  assert(raspi4b_cpu_frequency_set_level(&cpu,
           RASPI4B_CPU_FREQUENCY_CRITICAL, &actual) == -EUCLEAN);
  assert(raspi4b_cpu_frequency_stop(&cpu) == -EUCLEAN);
  g_clamp_hz = 0;
  assert(raspi4b_cpu_frequency_recover_close(&cpu) == 0 &&
         !cpu.started && !cpu.fault && g_rate_hz == 600000000u &&
         cpu.level == RASPI4B_CPU_FREQUENCY_ORIGINAL);

  reset_model();
  assert(raspi4b_cpu_frequency_start(&cpu) == 0);
  g_clamp_hz = 520000000u;
  actual = 0xdeadbeefu;
  assert(raspi4b_cpu_frequency_set_level(&cpu,
           RASPI4B_CPU_FREQUENCY_CRITICAL, &actual) == -EUCLEAN &&
         actual == 0xdeadbeefu && cpu.fault &&
         cpu.session.fault && g_rate_hz == 520000000u);
  g_clamp_hz = 0;
  assert(raspi4b_cpu_frequency_recover_close(&cpu) == 0 &&
         !cpu.started && !cpu.fault && g_rate_hz == 600000000u);

  reset_model();
  assert(raspi4b_cpu_frequency_start(&cpu) == 0);
  g_clamp_hz = 590000000u;
  actual = 0xdeadbeefu;
  assert(raspi4b_cpu_frequency_set_level(&cpu,
           RASPI4B_CPU_FREQUENCY_ORIGINAL, &actual) == -EUCLEAN &&
         actual == 0xdeadbeefu && cpu.fault && g_rate_hz == 590000000u);
  g_clamp_hz = 0;
  assert(raspi4b_cpu_frequency_recover_close(&cpu) == 0 &&
         !cpu.started && !cpu.fault && g_rate_hz == 600000000u);

  reset_model();
  assert(raspi4b_cpu_frequency_start(&cpu) == 0);
  assert(raspi4b_cpu_frequency_set_level(&cpu,
           RASPI4B_CPU_FREQUENCY_WARNING, &actual) == 0);
  assert(raspi4b_cpu_frequency_set_level(&cpu,
           RASPI4B_CPU_FREQUENCY_ORIGINAL, &actual) == 0 &&
         actual == 600000000u &&
         cpu.level == RASPI4B_CPU_FREQUENCY_ORIGINAL);
  g_clamp_hz = 590000000u;
  assert(raspi4b_cpu_frequency_stop(&cpu) == -EUCLEAN && cpu.fault &&
         cpu.started && g_rate_hz == 590000000u);
  g_clamp_hz = 0;
  assert(raspi4b_cpu_frequency_recover_close(&cpu) == 0 &&
         !cpu.started && !cpu.fault && g_rate_hz == 600000000u);

  reset_model();
  assert(raspi4b_cpu_frequency_start(&cpu) == 0);
  assert(raspi4b_cpu_frequency_set_level(&cpu,
           RASPI4B_CPU_FREQUENCY_NORMAL, &actual) == 0);
  assert(raspi4b_cpu_frequency_stop(&cpu) == 0 && !cpu.started &&
         g_rate_hz == 600000000u && cpu.level ==
         RASPI4B_CPU_FREQUENCY_ORIGINAL);
  assert(raspi4b_cpu_frequency_uninitialize(&cpu) == 0 &&
         cpu.identity == NULL);
  assert(raspi4b_cpu_frequency_uninitialize(&cpu) == -ENODEV);

  reset_model();
  memset(&cpu, 0, sizeof(cpu));
  struct raspi4b_cpu_frequency_config_s high =
    { 1000000000u, 700000000u, 650000000u };
  assert(raspi4b_cpu_frequency_initialize(&cpu, &high) == 0);
  assert(raspi4b_cpu_frequency_start(&cpu) == -ERANGE &&
         !cpu.started && !cpu.fault);
  assert(raspi4b_cpu_frequency_uninitialize(&cpu) == 0);

  puts("Pi 4B CPU frequency controller tests passed.");
  return 0;
}
