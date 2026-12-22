/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"

#include "bsp/arm64/raspi4b/src/raspi4b_pmu_irq.h"
#include "drivers/perf/armv8_pmu.h"

#define FAKE_COUNTERS 31u
#define FAKE_REGS (ARMV8_PMU_REG_PMINTENCLR + 1u)

struct fake_pmu_s
{
  uint64_t regs[FAKE_REGS];
  uint64_t typer[FAKE_COUNTERS];
  uint64_t count[FAKE_COUNTERS];
  unsigned int cpu;
  int fail_read;
  int fail_write;
  bool fail_once;
};

struct fake_irq_s
{
  xcpt_t handler;
  void *argument;
  unsigned int attached_irq;
  unsigned int attach_calls;
  unsigned int detach_calls;
  unsigned int enable_calls;
  unsigned int disable_calls;
  unsigned int affinity_calls;
  unsigned int affinity_irq;
  uint32_t affinity_mask;
  int attach_error;
  int detach_error;
  bool attached;
  bool enabled;
  bool raise_on_enable;
};

static struct fake_pmu_s g_fake;
static struct fake_irq_s g_irq;
static int g_cpu;
static bool g_interrupt;

static int fake_read(void *context, enum armv8_pmu_register_e reg,
                     uint64_t *value)
{
  struct fake_pmu_s *fake = context;

  if (fake == NULL || value == NULL || reg >= FAKE_REGS ||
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
        *value = fake->typer[fake->regs[ARMV8_PMU_REG_PMSELR] % FAKE_COUNTERS];
        break;
      case ARMV8_PMU_REG_PMXEVCNTR:
        *value = fake->count[fake->regs[ARMV8_PMU_REG_PMSELR] % FAKE_COUNTERS];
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

  if (fake == NULL || reg >= FAKE_REGS ||
      reg == ARMV8_PMU_REG_ID_AA64DFR0 ||
      reg == ARMV8_PMU_REG_PMCEID0 || reg == ARMV8_PMU_REG_PMCEID1)
    {
      return -EINVAL;
    }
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
      case ARMV8_PMU_REG_PMINTENSET:
        fake->regs[ARMV8_PMU_REG_PMINTENSET] |= value;
        break;
      case ARMV8_PMU_REG_PMINTENCLR:
        fake->regs[ARMV8_PMU_REG_PMINTENSET] &= ~value;
        break;
      case ARMV8_PMU_REG_PMSELR:
        fake->regs[ARMV8_PMU_REG_PMSELR] = value % FAKE_COUNTERS;
        break;
      case ARMV8_PMU_REG_PMXEVTYPER:
        fake->typer[fake->regs[ARMV8_PMU_REG_PMSELR] % FAKE_COUNTERS] = value;
        break;
      case ARMV8_PMU_REG_PMXEVCNTR:
        fake->count[fake->regs[ARMV8_PMU_REG_PMSELR] % FAKE_COUNTERS] = value;
        break;
      case ARMV8_PMU_REG_PMOVSCLR:
        fake->regs[ARMV8_PMU_REG_PMOVSCLR] &= ~value;
        break;
      case ARMV8_PMU_REG_PMOVSSET:
        fake->regs[ARMV8_PMU_REG_PMOVSCLR] |= value;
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
  (void)context;
  return 0;
}

static void fake_irq_restore(void *context, uintptr_t flags)
{
  (void)context;
  (void)flags;
}

static const struct armv8_pmu_ops_s g_fake_ops =
{
  .read = fake_read,
  .write = fake_write,
  .current_cpu = fake_current_cpu,
  .irq_save = fake_irq_save,
  .irq_restore = fake_irq_restore
};

int up_cpu_index(void)
{
  return g_cpu;
}

bool up_interrupt_context(void)
{
  return g_interrupt;
}

int irq_attach_exclusive(int irq, xcpt_t handler, void *argument)
{
  assert(handler != NULL && argument != NULL && irq > 15);
  g_irq.attach_calls++;
  if (g_irq.attach_error != 0)
    {
      return g_irq.attach_error;
    }
  if (g_irq.attached)
    {
      return -EBUSY;
    }
  g_irq.handler = handler;
  g_irq.argument = argument;
  g_irq.attached_irq = (unsigned int)irq;
  g_irq.attached = true;
  g_irq.enabled = false;
  return 0;
}

int irq_detach_exclusive(int irq, xcpt_t handler, void *argument)
{
  assert(g_irq.attached && irq == (int)g_irq.attached_irq &&
         handler == g_irq.handler && argument == g_irq.argument);
  g_irq.detach_calls++;
  if (g_irq.detach_error != 0)
    {
      return g_irq.detach_error;
    }
  g_irq.handler = NULL;
  g_irq.argument = NULL;
  g_irq.attached_irq = 0;
  g_irq.attached = false;
  g_irq.enabled = false;
  return 0;
}

void up_enable_irq(int irq)
{
  assert(g_irq.attached && irq == (int)g_irq.attached_irq);
  g_irq.enable_calls++;
  g_irq.enabled = true;
  if (g_irq.raise_on_enable)
    {
      g_irq.raise_on_enable = false;
      g_fake.regs[ARMV8_PMU_REG_PMOVSCLR] |= UINT64_C(1);
      assert(g_irq.handler(irq, NULL, g_irq.argument) == 0);
    }
}

void up_disable_irq(int irq)
{
  assert(g_irq.attached && irq == (int)g_irq.attached_irq);
  g_irq.disable_calls++;
  g_irq.enabled = false;
}

#ifdef CONFIG_SMP
void up_affinity_irq(int irq, cpu_set_t cpuset)
{
  g_irq.affinity_calls++;
  g_irq.affinity_irq = (unsigned int)irq;
  g_irq.affinity_mask = cpuset;
}
#endif

static void reset_fake(void)
{
  memset(&g_fake, 0, sizeof(g_fake));
  g_fake.regs[ARMV8_PMU_REG_ID_AA64DFR0] = 3u << 8;
  g_fake.regs[ARMV8_PMU_REG_PMCR] = UINT64_C(0x41003000);
  g_fake.regs[ARMV8_PMU_REG_PMCEID0] = UINT64_C(0x20101);
  g_fake.regs[ARMV8_PMU_REG_PMCEID1] = UINT64_C(2);
  g_fake.regs[ARMV8_PMU_REG_PMCNTENSET] = 3;
  g_fake.regs[ARMV8_PMU_REG_PMINTENSET] = UINT64_C(0x41);
  g_fake.regs[ARMV8_PMU_REG_PMCCNTR] = UINT64_C(0x12345678);
  g_fake.regs[ARMV8_PMU_REG_PMSELR] = 5;
  g_fake.regs[ARMV8_PMU_REG_PMOVSCLR] = (UINT64_C(1) << 2) |
                                       (UINT64_C(1) << 5);
  g_fake.typer[0] = 0x12;
  g_fake.typer[2] = 0x55;
  g_fake.count[0] = UINT64_C(0x1111);
  g_fake.count[2] = UINT64_C(0x1234);
  g_fake.fail_read = -1;
  g_fake.fail_write = -1;
  memset(&g_irq, 0, sizeof(g_irq));
  g_irq.attach_error = 0;
  g_irq.detach_error = 0;
  g_cpu = 0;
  g_interrupt = false;
}

static void prepare_pmu(struct armv8_pmu_s *pmu, unsigned int cpu)
{
  struct armv8_pmu_info_s info;

  g_fake.cpu = cpu;
  g_cpu = (int)cpu;
  memset(pmu, 0, sizeof(*pmu));
  assert(armv8_pmu_initialize(pmu, &g_fake_ops, &g_fake, cpu, 4) == 0);
  assert(armv8_pmu_probe(pmu, &info) == 0);
}

static struct armv8_pmu_event_s event_cpu(unsigned int counter,
                                         uint64_t initial)
{
  return (struct armv8_pmu_event_s)
    {
      .counter = (uint8_t)counter,
      .event = ARMV8_PMU_EVENT_CPU_CYCLES,
      .initial_value = initial
    };
}

static int dispatch_irq(void)
{
  assert(g_irq.attached && g_irq.handler != NULL);
  return g_irq.handler((int)g_irq.attached_irq, NULL, g_irq.argument);
}

static void assert_core_restored(void)
{
  assert(g_fake.regs[ARMV8_PMU_REG_PMCR] == UINT64_C(0x41003000));
  assert(g_fake.regs[ARMV8_PMU_REG_PMCNTENSET] == 3);
  assert(g_fake.regs[ARMV8_PMU_REG_PMINTENSET] == UINT64_C(0x41));
  assert(g_fake.regs[ARMV8_PMU_REG_PMSELR] == 5);
  assert(g_fake.regs[ARMV8_PMU_REG_PMOVSCLR] ==
         ((UINT64_C(1) << 2) | (UINT64_C(1) << 5)));
  assert(g_fake.typer[0] == 0x12 && g_fake.typer[2] == 0x55);
  assert(g_fake.count[0] == UINT64_C(0x1111));
  assert(g_fake.count[2] == UINT64_C(0x1234));
}

int main(void)
{
  struct armv8_pmu_s pmu;
  struct raspi4b_pmu_irq_s owner;
  struct armv8_pmu_group_values_s values;
  struct armv8_pmu_event_s events[2];
  int ret;

  events[0] = event_cpu(0, UINT64_C(0x1000));
  events[1] = event_cpu(2, UINT64_C(0x2000));

  reset_fake();
  prepare_pmu(&pmu, 0);
  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_pmu_irq_attach(NULL, &pmu, 48) == -EINVAL);
  assert(raspi4b_pmu_irq_attach(&owner, NULL, 48) == -EINVAL);
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 49) == -EINVAL);
  g_interrupt = true;
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == -EPERM);
  g_interrupt = false;
  g_cpu = 1;
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == -ECHILD);
  g_cpu = 0;
  g_irq.attach_error = -EIO;
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == -EIO);
  g_irq.attach_error = 0;

  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == 0);
  assert(owner.ready && owner.attached && !owner.enabled &&
         !owner.running && !owner.fault &&
         owner.identity == &owner && owner.pmu == &pmu &&
         owner.cpu == 0 && owner.irq == 48 &&
         g_irq.attached && !g_irq.enabled);
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == -EBUSY);
  {
    struct raspi4b_pmu_irq_s second = { 0 };
    assert(raspi4b_pmu_irq_attach(&second, &pmu, 48) == -EBUSY);
  }

  assert(raspi4b_pmu_irq_start(NULL, events, 2, 1) == -ENODEV);
  assert(raspi4b_pmu_irq_start(&owner, events, 2, 0) == -EINVAL);
  assert(!g_irq.enabled && !owner.fault);
  g_interrupt = true;
  assert(raspi4b_pmu_irq_start(&owner, events, 2, 1) == -EPERM);
  assert(raspi4b_pmu_irq_read(&owner, &values) == -EPERM);
  assert(raspi4b_pmu_irq_stop(&owner, &values) == -EPERM);
  g_interrupt = false;

  assert(raspi4b_pmu_irq_start(&owner, events, 2, 1) == 0);
  assert(owner.enabled && owner.running && !owner.fault &&
         g_irq.enabled && g_irq.enable_calls == 1 &&
         pmu.state == ARMV8_PMU_RUNNING && pmu.group_session);

  g_fake.count[0] = UINT64_C(0x101);
  g_fake.count[2] = UINT64_C(0x202);
  assert(raspi4b_pmu_irq_read(&owner, &values) == 0 &&
         values.counts[0] == UINT64_C(0x101) &&
         values.counts[2] == UINT64_C(0x202) &&
         values.overflow_mask == 0);

  g_fake.regs[ARMV8_PMU_REG_PMOVSCLR] |= UINT64_C(1);
  assert(dispatch_irq() == 0);
  assert(owner.dispatches == 1 && owner.handled == 1 && owner.errors == 0 &&
         owner.overflow_mask == 1 && owner.enabled && g_irq.enabled &&
         g_fake.regs[ARMV8_PMU_REG_PMINTENSET] == UINT64_C(0x40) &&
         (g_fake.regs[ARMV8_PMU_REG_PMOVSCLR] & UINT64_C(1)) == 0);

  assert(raspi4b_pmu_irq_read(&owner, &values) == 0 &&
         values.counts[0] == UINT64_C(0x101) &&
         values.counts[2] == UINT64_C(0x202) &&
         values.overflow_mask == 1);
  assert(raspi4b_pmu_irq_stop(&owner, &values) == 0 &&
         values.counts[0] == UINT64_C(0x101) &&
         values.counts[2] == UINT64_C(0x202) &&
         values.overflow_mask == 1 && !owner.enabled && !owner.running &&
         !g_irq.enabled && g_irq.disable_calls == 1 &&
         pmu.state == ARMV8_PMU_READY);
  assert_core_restored();
  assert(raspi4b_pmu_irq_stop(&owner, &values) == -EINVAL);
  assert(raspi4b_pmu_irq_close(&owner) == 0);
  assert(owner.identity == NULL && !g_irq.attached && g_irq.detach_calls == 1);

  reset_fake();
  prepare_pmu(&pmu, 0);
  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == 0);
  g_irq.raise_on_enable = true;
  assert(raspi4b_pmu_irq_start(&owner, events, 2, 1) == 0);
  assert(!owner.fault && owner.enabled && owner.running &&
         owner.dispatches == 1 && owner.handled == 1 &&
         owner.overflow_mask == 1 && pmu.group_interrupt_armed == 0);
  assert(raspi4b_pmu_irq_stop(&owner, &values) == 0 &&
         (values.overflow_mask & 1u) != 0);
  assert(raspi4b_pmu_irq_close(&owner) == 0);

  reset_fake();
  prepare_pmu(&pmu, 0);
  memset(&owner, 0, sizeof(owner));
  {
    uint64_t reload[FAKE_COUNTERS] = { 0 };

    reload[0] = UINT64_C(0x3000);
    assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == 0);
    assert(raspi4b_pmu_irq_start_reload(&owner, events, 2, 1, 1, 1,
                                        reload) == 0);
    g_fake.regs[ARMV8_PMU_REG_PMOVSCLR] |= UINT64_C(1);
    assert(dispatch_irq() == 0);
    assert(owner.dispatches == 1 && owner.handled == 1 &&
           owner.overflow_mask == 1u &&
           g_fake.count[0] == UINT64_C(0x3000) &&
           (g_fake.regs[ARMV8_PMU_REG_PMINTENSET] & UINT64_C(1)) != 0);
    g_fake.count[0] = UINT64_C(0x222);
    g_fake.regs[ARMV8_PMU_REG_PMOVSCLR] |= UINT64_C(1);
    assert(dispatch_irq() == 0);
    assert(owner.dispatches == 2 && owner.handled == 2 &&
           owner.overflow_mask == 1u &&
           g_fake.count[0] == UINT64_C(0x222) &&
           (g_fake.regs[ARMV8_PMU_REG_PMINTENSET] & UINT64_C(1)) == 0);
    assert(raspi4b_pmu_irq_stop(&owner, &values) == 0 &&
           values.interrupts == 2 && (values.overflow_mask & 1u) != 0);
    assert(raspi4b_pmu_irq_close(&owner) == 0);
    assert_core_restored();
  }

  reset_fake();
  prepare_pmu(&pmu, 0);
  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == 0);
  events[1].event = 5;
  assert(raspi4b_pmu_irq_start(&owner, events, 2, 1) == -ENOTSUP);
  assert(!owner.fault && !owner.enabled && !g_irq.enabled &&
         pmu.state == ARMV8_PMU_READY);
  assert(raspi4b_pmu_irq_close(&owner) == 0);
  events[1].event = ARMV8_PMU_EVENT_CPU_CYCLES;

  reset_fake();
  prepare_pmu(&pmu, 0);
  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == 0);
  g_fake.fail_write = ARMV8_PMU_REG_PMCNTENCLR;
  assert(raspi4b_pmu_irq_start(&owner, events, 2, 1) == -EIO);
  assert(owner.fault && !owner.enabled && !g_irq.enabled &&
         pmu.state == ARMV8_PMU_FAULT);
  g_fake.fail_write = -1;
  assert(raspi4b_pmu_irq_recover_close(&owner) == 0);
  assert(owner.identity == NULL && !g_irq.attached);
  assert_core_restored();

  reset_fake();
  prepare_pmu(&pmu, 0);
  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == 0);
  assert(raspi4b_pmu_irq_start(&owner, events, 2, 1) == 0);
  g_fake.regs[ARMV8_PMU_REG_PMOVSCLR] &= ~UINT64_C(5);
  assert(dispatch_irq() == -ENOENT);
  assert(owner.fault && !owner.enabled && !g_irq.enabled &&
         owner.errors == 1 && owner.last_error == -ENOENT);
  assert(raspi4b_pmu_irq_stop(&owner, &values) == -EUCLEAN);
  assert(raspi4b_pmu_irq_recover_close(&owner) == 0);
  assert(pmu.state == ARMV8_PMU_READY && !g_irq.attached);

  reset_fake();
  prepare_pmu(&pmu, 0);
  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == 0);
  assert(raspi4b_pmu_irq_start(&owner, events, 2, 1) == 0);
  g_fake.regs[ARMV8_PMU_REG_PMOVSCLR] |= UINT64_C(1);
  g_fake.fail_write = ARMV8_PMU_REG_PMOVSCLR;
  assert(dispatch_irq() == -EIO);
  assert(owner.fault && !owner.enabled && pmu.state == ARMV8_PMU_FAULT);
  g_fake.fail_write = -1;
  assert(raspi4b_pmu_irq_recover_close(&owner) == 0);
  assert_core_restored();

  reset_fake();
  prepare_pmu(&pmu, 0);
  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == 0);
  assert(raspi4b_pmu_irq_start(&owner, events, 2, 1) == 0);
  g_fake.fail_write = ARMV8_PMU_REG_PMXEVTYPER;
  assert(raspi4b_pmu_irq_stop(&owner, &values) == -EIO);
  assert(owner.fault && !owner.enabled && pmu.state == ARMV8_PMU_FAULT);
  g_fake.fail_write = -1;
  assert(raspi4b_pmu_irq_recover_close(&owner) == 0);
  assert_core_restored();

  reset_fake();
  prepare_pmu(&pmu, 0);
  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == 0);
  assert(raspi4b_pmu_irq_start(&owner, events, 2, 1) == 0);
  assert(raspi4b_pmu_irq_stop(&owner, &values) == 0);
  g_irq.detach_error = -EIO;
  assert(raspi4b_pmu_irq_close(&owner) == -EIO);
  assert(owner.fault && g_irq.attached);
  g_irq.detach_error = 0;
  assert(raspi4b_pmu_irq_recover_close(&owner) == 0);
  assert(!g_irq.attached && owner.identity == NULL);

