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
         pmu->ops->current_cpu != NULL && pmu->cpu < pmu->cpu_count;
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

static int pmu_restore(struct armv8_pmu_s *pmu)
{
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
      pmu->event_session)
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
      pmu->event_session)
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

int armv8_pmu_recover_close(struct armv8_pmu_s *pmu)
{
  int ret;

  if (!pmu_valid(pmu) || pmu->state != ARMV8_PMU_FAULT ||
      !pmu->session_valid)
    {
      return -EINVAL;
    }

  ret = pmu_owner_check(pmu);
  if (ret < 0)
    {
      return ret;
    }

  ret = pmu_restore(pmu);
  if (ret < 0)
    {
      return ret;
    }

  pmu->session_valid = false;
  pmu->event_session = false;
  pmu->event_values_saved = false;
  pmu->state = ARMV8_PMU_READY;
  return 0;
}
