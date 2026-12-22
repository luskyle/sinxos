/****************************************************************************
 * drivers/perf/armv8_pmu.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "armv8_pmu.h"

#define PMU_PMCR_E                (UINT64_C(1) << 0)
#define PMU_PMCR_N_SHIFT          11
#define PMU_PMCR_N_MASK           (UINT64_C(0x1f) << PMU_PMCR_N_SHIFT)
#define PMU_PMCR_IDCODE_SHIFT     16
#define PMU_PMCR_IDCODE_MASK      (UINT64_C(0xff) << PMU_PMCR_IDCODE_SHIFT)
#define PMU_PMCR_IMP_SHIFT        24
#define PMU_PMCR_IMP_MASK         (UINT64_C(0xff) << PMU_PMCR_IMP_SHIFT)
#define PMU_ID_AA64DFR0_PMU_SHIFT 8
#define PMU_ID_AA64DFR0_PMU_MASK  (UINT64_C(0xf) << PMU_ID_AA64DFR0_PMU_SHIFT)

#define PMU_PMCCFILTR_NSH         (UINT64_C(1) << 27)
#define PMU_PMCNTENSET_C          (UINT64_C(1) << 31)
#define PMU_PMCNTENCLR_C          (UINT64_C(1) << 31)

static bool pmu_valid(const struct armv8_pmu_s *pmu)
{
  return pmu != NULL && pmu->identity == pmu && pmu->ops != NULL &&
         pmu->ops->read != NULL && pmu->ops->write != NULL &&
         pmu->ops->current_cpu != NULL && pmu->ops->irq_save != NULL &&
         pmu->ops->irq_restore != NULL && pmu->cpu < pmu->cpu_count;
}

static int pmu_owner_check(const struct armv8_pmu_s *pmu)
{
  return pmu->ops->current_cpu(pmu->context) == pmu->cpu ? 0 : -ECHILD;
}

static bool pmu_event_supported(const struct armv8_pmu_s *pmu, uint8_t event)
{
  if (event < 32u)
    {
      return (pmu->info.pmceid0 & (UINT64_C(1) << event)) != 0;
    }

  if (event <= ARMV8_PMU_EVENT_MAX)
    {
      return (pmu->info.pmceid1 &
              (UINT64_C(1) << (event - 32u))) != 0;
    }

  return false;
}

static int pmu_cycle_save(struct armv8_pmu_s *pmu)
{
  uint64_t pmcr;
  uint64_t pmcntenset;
  uint64_t pmccfiltr;
  uint64_t pmccntr;
  int ret;

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCR, &pmcr);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCNTENSET,
                       &pmcntenset);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCCFILTR, &pmccfiltr);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCCNTR, &pmccntr);
  if (ret < 0)
    {
      return ret;
    }

  pmu->saved_pmcr = pmcr;
  pmu->saved_pmcntenset = pmcntenset;
  pmu->saved_pmccfiltr = pmccfiltr;
  pmu->saved_pmccntr = pmccntr;
  return 0;
}

static int pmu_cycle_restore(struct armv8_pmu_s *pmu)
{
  int ret;

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCNTENCLR,
                        PMU_PMCNTENCLR_C);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCCFILTR,
                        pmu->saved_pmccfiltr);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCCNTR,
                        pmu->saved_pmccntr);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCR,
                        pmu->saved_pmcr);
  if (ret < 0)
    {
      return ret;
    }

  if ((pmu->saved_pmcntenset & PMU_PMCNTENSET_C) != 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCNTENSET,
                            PMU_PMCNTENSET_C);
    }

  return ret;
}

static int pmu_event_restore(struct armv8_pmu_s *pmu)
{
  uint64_t mask;
  int ret;

  if (!pmu->event_values_saved)
    {
      return pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                             pmu->saved_pmselr);
    }

  mask = UINT64_C(1) << pmu->event_counter;
  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCNTENCLR, mask);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                        pmu->event_counter);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMXEVTYPER,
                        pmu->saved_pmxevtyper);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMXEVCNTR,
                        pmu->saved_pmxevcntr);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCR,
                        pmu->saved_pmcr);
  if (ret < 0)
    {
      return ret;
    }

  if (pmu->saved_overflow)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMOVSSET, mask);
    }
  else
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMOVSCLR, mask);
    }

  if (ret < 0)
    {
      return ret;
    }

  if ((pmu->saved_pmcntenset & mask) != 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCNTENSET, mask);
      if (ret < 0)
        {
          return ret;
        }
    }

  return pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                         pmu->saved_pmselr);
}

static int pmu_group_restore(struct armv8_pmu_s *pmu)
{
  uint64_t mask;
  uint64_t interrupt_mask;
  uint64_t overflow_mask;
  int ret;

  if (!pmu->group_dirty)
    {
      return pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                             pmu->saved_pmselr);
    }

  mask = pmu->group_counter_mask;
  interrupt_mask = pmu->group_interrupt_mask;
  if (interrupt_mask != 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMINTENCLR,
                            interrupt_mask);
      if (ret < 0)
        {
          return ret;
        }
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCNTENCLR, mask);
  if (ret < 0)
    {
      return ret;
    }

  for (unsigned int counter = 0; counter < pmu->info.counters; counter++)
    {
      uint64_t bit = UINT64_C(1) << counter;

      if ((pmu->group_values_saved & bit) == 0)
        {
          continue;
        }

      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                            counter);
      if (ret == 0)
        {
          ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMXEVTYPER,
                                pmu->group_saved_type[counter]);
        }
      if (ret == 0)
        {
          ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMXEVCNTR,
                                pmu->group_saved_count[counter]);
        }
      if (ret < 0)
        {
          return ret;
        }
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCR,
                        pmu->saved_pmcr);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMOVSCLR, mask);
  if (ret < 0)
    {
      return ret;
    }

  overflow_mask = pmu->saved_overflow_mask & mask;
  if (overflow_mask != 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMOVSSET,
                            overflow_mask);
      if (ret < 0)
        {
          return ret;
        }
    }

  mask = pmu->saved_pmcntenset & pmu->group_counter_mask;
  if (mask != 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCNTENSET, mask);
      if (ret < 0)
        {
          return ret;
        }
    }

  mask = pmu->saved_pmintenset & pmu->group_interrupt_mask;
  if (mask != 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMINTENSET, mask);
      if (ret < 0)
        {
          return ret;
        }
    }

  return pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                         pmu->saved_pmselr);
}

static int pmu_restore(struct armv8_pmu_s *pmu)
{
  if (pmu->group_session)
    {
      return pmu_group_restore(pmu);
    }

  return pmu->event_session ? pmu_event_restore(pmu) :
                              pmu_cycle_restore(pmu);
}

int armv8_pmu_initialize(struct armv8_pmu_s *pmu,
                         const struct armv8_pmu_ops_s *ops,
                         void *context, uint32_t cpu, uint32_t cpu_count)
{
  if (pmu == NULL || pmu->identity != NULL || ops == NULL ||
      ops->read == NULL || ops->write == NULL ||
      ops->current_cpu == NULL || cpu_count == 0 || cpu >= cpu_count)
    {
      return -EINVAL;
    }

  memset(pmu, 0, sizeof(*pmu));
  pmu->identity = pmu;
  pmu->ops = ops;
  pmu->context = context;
  pmu->cpu = cpu;
  pmu->cpu_count = cpu_count;
  pmu->state = ARMV8_PMU_UNINITIALIZED;
  return 0;
}

int armv8_pmu_probe(struct armv8_pmu_s *pmu,
                    struct armv8_pmu_info_s *info)
{
  struct armv8_pmu_info_s result;
  uint64_t id;
  uint64_t pmcr;
  uint64_t pmceid0;
  uint64_t pmceid1;
  uint32_t count_field;
  unsigned int version;
  int ret;

  if (!pmu_valid(pmu) || info == NULL || pmu->state != ARMV8_PMU_UNINITIALIZED)
    {
      return -EINVAL;
    }

  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_ID_AA64DFR0, &id);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCR, &pmcr);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCEID0, &pmceid0);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCEID1, &pmceid1);
  if (ret < 0)
    {
      return ret;
    }

  version = (unsigned int)((id & PMU_ID_AA64DFR0_PMU_MASK) >>
                           PMU_ID_AA64DFR0_PMU_SHIFT);
  count_field = (uint32_t)((pmcr & PMU_PMCR_N_MASK) >> PMU_PMCR_N_SHIFT);
  if (version < 1 || version > 3)
    {
      return version == 0 ? -ENODEV : -ENOTSUP;
    }

  if (count_field >= 31)
    {
      return -EINVAL;
    }

  memset(&result, 0, sizeof(result));
  result.pmu_version = (uint8_t)version;
  result.counters = (uint8_t)(count_field + 1u);
  result.implementer = (uint8_t)((pmcr & PMU_PMCR_IMP_MASK) >>
                                PMU_PMCR_IMP_SHIFT);
  result.idcode = (uint8_t)((pmcr & PMU_PMCR_IDCODE_MASK) >>
                           PMU_PMCR_IDCODE_SHIFT);
  result.cpu = pmu->cpu;
  result.cpu_count = pmu->cpu_count;
  result.pmcr = pmcr;
  result.pmceid0 = pmceid0;
  result.pmceid1 = pmceid1;
  pmu->info = result;
  *info = result;
  pmu->state = ARMV8_PMU_READY;
  return 0;
}

int armv8_pmu_cycle_start(struct armv8_pmu_s *pmu)
{
  int saved_ret;
  int ret;

  if (!pmu_valid(pmu) || pmu->state != ARMV8_PMU_READY)
    {
      return -EINVAL;
    }

  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu_cycle_save(pmu);
  if (ret < 0)
    {
      return ret;
    }

  pmu->session_valid = true;
  pmu->event_session = false;
  pmu->event_values_saved = false;
  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCNTENCLR,
                        PMU_PMCNTENCLR_C);
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCCFILTR,
                            PMU_PMCCFILTR_NSH);
    }
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCCNTR, 0);
    }
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCR,
                            pmu->saved_pmcr | PMU_PMCR_E);
    }
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCNTENSET,
                            PMU_PMCNTENSET_C);
    }

  if (ret < 0)
    {
      saved_ret = pmu_restore(pmu);
      if (saved_ret < 0)
        {
          pmu->state = ARMV8_PMU_FAULT;
        }
      else
        {
          pmu->session_valid = false;
        }
      return ret;
    }

  pmu->state = ARMV8_PMU_RUNNING;
  return 0;
}

int armv8_pmu_cycle_read(struct armv8_pmu_s *pmu, uint64_t *cycles)
{
  uint64_t value;
  int ret;

  if (!pmu_valid(pmu) || cycles == NULL || pmu->state != ARMV8_PMU_RUNNING ||
      pmu->event_session || pmu->group_session)
    {
      return -EINVAL;
    }

  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCCNTR, &value);
  if (ret < 0)
    {
      return ret;
    }

  *cycles = value;
  return 0;
}

int armv8_pmu_cycle_stop(struct armv8_pmu_s *pmu, uint64_t *cycles)
{
  uint64_t value;
  int ret;

  if (!pmu_valid(pmu) || cycles == NULL || pmu->state != ARMV8_PMU_RUNNING ||
      pmu->event_session || pmu->group_session)
    {
      return -EINVAL;
    }

  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCCNTR, &value);
  if (ret < 0)
    {
      pmu->state = ARMV8_PMU_FAULT;
      return ret;
    }

  ret = pmu_restore(pmu);
  if (ret < 0)
    {
      pmu->state = ARMV8_PMU_FAULT;
      return ret;
    }

  pmu->session_valid = false;
  pmu->event_session = false;
  pmu->event_values_saved = false;
  pmu->state = ARMV8_PMU_READY;
  *cycles = value;
  return 0;
}

int armv8_pmu_event_start(struct armv8_pmu_s *pmu,
                          const struct armv8_pmu_event_s *event)
{
  uint64_t pmcr;
  uint64_t pmcntenset;
  uint64_t pmselr;
  uint64_t overflow;
  uint64_t type;
  uint64_t count;
  uint64_t mask;
  int saved_ret;
  int ret;

  if (!pmu_valid(pmu) || event == NULL ||
      pmu->state != ARMV8_PMU_READY)
    {
      return -EINVAL;
    }

  if (event->counter >= pmu->info.counters ||
      event->event > ARMV8_PMU_EVENT_MAX)
    {
      return -EINVAL;
    }

  if (!pmu_event_supported(pmu, event->event))
    {
      return -ENOTSUP;
    }

  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCR, &pmcr);
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCNTENSET,
                           &pmcntenset);
    }
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMSELR, &pmselr);
    }
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMOVSCLR, &overflow);
    }
  if (ret < 0)
    {
      return ret;
    }

  mask = UINT64_C(1) << event->counter;
  pmu->saved_pmcr = pmcr;
  pmu->saved_pmcntenset = pmcntenset;
  pmu->saved_pmselr = pmselr;
  pmu->saved_overflow = (overflow & mask) != 0;
  pmu->event_counter = event->counter;
  pmu->event_session = true;
  pmu->event_values_saved = false;
  pmu->session_valid = true;

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                        event->counter);
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMXEVTYPER, &type);
    }
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMXEVCNTR, &count);
    }
  if (ret == 0)
    {
      pmu->saved_pmxevtyper = type;
      pmu->saved_pmxevcntr = count;
      pmu->event_values_saved = true;

      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCNTENCLR, mask);
    }
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMOVSCLR, mask);
    }
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMXEVTYPER,
                            event->event);
    }
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMXEVCNTR,
                            event->initial_value);
    }
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCR,
                            pmu->saved_pmcr | PMU_PMCR_E);
    }
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCNTENSET, mask);
    }

  if (ret < 0)
    {
      saved_ret = pmu_restore(pmu);
      if (saved_ret < 0)
        {
          pmu->state = ARMV8_PMU_FAULT;
        }
      else
        {
          pmu->event_session = false;
          pmu->event_values_saved = false;
          pmu->session_valid = false;
        }
      return ret;
    }

  pmu->state = ARMV8_PMU_RUNNING;
  return 0;
}

int armv8_pmu_event_read(struct armv8_pmu_s *pmu, uint64_t *count,
                         bool *overflow)
{
  uint64_t value;
  uint64_t status;
  int ret;

  if (!pmu_valid(pmu) || count == NULL || overflow == NULL ||
      pmu->state != ARMV8_PMU_RUNNING || !pmu->event_session)
    {
      return -EINVAL;
    }

  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                        pmu->event_counter);
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMXEVCNTR, &value);
    }
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMOVSCLR, &status);
    }
  if (ret < 0)
    {
      pmu->state = ARMV8_PMU_FAULT;
      return ret;
    }

  *count = value;
  *overflow = (status & (UINT64_C(1) << pmu->event_counter)) != 0;
  return 0;
}

int armv8_pmu_event_stop(struct armv8_pmu_s *pmu, uint64_t *count,
                         bool *overflow)
{
  uint64_t value;
  uint64_t status;
  bool overflow_value;
  int ret;

  if (!pmu_valid(pmu) || count == NULL || overflow == NULL ||
      pmu->state != ARMV8_PMU_RUNNING || !pmu->event_session)
    {
      return -EINVAL;
    }

  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                        pmu->event_counter);
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMXEVCNTR, &value);
    }
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMOVSCLR, &status);
    }
  if (ret < 0)
    {
      pmu->state = ARMV8_PMU_FAULT;
      return ret;
    }

  overflow_value = (status & (UINT64_C(1) << pmu->event_counter)) != 0;
  ret = pmu_restore(pmu);
  if (ret < 0)
    {
      pmu->state = ARMV8_PMU_FAULT;
      return ret;
    }

  pmu->session_valid = false;
  pmu->event_session = false;
  pmu->event_values_saved = false;
  pmu->state = ARMV8_PMU_READY;
  *count = value;
  *overflow = overflow_value;
  return 0;
}

static int pmu_group_sample(struct armv8_pmu_s *pmu,
                            struct armv8_pmu_group_values_s *values)
{
  uint64_t status;
  uint64_t count;
  int ret;

  memset(values, 0, sizeof(*values));
  for (unsigned int counter = 0; counter < pmu->info.counters; counter++)
    {
      if ((pmu->group_counter_mask & (UINT64_C(1) << counter)) == 0)
        {
          continue;
        }

      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                            counter);
      if (ret == 0)
        {
          ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMXEVCNTR,
                               &count);
        }
      if (ret < 0)
        {
          return ret;
        }

      values->counts[counter] = count;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMOVSCLR, &status);
  if (ret < 0)
    {
      return ret;
    }

  values->pending_mask =
    (uint32_t)(status & pmu->group_counter_mask);
  values->overflow_mask = values->pending_mask |
    ((uint32_t)pmu->group_interrupt_observed & pmu->group_counter_mask);
  values->interrupts = pmu->group_interrupt_count;
  return 0;
}

static void pmu_group_clear(struct armv8_pmu_s *pmu)
{
  pmu->group_counter_mask = 0;
  pmu->group_interrupt_mask = 0;
  pmu->group_interrupt_armed = 0;
  pmu->group_interrupt_observed = 0;
  pmu->group_values_saved = 0;
  pmu->group_reload_mask = 0;
  pmu->group_reload_remaining = 0;
  pmu->group_interrupt_count = 0;
  pmu->saved_overflow_mask = 0;
  pmu->group_session = false;
  pmu->group_dirty = false;
}

int armv8_pmu_group_start_reload(struct armv8_pmu_s *pmu,
                                 const struct armv8_pmu_event_s *events,
                                 unsigned int event_count,
                                 uint32_t interrupt_mask,
                                 uint32_t reload_mask,
                                 unsigned int reload_limit,
                                 const uint64_t *reload_value)
{
  uint64_t pmcr;
  uint64_t pmcntenset;
  uint64_t pmintenset;
  uint64_t pmselr;
  uint64_t overflow;
  uint64_t type;
  uint64_t count;
  uint64_t allowed_mask;
  uint64_t counter_mask = 0;
  uintptr_t flags;
  int saved_ret;
  int ret;

  if (!pmu_valid(pmu) || events == NULL || event_count == 0 ||
      event_count > ARMV8_PMU_MAX_COUNTERS ||
      event_count > pmu->info.counters)
    {
      return -EINVAL;
    }

  if ((reload_mask & ~interrupt_mask) != 0 ||
      (reload_mask != 0 &&
       (reload_limit == 0 || reload_value == NULL)))
    {
      return -EINVAL;
    }

  flags = pmu->ops->irq_save(pmu->context);
  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      goto out;
    }

  if (pmu->state != ARMV8_PMU_READY)
    {
      ret = -EINVAL;
      goto out;
    }

  allowed_mask = (UINT64_C(1) << pmu->info.counters) - 1u;
  if ((interrupt_mask & ~allowed_mask) != 0)
    {
      ret = -EINVAL;
      goto out;
    }

  for (unsigned int i = 0; i < event_count; i++)
    {
      uint64_t bit;

      if (events[i].counter >= pmu->info.counters ||
          events[i].event > ARMV8_PMU_EVENT_MAX)
        {
          ret = -EINVAL;
          goto out;
        }

      bit = UINT64_C(1) << events[i].counter;
      if ((counter_mask & bit) != 0)
        {
          ret = -EINVAL;
          goto out;
        }

      if (!pmu_event_supported(pmu, events[i].event))
        {
          ret = -ENOTSUP;
          goto out;
        }

      counter_mask |= bit;
    }

  if ((interrupt_mask & ~counter_mask) != 0)
    {
      ret = -EINVAL;
      goto out;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCR, &pmcr);
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMCNTENSET,
                           &pmcntenset);
    }
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMINTENSET,
                           &pmintenset);
    }
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMSELR, &pmselr);
    }
  if (ret == 0)
    {
      ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMOVSCLR, &overflow);
    }
  if (ret < 0)
    {
      goto out;
    }

  pmu->saved_pmcr = pmcr;
  pmu->saved_pmcntenset = pmcntenset;
  pmu->saved_pmintenset = pmintenset;
  pmu->saved_pmselr = pmselr;
  pmu->saved_overflow_mask = (uint32_t)(overflow & counter_mask);
  pmu->group_counter_mask = (uint32_t)counter_mask;
  pmu->group_interrupt_mask = interrupt_mask;
  pmu->group_interrupt_armed = interrupt_mask;
  pmu->group_interrupt_observed = 0;
  pmu->group_reload_mask = reload_mask;
  pmu->group_reload_remaining = reload_mask != 0 ? reload_limit : 0;
  pmu->group_interrupt_count = 0;
  pmu->group_values_saved = 0;
  pmu->group_session = true;
  pmu->group_dirty = false;
  pmu->event_session = false;
  pmu->event_values_saved = false;
  pmu->session_valid = true;

  for (unsigned int counter = 0; counter < pmu->info.counters; counter++)
    {
      if ((reload_mask & (1u << counter)) != 0)
        {
          pmu->group_reload_value[counter] = reload_value[counter];
        }
    }

  for (unsigned int counter = 0; counter < pmu->info.counters; counter++)
    {
      uint32_t bit = 1u << counter;

      if ((pmu->group_counter_mask & bit) == 0)
        {
          continue;
        }

      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                            counter);
      if (ret == 0)
        {
          ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMXEVTYPER, &type);
        }
      if (ret == 0)
        {
          ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMXEVCNTR,
                               &count);
        }
      if (ret < 0)
        {
          goto rollback;
        }

      pmu->group_saved_type[counter] = type;
      pmu->group_saved_count[counter] = count;
      pmu->group_values_saved |= bit;
    }

  pmu->group_dirty = true;
  if (interrupt_mask != 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMINTENCLR,
                            interrupt_mask);
    }
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCNTENCLR,
                            counter_mask);
    }
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMOVSCLR,
                            counter_mask);
    }

  for (unsigned int i = 0; ret == 0 && i < event_count; i++)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                            events[i].counter);
      if (ret == 0)
        {
          ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMXEVTYPER,
                                events[i].event);
        }
      if (ret == 0)
        {
          ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMXEVCNTR,
                                events[i].initial_value);
        }
    }

  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCR,
                            pmu->saved_pmcr | PMU_PMCR_E);
    }
  if (ret == 0 && interrupt_mask != 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMINTENSET,
                            interrupt_mask);
    }
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMCNTENSET,
                            counter_mask);
    }
  if (ret < 0)
    {
      goto rollback;
    }

  pmu->state = ARMV8_PMU_RUNNING;
  ret = 0;
  goto out;

rollback:
  saved_ret = pmu_restore(pmu);
  if (saved_ret < 0)
    {
      pmu->state = ARMV8_PMU_FAULT;
    }
  else
    {
      pmu_group_clear(pmu);
      pmu->session_valid = false;
    }

out:
  pmu->ops->irq_restore(pmu->context, flags);
  return ret;
}

int armv8_pmu_group_start(struct armv8_pmu_s *pmu,
                          const struct armv8_pmu_event_s *events,
                          unsigned int event_count,
                          uint32_t interrupt_mask)
{
  return armv8_pmu_group_start_reload(pmu, events, event_count,
                                      interrupt_mask, 0, 0, NULL);
}

int armv8_pmu_group_read(struct armv8_pmu_s *pmu,
                         struct armv8_pmu_group_values_s *values)
{
  struct armv8_pmu_group_values_s result;
  uintptr_t flags;
  int ret;

  if (!pmu_valid(pmu) || values == NULL)
    {
      return -EINVAL;
    }

  flags = pmu->ops->irq_save(pmu->context);
  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      goto out;
    }

  if (pmu->state != ARMV8_PMU_RUNNING || !pmu->group_session)
    {
      ret = -EINVAL;
      goto out;
    }

  ret = pmu_group_sample(pmu, &result);
  if (ret < 0)
    {
      pmu->state = ARMV8_PMU_FAULT;
      goto out;
    }

  *values = result;
  ret = 0;

out:
  pmu->ops->irq_restore(pmu->context, flags);
  return ret;
}

int armv8_pmu_group_interrupt(struct armv8_pmu_s *pmu,
                              uint32_t *overflow_mask)
{
  uint64_t status;
  uint32_t hit;
  uint32_t reload;
  uint32_t next_armed = 0;
  uintptr_t flags;
  bool reloaded = false;
  int ret;

  if (!pmu_valid(pmu) || overflow_mask == NULL)
    {
      return -EINVAL;
    }

  flags = pmu->ops->irq_save(pmu->context);
  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      goto out;
    }

  if (pmu->state != ARMV8_PMU_RUNNING || !pmu->group_session ||
      pmu->group_interrupt_mask == 0)
    {
      ret = -EINVAL;
      goto out;
    }

  if (pmu->group_interrupt_armed == 0)
    {
      *overflow_mask = 0;
      ret = 0;
      goto out;
    }

  ret = pmu->ops->read(pmu->context, ARMV8_PMU_REG_PMOVSCLR, &status);
  if (ret < 0)
    {
      pmu->state = ARMV8_PMU_FAULT;
      goto out;
    }

  hit = (uint32_t)status & pmu->group_interrupt_armed;
  if (hit == 0)
    {
      *overflow_mask = 0;
      ret = 0;
      goto out;
    }

  ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMINTENCLR,
                        pmu->group_interrupt_armed);
  if (ret == 0)
    {
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMOVSCLR, hit);
    }
  if (ret < 0)
    {
      pmu->state = ARMV8_PMU_FAULT;
      goto out;
    }

  reload = hit & pmu->group_reload_mask;
  if (reload != 0 && pmu->group_reload_remaining != 0)
    {
      for (unsigned int counter = 0; counter < pmu->info.counters;
           counter++)
        {
          if ((reload & (1u << counter)) == 0)
            {
              continue;
            }

          ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMSELR,
                                counter);
          if (ret == 0)
            {
              ret = pmu->ops->write(pmu->context,
                                    ARMV8_PMU_REG_PMXEVCNTR,
                                    pmu->group_reload_value[counter]);
            }
          if (ret < 0)
            {
              pmu->state = ARMV8_PMU_FAULT;
              goto out;
            }
        }

      pmu->group_reload_remaining--;
      reloaded = true;
    }

  if (pmu->group_reload_mask != 0 &&
      (pmu->group_reload_remaining != 0 || reloaded))
    {
      next_armed = pmu->group_reload_mask;
      ret = pmu->ops->write(pmu->context, ARMV8_PMU_REG_PMINTENSET,
                            next_armed);
      if (ret < 0)
        {
          pmu->state = ARMV8_PMU_FAULT;
          goto out;
        }
    }

  pmu->group_interrupt_armed = next_armed;
  pmu->group_interrupt_observed |= hit;
  pmu->group_interrupt_count++;
  *overflow_mask = hit;
  ret = 0;

out:
  pmu->ops->irq_restore(pmu->context, flags);
  return ret;
}

int armv8_pmu_group_stop(struct armv8_pmu_s *pmu,
                         struct armv8_pmu_group_values_s *values)
{
  struct armv8_pmu_group_values_s result;
  uintptr_t flags;
  int ret;

  if (!pmu_valid(pmu) || values == NULL)
    {
      return -EINVAL;
    }

  flags = pmu->ops->irq_save(pmu->context);
  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      goto out;
    }

  if (pmu->state != ARMV8_PMU_RUNNING || !pmu->group_session)
    {
      ret = -EINVAL;
      goto out;
    }

  ret = pmu_group_sample(pmu, &result);
  if (ret < 0)
    {
      pmu->state = ARMV8_PMU_FAULT;
      goto out;
    }

  ret = pmu_restore(pmu);
  if (ret < 0)
    {
      pmu->state = ARMV8_PMU_FAULT;
      goto out;
    }

  pmu_group_clear(pmu);
  pmu->session_valid = false;
  pmu->state = ARMV8_PMU_READY;
  *values = result;
  ret = 0;

out:
  pmu->ops->irq_restore(pmu->context, flags);
  return ret;
}

int armv8_pmu_recover_close(struct armv8_pmu_s *pmu)
{
  uintptr_t flags;
  int ret;

  if (!pmu_valid(pmu) || pmu->state != ARMV8_PMU_FAULT ||
      !pmu->session_valid)
    {
      return -EINVAL;
    }

  flags = pmu->ops->irq_save(pmu->context);
  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      goto out;
    }

  ret = pmu_restore(pmu);
  if (ret < 0)
    {
      goto out;
    }

  pmu->session_valid = false;
  pmu->event_session = false;
  pmu->event_values_saved = false;
  pmu_group_clear(pmu);
  pmu->state = ARMV8_PMU_READY;

out:
  pmu->ops->irq_restore(pmu->context, flags);
  return ret;
}
