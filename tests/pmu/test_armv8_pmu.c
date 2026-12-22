/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/perf/armv8_pmu.h"

#define FAKE_PMU_COUNTERS 31u
#define FAKE_PMU_REGS (ARMV8_PMU_REG_PMINTENCLR + 1u)

struct fake_pmu_s
{
  uint64_t regs[FAKE_PMU_REGS];
  uint64_t typer[FAKE_PMU_COUNTERS];
  uint64_t count[FAKE_PMU_COUNTERS];
  unsigned int cpu;
  int fail_read;
  int fail_write;
  bool fail_once;
  bool overflow_on_count_read;
  unsigned int writes;
  unsigned int irq_depth;
};

static int fake_read(void *context, enum armv8_pmu_register_e reg,
                     uint64_t *value)
{
  struct fake_pmu_s *fake = context;

  if (fake == NULL || value == NULL || reg >= FAKE_PMU_REGS ||
      reg == ARMV8_PMU_REG_PMOVSSET)
    {
      return -EINVAL;
    }
  if ((int)reg == fake->fail_read)
    {
      return -EIO;
    }
  switch (reg)
    {
      case ARMV8_PMU_REG_PMXEVTYPER:
        *value = fake->typer[fake->regs[ARMV8_PMU_REG_PMSELR] %
                             FAKE_PMU_COUNTERS];
        break;
      case ARMV8_PMU_REG_PMXEVCNTR:
        *value = fake->count[fake->regs[ARMV8_PMU_REG_PMSELR] %
                             FAKE_PMU_COUNTERS];
        if (fake->overflow_on_count_read)
          {
            fake->regs[ARMV8_PMU_REG_PMOVSCLR] |=
              UINT64_C(1) << fake->regs[ARMV8_PMU_REG_PMSELR];
          }
        break;
      default:
        *value = fake->regs[reg];
        break;
    }
  return 0;
}

static int fake_write(void *context, enum armv8_pmu_register_e reg,
                      uint64_t value)
{
  struct fake_pmu_s *fake = context;

  if (fake == NULL || reg >= FAKE_PMU_REGS ||
      reg == ARMV8_PMU_REG_ID_AA64DFR0 ||
      reg == ARMV8_PMU_REG_PMCEID0 || reg == ARMV8_PMU_REG_PMCEID1)
    {
      return -EINVAL;
    }
  fake->writes++;
  if ((int)reg == fake->fail_write)
    {
      if (fake->fail_once)
        {
          fake->fail_write = -1;
        }
      return -EIO;
    }

  switch (reg)
    {
      case ARMV8_PMU_REG_PMCNTENSET:
        fake->regs[ARMV8_PMU_REG_PMCNTENSET] |= value;
        break;
      case ARMV8_PMU_REG_PMCNTENCLR:
        fake->regs[ARMV8_PMU_REG_PMCNTENSET] &= ~value;
        break;
      case ARMV8_PMU_REG_PMSELR:
        fake->regs[ARMV8_PMU_REG_PMSELR] =
          value % FAKE_PMU_COUNTERS;
        break;
      case ARMV8_PMU_REG_PMXEVTYPER:
        fake->typer[fake->regs[ARMV8_PMU_REG_PMSELR] %
                    FAKE_PMU_COUNTERS] = value;
        break;
      case ARMV8_PMU_REG_PMXEVCNTR:
        fake->count[fake->regs[ARMV8_PMU_REG_PMSELR] %
                    FAKE_PMU_COUNTERS] = value;
        break;
      case ARMV8_PMU_REG_PMOVSCLR:
        fake->regs[ARMV8_PMU_REG_PMOVSCLR] &= ~value;
        break;
      case ARMV8_PMU_REG_PMOVSSET:
        fake->regs[ARMV8_PMU_REG_PMOVSCLR] |= value;
        break;
      case ARMV8_PMU_REG_PMINTENSET:
        fake->regs[ARMV8_PMU_REG_PMINTENSET] |= value;
        break;
      case ARMV8_PMU_REG_PMINTENCLR:
        fake->regs[ARMV8_PMU_REG_PMINTENSET] &= ~value;
        break;
      default:
        fake->regs[reg] = value;
        break;
    }
  return 0;
}

static unsigned int fake_current_cpu(void *context)
{
  return ((struct fake_pmu_s *)context)->cpu;
}

static uintptr_t fake_irq_save(void *context)
{
  struct fake_pmu_s *fake = context;
  assert(fake != NULL);
  fake->irq_depth++;
  return (uintptr_t)fake->irq_depth;
}

static void fake_irq_restore(void *context, uintptr_t flags)
{
  struct fake_pmu_s *fake = context;
  assert(fake != NULL && fake->irq_depth == flags);
  fake->irq_depth--;
}