#ifdef CONFIG_SMP
  reset_fake();
  prepare_pmu(&pmu, 2);
  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 50) == 0);
  assert(owner.routed && g_irq.affinity_calls == 1 &&
         g_irq.affinity_irq == 50 && g_irq.affinity_mask == 4u);
  assert(raspi4b_pmu_irq_start(&owner, events, 2, 1) == 0);
  assert(raspi4b_pmu_irq_stop(&owner, &values) == 0);
  assert(raspi4b_pmu_irq_close(&owner) == 0);
  assert(g_irq.affinity_calls == 2 && g_irq.affinity_irq == 50 &&
         g_irq.affinity_mask == 1u);
#else
  reset_fake();
  prepare_pmu(&pmu, 1);
  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 49) == -ENOTSUP);
#endif

  reset_fake();
  prepare_pmu(&pmu, 0);
  memset(&owner, 0, sizeof(owner));
  assert(raspi4b_pmu_irq_attach(&owner, &pmu, 48) == 0);
  g_cpu = 3;
  assert(raspi4b_pmu_irq_start(&owner, events, 2, 1) == -ECHILD);
  assert(raspi4b_pmu_irq_read(&owner, &values) == -ECHILD);
  assert(raspi4b_pmu_irq_stop(&owner, &values) == -ECHILD);
  assert(raspi4b_pmu_irq_close(&owner) == -ECHILD);
  g_cpu = 0;
  assert(raspi4b_pmu_irq_close(&owner) == 0);

  ret = 0;
  return ret;
}
