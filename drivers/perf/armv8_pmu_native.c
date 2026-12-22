/****************************************************************************
 * drivers/perf/armv8_pmu_native.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/arch/arm64/barriers.h"

#include "armv8_pmu.h"

static int native_read(void *context, enum armv8_pmu_register_e reg,
                       uint64_t *value)
{
  (void)context;

  if (value == NULL)
    {
      return -EINVAL;
    }

  switch (reg)
    {
      case ARMV8_PMU_REG_ID_AA64DFR0:
        *value = read_sysreg(id_aa64dfr0_el1);
        return 0;
      case ARMV8_PMU_REG_PMCR:
        *value = read_sysreg(pmcr_el0);
        return 0;
      case ARMV8_PMU_REG_PMCEID0:
        *value = read_sysreg(pmceid0_el0);
        return 0;
      case ARMV8_PMU_REG_PMCEID1:
        *value = read_sysreg(pmceid1_el0);
        return 0;
      case ARMV8_PMU_REG_PMCCFILTR:
        *value = read_sysreg(pmccfiltr_el0);
        return 0;
      case ARMV8_PMU_REG_PMCNTENSET:
        *value = read_sysreg(pmcntenset_el0);
        return 0;
      case ARMV8_PMU_REG_PMCCNTR:
        *value = read_sysreg(pmccntr_el0);
        return 0;
      case ARMV8_PMU_REG_PMSELR:
        *value = read_sysreg(pmselr_el0);
        return 0;
      case ARMV8_PMU_REG_PMXEVTYPER:
        *value = read_sysreg(pmxevtyper_el0);
        return 0;
      case ARMV8_PMU_REG_PMXEVCNTR:
        *value = read_sysreg(pmxevcntr_el0);
        return 0;
      case ARMV8_PMU_REG_PMOVSCLR:
        *value = read_sysreg(pmovsclr_el0);
        return 0;
      case ARMV8_PMU_REG_PMINTENSET:
        *value = read_sysreg(pmintenset_el1);
        return 0;
      default:
        return -EINVAL;
    }
}

static int native_write(void *context, enum armv8_pmu_register_e reg,
                        uint64_t value)
{
  (void)context;

  switch (reg)
    {
      case ARMV8_PMU_REG_PMCCFILTR:
        write_sysreg(value, pmccfiltr_el0);
        break;
      case ARMV8_PMU_REG_PMCNTENSET:
        write_sysreg(value, pmcntenset_el0);
        break;
      case ARMV8_PMU_REG_PMCNTENCLR:
        write_sysreg(value, pmcntenclr_el0);
        break;
      case ARMV8_PMU_REG_PMCCNTR:
        write_sysreg(value, pmccntr_el0);
        break;
      case ARMV8_PMU_REG_PMCR:
        write_sysreg(value, pmcr_el0);
        break;
      case ARMV8_PMU_REG_PMSELR:
        write_sysreg(value, pmselr_el0);
        break;
      case ARMV8_PMU_REG_PMXEVTYPER:
        write_sysreg(value, pmxevtyper_el0);
        break;
      case ARMV8_PMU_REG_PMXEVCNTR:
        write_sysreg(value, pmxevcntr_el0);
        break;
      case ARMV8_PMU_REG_PMOVSCLR:
        write_sysreg(value, pmovsclr_el0);
        break;
      case ARMV8_PMU_REG_PMOVSSET:
        write_sysreg(value, pmovsset_el0);
        break;
      case ARMV8_PMU_REG_PMINTENSET:
        write_sysreg(value, pmintenset_el1);
        break;
      case ARMV8_PMU_REG_PMINTENCLR:
        write_sysreg(value, pmintenclr_el1);
        break;
      default:
        return -EINVAL;
    }

  ARM64_ISB();
  return 0;
}

static unsigned int native_current_cpu(void *context)
{
  (void)context;
  return (unsigned int)up_cpu_index();
}

static uintptr_t native_irq_save(void *context)
{
  (void)context;
  return (uintptr_t)up_irq_save();
}

static void native_irq_restore(void *context, uintptr_t flags)
{
  (void)context;
  up_irq_restore((irqstate_t)flags);
}

static const struct armv8_pmu_ops_s g_native_ops =
{
  .read = native_read,
  .write = native_write,
  .current_cpu = native_current_cpu,
  .irq_save = native_irq_save,
  .irq_restore = native_irq_restore
};

const struct armv8_pmu_ops_s *armv8_pmu_native_ops(void)
{
  return &g_native_ops;
}