static const struct armv8_pmu_ops_s g_fake_ops =
{
  .read = fake_read,
  .write = fake_write,
  .current_cpu = fake_current_cpu,
  .irq_save = fake_irq_save,
  .irq_restore = fake_irq_restore
};

static void reset_fake(struct fake_pmu_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->regs[ARMV8_PMU_REG_ID_AA64DFR0] = 3u << 8;
  fake->regs[ARMV8_PMU_REG_PMCR] = UINT64_C(0x41003000);
  fake->regs[ARMV8_PMU_REG_PMCEID0] = UINT64_C(0x0000000000020101);
  fake->regs[ARMV8_PMU_REG_PMCEID1] = UINT64_C(0x0000000000000002);
  fake->regs[ARMV8_PMU_REG_PMCCFILTR] = 1;
  fake->regs[ARMV8_PMU_REG_PMCNTENSET] = 3;
  fake->regs[ARMV8_PMU_REG_PMCCNTR] = UINT64_C(0x12345678);
  fake->regs[ARMV8_PMU_REG_PMSELR] = 5;
  fake->regs[ARMV8_PMU_REG_PMINTENSET] = UINT64_C(0x41);
  fake->regs[ARMV8_PMU_REG_PMOVSCLR] = (UINT64_C(1) << 2) |
                                       (UINT64_C(1) << 5);
  fake->typer[0] = 0x12;
  fake->count[0] = UINT64_C(0x1111);
  fake->typer[2] = 0x55;
  fake->count[2] = UINT64_C(0x1234);
  fake->fail_read = -1;
  fake->fail_write = -1;
  fake->overflow_on_count_read = false;
}

static void assert_unchanged(const struct fake_pmu_s *fake,
                             const uint64_t saved[FAKE_PMU_REGS])
{
  for (unsigned int i = 0; i < FAKE_PMU_REGS; i++)
    {
      assert(fake->regs[i] == saved[i]);
    }
}

int main(void)
{
  struct armv8_pmu_s pmu = { 0 };
  struct armv8_pmu_info_s info;
  struct fake_pmu_s fake;
  uint64_t saved[FAKE_PMU_REGS];
  uint64_t cycles;
  int ret;

  reset_fake(&fake);
  memcpy(saved, fake.regs, sizeof(saved));
  assert(armv8_pmu_initialize(NULL, &g_fake_ops, &fake, 0, 4) == -EINVAL);
  assert(armv8_pmu_initialize(&pmu, NULL, &fake, 0, 4) == -EINVAL);
  assert(armv8_pmu_initialize(&pmu, &g_fake_ops, &fake, 4, 4) == -EINVAL);
  assert(armv8_pmu_initialize(&pmu, &g_fake_ops, &fake, 0, 0) == -EINVAL);
  assert(armv8_pmu_cycle_start(&pmu) == -EINVAL);
  assert(armv8_pmu_probe(NULL, &info) == -EINVAL);
  assert(armv8_pmu_probe(&pmu, NULL) == -EINVAL);
  assert(armv8_pmu_cycle_read(&pmu, &cycles) == -EINVAL);
  assert(armv8_pmu_cycle_stop(&pmu, &cycles) == -EINVAL);
  assert(armv8_pmu_recover_close(&pmu) == -EINVAL);

  assert(armv8_pmu_initialize(&pmu, &g_fake_ops, &fake, 0, 4) == 0);
  assert(pmu.identity == &pmu && pmu.state == ARMV8_PMU_UNINITIALIZED);
  assert(armv8_pmu_initialize(&pmu, &g_fake_ops, &fake, 0, 4) == -EINVAL);

  fake.cpu = 1;
  memset(&info, 0xa5, sizeof(info));
  ret = armv8_pmu_probe(&pmu, &info);
  assert(ret == -ECHILD && pmu.state == ARMV8_PMU_UNINITIALIZED);
  for (unsigned int i = 0; i < sizeof(info); i++)
    {
      assert(((uint8_t *)&info)[i] == 0xa5);
    }
  fake.cpu = 0;

  fake.fail_read = ARMV8_PMU_REG_PMCEID1;
  assert(armv8_pmu_probe(&pmu, &info) == -EIO);
  assert(pmu.state == ARMV8_PMU_UNINITIALIZED);
  fake.fail_read = -1;

  assert(armv8_pmu_probe(&pmu, &info) == 0);
  assert(pmu.state == ARMV8_PMU_READY &&
         info.pmu_version == 3 && info.counters == 7 &&
         info.implementer == 0x41 && info.idcode == 0 &&
         info.cpu == 0 && info.cpu_count == 4 &&
         info.pmceid0 == UINT64_C(0x20101) &&
         info.pmceid1 == UINT64_C(0x2));
  assert(armv8_pmu_probe(&pmu, &info) == -EINVAL);

  assert(armv8_pmu_cycle_start(&pmu) == 0);
  assert(pmu.state == ARMV8_PMU_RUNNING &&
         fake.regs[ARMV8_PMU_REG_PMCR] ==
           (saved[ARMV8_PMU_REG_PMCR] | UINT64_C(1)) &&
         fake.regs[ARMV8_PMU_REG_PMCNTENSET] ==
           (saved[ARMV8_PMU_REG_PMCNTENSET] | (UINT64_C(1) << 31)) &&
         fake.regs[ARMV8_PMU_REG_PMCCFILTR] == (UINT64_C(1) << 27) &&
         fake.regs[ARMV8_PMU_REG_PMCCNTR] == 0);

  fake.regs[ARMV8_PMU_REG_PMCCNTR] = UINT64_C(0xabcdef);
  cycles = 0;
  assert(armv8_pmu_cycle_read(&pmu, &cycles) == 0 &&
         cycles == UINT64_C(0xabcdef));
  cycles = UINT64_C(0xdeadbeef);
  fake.fail_read = ARMV8_PMU_REG_PMCCNTR;
  assert(armv8_pmu_cycle_read(&pmu, &cycles) == -EIO &&
         cycles == UINT64_C(0xdeadbeef) && pmu.state == ARMV8_PMU_RUNNING);
  fake.fail_read = -1;

  fake.cpu = 2;
  assert(armv8_pmu_cycle_read(&pmu, &cycles) == -ECHILD);
  assert(armv8_pmu_cycle_stop(&pmu, &cycles) == -ECHILD);
  assert(pmu.state == ARMV8_PMU_RUNNING);
  fake.cpu = 0;

  fake.regs[ARMV8_PMU_REG_PMCCNTR] = UINT64_C(0x55aa);
  cycles = 0;
  assert(armv8_pmu_cycle_stop(&pmu, &cycles) == 0 &&
         cycles == UINT64_C(0x55aa) && pmu.state == ARMV8_PMU_READY);
  assert_unchanged(&fake, saved);

  fake.regs[ARMV8_PMU_REG_PMCNTENSET] |= UINT64_C(1) << 31;
  memcpy(saved, fake.regs, sizeof(saved));
  assert(armv8_pmu_cycle_start(&pmu) == 0);
  fake.regs[ARMV8_PMU_REG_PMCCNTR] = 7;
  assert(armv8_pmu_cycle_stop(&pmu, &cycles) == 0 && cycles == 7);
  assert_unchanged(&fake, saved);

  reset_fake(&fake);
  memcpy(saved, fake.regs, sizeof(saved));
  fake.fail_write = ARMV8_PMU_REG_PMCR;
  fake.fail_once = true;
  assert(armv8_pmu_cycle_start(&pmu) == -EIO);
  assert(pmu.state == ARMV8_PMU_READY && !pmu.session_valid);
  assert_unchanged(&fake, saved);
  assert(armv8_pmu_cycle_start(&pmu) == 0);
  fake.regs[ARMV8_PMU_REG_PMCCNTR] = 9;
  assert(armv8_pmu_cycle_stop(&pmu, &cycles) == 0 && cycles == 9);

  reset_fake(&fake);
  memcpy(saved, fake.regs, sizeof(saved));
  fake.fail_write = ARMV8_PMU_REG_PMCNTENCLR;
  assert(armv8_pmu_cycle_start(&pmu) == -EIO);
  assert(pmu.state == ARMV8_PMU_FAULT && pmu.session_valid);
  assert(armv8_pmu_cycle_stop(&pmu, &cycles) == -EINVAL);
  assert(armv8_pmu_cycle_read(&pmu, &cycles) == -EINVAL);
  fake.cpu = 1;
  assert(armv8_pmu_recover_close(&pmu) == -ECHILD &&
         pmu.state == ARMV8_PMU_FAULT);
  fake.cpu = 0;
  assert(armv8_pmu_recover_close(&pmu) == -EIO &&
         pmu.state == ARMV8_PMU_FAULT);
  fake.fail_write = -1;
  assert(armv8_pmu_recover_close(&pmu) == 0 &&
         pmu.state == ARMV8_PMU_READY && !pmu.session_valid);
  assert_unchanged(&fake, saved);
  assert(armv8_pmu_recover_close(&pmu) == -EINVAL);

  reset_fake(&fake);
  memcpy(saved, fake.regs, sizeof(saved));
  assert(armv8_pmu_cycle_start(&pmu) == 0);
  fake.regs[ARMV8_PMU_REG_PMCCNTR] = UINT64_C(0x1234);
  fake.fail_write = ARMV8_PMU_REG_PMCCFILTR;
  cycles = UINT64_C(0xdeadbeef);
  assert(armv8_pmu_cycle_stop(&pmu, &cycles) == -EIO &&
         cycles == UINT64_C(0xdeadbeef) && pmu.state == ARMV8_PMU_FAULT &&
         pmu.session_valid);
  fake.fail_write = -1;
  assert(armv8_pmu_recover_close(&pmu) == 0 && pmu.state == ARMV8_PMU_READY);
  assert_unchanged(&fake, saved);

  reset_fake(&fake);
  memcpy(saved, fake.regs, sizeof(saved));
  assert(armv8_pmu_cycle_start(&pmu) == 0);
  fake.fail_read = ARMV8_PMU_REG_PMCCNTR;
  cycles = UINT64_C(0xdeadbeef);
  assert(armv8_pmu_cycle_stop(&pmu, &cycles) == -EIO &&
         cycles == UINT64_C(0xdeadbeef) && pmu.state == ARMV8_PMU_FAULT);
  fake.fail_read = -1;
  assert(armv8_pmu_recover_close(&pmu) == 0);
  assert_unchanged(&fake, saved);

  {
    struct armv8_pmu_event_s event =
      { .counter = 2, .event = ARMV8_PMU_EVENT_CPU_CYCLES,
        .initial_value = 0 };
    bool overflow;

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    assert(armv8_pmu_event_start(NULL, &event) == -EINVAL);
    assert(armv8_pmu_event_start(&pmu, NULL) == -EINVAL);
    assert(armv8_pmu_event_read(&pmu, &cycles, &overflow) == -EINVAL);
    assert(armv8_pmu_event_stop(&pmu, &cycles, &overflow) == -EINVAL);

    event.counter = 7;
    assert(armv8_pmu_event_start(&pmu, &event) == -EINVAL);
    event.counter = 2;
    event.event = ARMV8_PMU_EVENT_MAX + 1u;
    assert(armv8_pmu_event_start(&pmu, &event) == -EINVAL);
    event.event = 5;
    assert(armv8_pmu_event_start(&pmu, &event) == -ENOTSUP);
    event.event = 0x20;
    assert(armv8_pmu_event_start(&pmu, &event) == -ENOTSUP);
    event.event = 0x21;
    assert(armv8_pmu_event_start(&pmu, &event) == 0);
    assert(fake.typer[2] == 0x21);
    assert(armv8_pmu_event_stop(&pmu, &cycles, &overflow) == 0);
    assert_unchanged(&fake, saved);
    event.event = ARMV8_PMU_EVENT_CPU_CYCLES;
    fake.cpu = 1;
    assert(armv8_pmu_event_start(&pmu, &event) == -ECHILD);
    fake.cpu = 0;
    assert_unchanged(&fake, saved);
    assert(fake.typer[2] == 0x55 && fake.count[2] == UINT64_C(0x1234));

    assert(armv8_pmu_event_start(&pmu, &event) == 0);
    assert(pmu.state == ARMV8_PMU_RUNNING && pmu.event_session &&
           pmu.event_values_saved &&
           fake.regs[ARMV8_PMU_REG_PMSELR] == 2 &&
           fake.typer[2] == ARMV8_PMU_EVENT_CPU_CYCLES &&
           fake.count[2] == 0 &&
           (fake.regs[ARMV8_PMU_REG_PMOVSCLR] & (UINT64_C(1) << 2)) == 0 &&
           (fake.regs[ARMV8_PMU_REG_PMCNTENSET] & (UINT64_C(1) << 2)) != 0);
    assert(armv8_pmu_cycle_start(&pmu) == -EINVAL);
    assert(armv8_pmu_cycle_read(&pmu, &cycles) == -EINVAL);
    assert(armv8_pmu_cycle_stop(&pmu, &cycles) == -EINVAL);

    fake.count[2] = UINT64_C(0x123);
    overflow = true;
    assert(armv8_pmu_event_read(&pmu, &cycles, &overflow) == 0 &&
           cycles == UINT64_C(0x123) && !overflow);
    fake.count[2] = UINT64_C(0x124);
    fake.overflow_on_count_read = true;
    assert(armv8_pmu_event_read(&pmu, &cycles, &overflow) == 0 &&
           cycles == UINT64_C(0x124) && overflow);
    fake.overflow_on_count_read = false;
    fake.cpu = 3;
    assert(armv8_pmu_event_read(&pmu, &cycles, &overflow) == -ECHILD);
    fake.cpu = 0;
    assert(armv8_pmu_event_stop(&pmu, &cycles, &overflow) == 0 &&
           cycles == UINT64_C(0x124) && overflow &&
           pmu.state == ARMV8_PMU_READY && !pmu.event_session &&
           !pmu.session_valid);
    assert_unchanged(&fake, saved);
    assert(fake.typer[2] == 0x55 && fake.count[2] == UINT64_C(0x1234));

    assert(armv8_pmu_cycle_start(&pmu) == 0);
    assert(armv8_pmu_event_start(&pmu, &event) == -EINVAL);
    fake.regs[ARMV8_PMU_REG_PMCCNTR] = 4;
    assert(armv8_pmu_cycle_stop(&pmu, &cycles) == 0 && cycles == 4);

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    fake.fail_write = ARMV8_PMU_REG_PMXEVTYPER;
    fake.fail_once = true;
    assert(armv8_pmu_event_start(&pmu, &event) == -EIO);
    assert(pmu.state == ARMV8_PMU_READY && !pmu.session_valid);
    assert_unchanged(&fake, saved);
    assert(fake.typer[2] == 0x55 && fake.count[2] == UINT64_C(0x1234));

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    fake.fail_write = ARMV8_PMU_REG_PMXEVCNTR;
    assert(armv8_pmu_event_start(&pmu, &event) == -EIO);
    assert(pmu.state == ARMV8_PMU_FAULT && pmu.session_valid);
    fake.fail_write = -1;
    assert(armv8_pmu_recover_close(&pmu) == 0 &&
           pmu.state == ARMV8_PMU_READY);
    assert_unchanged(&fake, saved);
    assert(fake.typer[2] == 0x55 && fake.count[2] == UINT64_C(0x1234));

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    assert(armv8_pmu_event_start(&pmu, &event) == 0);
    fake.fail_read = ARMV8_PMU_REG_PMXEVCNTR;
    cycles = UINT64_C(0xdeadbeef);
    overflow = false;
    assert(armv8_pmu_event_stop(&pmu, &cycles, &overflow) == -EIO &&
           cycles == UINT64_C(0xdeadbeef) && !overflow &&
           pmu.state == ARMV8_PMU_FAULT);
    fake.fail_read = -1;
    assert(armv8_pmu_recover_close(&pmu) == 0);
    assert_unchanged(&fake, saved);
    assert(fake.typer[2] == 0x55 && fake.count[2] == UINT64_C(0x1234));

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    assert(armv8_pmu_event_start(&pmu, &event) == 0);
    fake.fail_write = ARMV8_PMU_REG_PMXEVTYPER;
    cycles = UINT64_C(0xdeadbeef);
    overflow = false;
    assert(armv8_pmu_event_stop(&pmu, &cycles, &overflow) == -EIO &&
           cycles == UINT64_C(0xdeadbeef) && !overflow &&
           pmu.state == ARMV8_PMU_FAULT);
    fake.fail_write = -1;
    assert(armv8_pmu_recover_close(&pmu) == 0);
    assert_unchanged(&fake, saved);
    assert(fake.typer[2] == 0x55 && fake.count[2] == UINT64_C(0x1234));
  }

  {
    struct armv8_pmu_event_s events[2] =
      {
        { .counter = 0, .event = ARMV8_PMU_EVENT_CPU_CYCLES,
          .initial_value = UINT64_C(0x1000) },
        { .counter = 2, .event = ARMV8_PMU_EVENT_INSTRUCTIONS,
          .initial_value = UINT64_C(0x2000) }
      };
    struct armv8_pmu_group_values_s values;
    uint64_t saved_type[FAKE_PMU_COUNTERS];
    uint64_t saved_count[FAKE_PMU_COUNTERS];
    uint64_t reload[FAKE_PMU_COUNTERS] = { 0 };
    uint32_t interrupt_mask;

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    memcpy(saved_type, fake.typer, sizeof(saved_type));
    memcpy(saved_count, fake.count, sizeof(saved_count));

    assert(armv8_pmu_group_start(NULL, events, 2, 0) == -EINVAL);
    assert(armv8_pmu_group_start(&pmu, NULL, 2, 0) == -EINVAL);
    assert(armv8_pmu_group_start(&pmu, events, 0, 0) == -EINVAL);
    assert(armv8_pmu_group_start(&pmu, events,
                                 ARMV8_PMU_MAX_COUNTERS + 1u, 0) == -EINVAL);
    assert(armv8_pmu_group_start(&pmu, events, 2, 1u << 1) == -EINVAL);
    assert(armv8_pmu_group_start(&pmu, events, 2, 1u << 7) == -EINVAL);
    assert(armv8_pmu_group_read(NULL, &values) == -EINVAL);
    assert(armv8_pmu_group_read(&pmu, NULL) == -EINVAL);
    assert(armv8_pmu_group_read(&pmu, &values) == -EINVAL);
    assert(armv8_pmu_group_interrupt(NULL, &interrupt_mask) == -EINVAL);
    assert(armv8_pmu_group_interrupt(&pmu, NULL) == -EINVAL);
    assert(armv8_pmu_group_stop(NULL, &values) == -EINVAL);
    assert(armv8_pmu_group_stop(&pmu, NULL) == -EINVAL);

    events[1].counter = 0;
    assert(armv8_pmu_group_start(&pmu, events, 2, 0) == -EINVAL);
    events[1].counter = 2;
    events[1].event = 5;
    assert(armv8_pmu_group_start(&pmu, events, 2, 0) == -ENOTSUP);
    events[1].event = ARMV8_PMU_EVENT_INSTRUCTIONS;
    assert_unchanged(&fake, saved);

    fake.fail_read = ARMV8_PMU_REG_PMXEVCNTR;
    assert(armv8_pmu_group_start(&pmu, events, 2, 1) == -EIO);
    fake.fail_read = -1;
    assert(pmu.state == ARMV8_PMU_READY && !pmu.session_valid &&
           !pmu.group_session && fake.irq_depth == 0);
    assert_unchanged(&fake, saved);

    assert(armv8_pmu_group_start(&pmu, events, 2, 1u) == 0);
    assert(pmu.state == ARMV8_PMU_RUNNING && pmu.group_session &&
           pmu.group_counter_mask == 5u &&
           pmu.group_interrupt_mask == 1u &&
           pmu.group_interrupt_armed == 1u &&
           fake.regs[ARMV8_PMU_REG_PMCR] ==
             (saved[ARMV8_PMU_REG_PMCR] | UINT64_C(1)) &&
           fake.regs[ARMV8_PMU_REG_PMCNTENSET] == 7u &&
           fake.regs[ARMV8_PMU_REG_PMINTENSET] == 0x41u &&
           fake.typer[0] == ARMV8_PMU_EVENT_CPU_CYCLES &&
           fake.typer[2] == ARMV8_PMU_EVENT_INSTRUCTIONS &&
           fake.count[0] == UINT64_C(0x1000) &&
           fake.count[2] == UINT64_C(0x2000) &&
           (fake.regs[ARMV8_PMU_REG_PMOVSCLR] & 5u) == 0 &&
           (fake.regs[ARMV8_PMU_REG_PMOVSCLR] & (UINT64_C(1) << 5)) != 0 &&
           fake.irq_depth == 0);

    assert(armv8_pmu_cycle_start(&pmu) == -EINVAL);
    assert(armv8_pmu_cycle_read(&pmu, &cycles) == -EINVAL);
    assert(armv8_pmu_cycle_stop(&pmu, &cycles) == -EINVAL);
    assert(armv8_pmu_event_start(&pmu, &events[0]) == -EINVAL);

    fake.count[0] = UINT64_C(0x101);
    fake.count[2] = UINT64_C(0x202);
    fake.regs[ARMV8_PMU_REG_PMOVSCLR] |= UINT64_C(1);
    assert(armv8_pmu_group_read(&pmu, &values) == 0 &&
           values.counts[0] == UINT64_C(0x101) &&
           values.counts[1] == 0 &&
           values.counts[2] == UINT64_C(0x202) &&
           values.pending_mask == 1u && values.overflow_mask == 1u &&
           values.interrupts == 0 && fake.irq_depth == 0);

    fake.cpu = 3;
    assert(armv8_pmu_group_read(&pmu, &values) == -ECHILD);
    assert(armv8_pmu_group_interrupt(&pmu, &interrupt_mask) == -ECHILD);
    assert(armv8_pmu_group_stop(&pmu, &values) == -ECHILD);
    fake.cpu = 0;

    interrupt_mask = UINT32_MAX;
    assert(armv8_pmu_group_interrupt(&pmu, &interrupt_mask) == 0 &&
           interrupt_mask == 1u &&
           fake.regs[ARMV8_PMU_REG_PMINTENSET] == 0x40u &&
           (fake.regs[ARMV8_PMU_REG_PMOVSCLR] & 5u) == 0 &&
           (fake.regs[ARMV8_PMU_REG_PMOVSCLR] & (UINT64_C(1) << 5)) != 0 &&
           pmu.group_interrupt_armed == 0 &&
           pmu.group_interrupt_observed == 1u);
    interrupt_mask = UINT32_MAX;
    assert(armv8_pmu_group_interrupt(&pmu, &interrupt_mask) == 0 &&
           interrupt_mask == 0);
    assert(armv8_pmu_group_read(&pmu, &values) == 0 &&
           values.counts[0] == UINT64_C(0x101) &&
           values.counts[2] == UINT64_C(0x202) &&
           values.pending_mask == 0 && values.overflow_mask == 1u &&
           values.interrupts == 1);

    values.counts[0] = UINT64_C(0xdeadbeef);
    assert(armv8_pmu_group_stop(&pmu, &values) == 0 &&
           values.counts[0] == UINT64_C(0x101) &&
           values.counts[2] == UINT64_C(0x202) &&
           values.overflow_mask == 1u && values.interrupts == 1 &&
           pmu.state == ARMV8_PMU_READY && !pmu.group_session &&
           !pmu.session_valid && fake.irq_depth == 0);
    assert_unchanged(&fake, saved);
    assert(memcmp(fake.typer, saved_type, sizeof(saved_type)) == 0);
    assert(memcmp(fake.count, saved_count, sizeof(saved_count)) == 0);

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    memcpy(saved_type, fake.typer, sizeof(saved_type));
    memcpy(saved_count, fake.count, sizeof(saved_count));
    reload[0] = UINT64_C(0x3000);
    assert(armv8_pmu_group_start_reload(&pmu, events, 2, 1, 3, 1,
                                        reload) == -EINVAL);
    assert(armv8_pmu_group_start_reload(&pmu, events, 2, 1, 1, 0,
                                        reload) == -EINVAL);
    assert(armv8_pmu_group_start_reload(&pmu, events, 2, 1, 1, 1,
                                        NULL) == -EINVAL);
    assert(armv8_pmu_group_start_reload(&pmu, events, 2, 1, 1, 1,
                                        reload) == 0);
    assert(pmu.group_reload_mask == 1u &&
           pmu.group_reload_remaining == 1u &&
           pmu.group_interrupt_armed == 1u && pmu.group_interrupt_count == 0);

    fake.count[0] = UINT64_C(0x111);
    fake.regs[ARMV8_PMU_REG_PMOVSCLR] |= UINT64_C(1);
    assert(armv8_pmu_group_interrupt(&pmu, &interrupt_mask) == 0 &&
           interrupt_mask == 1u && pmu.group_reload_remaining == 0 &&
           pmu.group_interrupt_armed == 1u && pmu.group_interrupt_count == 1 &&
           fake.count[0] == UINT64_C(0x3000) &&
           fake.count[2] == UINT64_C(0x2000) &&
           (fake.regs[ARMV8_PMU_REG_PMINTENSET] & UINT64_C(1)) != 0);
    assert(armv8_pmu_group_read(&pmu, &values) == 0 &&
           values.pending_mask == 0 && values.overflow_mask == 1u &&
           values.interrupts == 1 && values.counts[0] == UINT64_C(0x3000));

    fake.count[0] = UINT64_C(0x222);
    fake.regs[ARMV8_PMU_REG_PMOVSCLR] |= UINT64_C(1);
    assert(armv8_pmu_group_interrupt(&pmu, &interrupt_mask) == 0 &&
           interrupt_mask == 1u && pmu.group_interrupt_armed == 0 &&
           pmu.group_interrupt_count == 2 &&
           fake.count[0] == UINT64_C(0x222) &&
           (fake.regs[ARMV8_PMU_REG_PMINTENSET] & UINT64_C(1)) == 0);
    interrupt_mask = UINT32_MAX;
    assert(armv8_pmu_group_interrupt(&pmu, &interrupt_mask) == 0 &&
           interrupt_mask == 0);
    assert(armv8_pmu_group_stop(&pmu, &values) == 0 &&
           values.overflow_mask == 1u && values.interrupts == 2);
    assert_unchanged(&fake, saved);
    assert(memcmp(fake.typer, saved_type, sizeof(saved_type)) == 0);
    assert(memcmp(fake.count, saved_count, sizeof(saved_count)) == 0);

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    assert(armv8_pmu_group_start_reload(&pmu, events, 2, 1, 1, 1,
                                        reload) == 0);
    fake.regs[ARMV8_PMU_REG_PMOVSCLR] |= UINT64_C(1);
    fake.fail_write = ARMV8_PMU_REG_PMXEVCNTR;
    interrupt_mask = 7;
    assert(armv8_pmu_group_interrupt(&pmu, &interrupt_mask) == -EIO &&
           interrupt_mask == 7 && pmu.state == ARMV8_PMU_FAULT);
    fake.fail_write = -1;
    assert(armv8_pmu_recover_close(&pmu) == 0);
    assert_unchanged(&fake, saved);

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    assert(armv8_pmu_group_start_reload(&pmu, events, 2, 1, 1, 1,
                                        reload) == 0);
    fake.regs[ARMV8_PMU_REG_PMOVSCLR] |= UINT64_C(1);
    fake.fail_write = ARMV8_PMU_REG_PMINTENSET;
    assert(armv8_pmu_group_interrupt(&pmu, &interrupt_mask) == -EIO &&
           pmu.state == ARMV8_PMU_FAULT);
    fake.fail_write = -1;
    assert(armv8_pmu_recover_close(&pmu) == 0);
    assert_unchanged(&fake, saved);

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    fake.fail_write = ARMV8_PMU_REG_PMXEVTYPER;
    fake.fail_once = true;
    assert(armv8_pmu_group_start(&pmu, events, 2, 1) == -EIO);
    assert(pmu.state == ARMV8_PMU_READY && !pmu.group_session &&
           !pmu.session_valid && fake.irq_depth == 0);
    assert_unchanged(&fake, saved);

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    fake.fail_write = ARMV8_PMU_REG_PMCNTENCLR;
    assert(armv8_pmu_group_start(&pmu, events, 2, 1) == -EIO);
    assert(pmu.state == ARMV8_PMU_FAULT && pmu.group_session &&
           fake.irq_depth == 0);
    fake.fail_write = -1;
    assert(armv8_pmu_recover_close(&pmu) == 0 &&
           pmu.state == ARMV8_PMU_READY && !pmu.group_session);
    assert_unchanged(&fake, saved);

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    assert(armv8_pmu_group_start(&pmu, events, 2, 1) == 0);
    fake.fail_read = ARMV8_PMU_REG_PMXEVCNTR;
    values.counts[0] = UINT64_C(0xdeadbeef);
    assert(armv8_pmu_group_read(&pmu, &values) == -EIO &&
           values.counts[0] == UINT64_C(0xdeadbeef) &&
           pmu.state == ARMV8_PMU_FAULT);
    fake.fail_read = -1;
    assert(armv8_pmu_recover_close(&pmu) == 0);
    assert_unchanged(&fake, saved);

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    assert(armv8_pmu_group_start(&pmu, events, 2, 1) == 0);
    fake.regs[ARMV8_PMU_REG_PMOVSCLR] |= UINT64_C(1);
    fake.fail_write = ARMV8_PMU_REG_PMOVSCLR;
    interrupt_mask = UINT32_MAX;
    assert(armv8_pmu_group_interrupt(&pmu, &interrupt_mask) == -EIO &&
           interrupt_mask == UINT32_MAX && pmu.state == ARMV8_PMU_FAULT);
    fake.fail_write = -1;
    assert(armv8_pmu_recover_close(&pmu) == 0);
    assert_unchanged(&fake, saved);

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    assert(armv8_pmu_group_start(&pmu, events, 2, 1) == 0);
    fake.fail_write = ARMV8_PMU_REG_PMXEVTYPER;
    values.counts[0] = UINT64_C(0xdeadbeef);
    assert(armv8_pmu_group_stop(&pmu, &values) == -EIO &&
           values.counts[0] == UINT64_C(0xdeadbeef) &&
           pmu.state == ARMV8_PMU_FAULT);
    fake.fail_write = -1;
    assert(armv8_pmu_recover_close(&pmu) == 0);
    assert_unchanged(&fake, saved);

    reset_fake(&fake);
    memcpy(saved, fake.regs, sizeof(saved));
    assert(armv8_pmu_group_start(&pmu, events, 2, 0) == 0);
    interrupt_mask = 7;
    assert(armv8_pmu_group_interrupt(&pmu, &interrupt_mask) == -EINVAL &&
           interrupt_mask == 7);
    assert(armv8_pmu_group_stop(&pmu, &values) == 0);
    assert_unchanged(&fake, saved);
  }

  reset_fake(&fake);
  memset(&pmu, 0, sizeof(pmu));
  assert(armv8_pmu_initialize(&pmu, &g_fake_ops, &fake, 0, 4) == 0);
  fake.regs[ARMV8_PMU_REG_ID_AA64DFR0] = 0;
  assert(armv8_pmu_probe(&pmu, &info) == -ENODEV);
  memset(&pmu, 0, sizeof(pmu));
  assert(armv8_pmu_initialize(&pmu, &g_fake_ops, &fake, 0, 4) == 0);
  fake.regs[ARMV8_PMU_REG_ID_AA64DFR0] = 4u << 8;
  assert(armv8_pmu_probe(&pmu, &info) == -ENOTSUP);
  memset(&pmu, 0, sizeof(pmu));
  assert(armv8_pmu_initialize(&pmu, &g_fake_ops, &fake, 0, 4) == 0);
  fake.regs[ARMV8_PMU_REG_ID_AA64DFR0] = 3u << 8;
  fake.regs[ARMV8_PMU_REG_PMCR] = UINT64_C(0x4100f800);
  assert(armv8_pmu_probe(&pmu, &info) == -EINVAL);

  return 0;
}
