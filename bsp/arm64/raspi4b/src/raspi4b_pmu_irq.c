/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pmu_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"

#include "raspi4b_pmu.h"
#include "raspi4b_pmu_irq.h"

static bool pmu_irq_valid(const struct raspi4b_pmu_irq_s *owner)
{
  return owner != NULL && owner->identity == owner && owner->pmu != NULL &&
         owner->pmu->identity == owner->pmu;
}

static bool pmu_irq_current(const struct raspi4b_pmu_irq_s *owner)
{
  return up_cpu_index() == (int)owner->cpu;
}

static void pmu_irq_fault(struct raspi4b_pmu_irq_s *owner, int error)
{
  if (owner->enabled)
    {
      up_disable_irq((int)owner->irq);
      owner->enabled = false;
    }

  owner->fault = true;
  owner->last_error = error;
  owner->errors++;
}

static int pmu_irq_handler(int irq, void *context, void *argument)
{
  struct raspi4b_pmu_irq_s *owner = argument;
  uint32_t overflow_mask = 0;
  int ret;

  (void)context;
  if (!pmu_irq_valid(owner) || !owner->ready || !owner->attached)
    {
      return -EINVAL;
    }

  owner->dispatches++;
  if (irq != (int)owner->irq || !owner->enabled || owner->fault ||
      !pmu_irq_current(owner))
    {
      ret = irq != (int)owner->irq ? -EINVAL :
            (owner->fault ? -EUCLEAN : -EIO);
      if (!owner->fault)
        {
          pmu_irq_fault(owner, ret);
        }
      return ret;
    }

  ret = armv8_pmu_group_interrupt(owner->pmu, &overflow_mask);
  if (ret < 0 || overflow_mask == 0)
    {
      pmu_irq_fault(owner, ret < 0 ? ret : -ENOENT);
      return ret < 0 ? ret : -ENOENT;
    }

  owner->overflow_mask |= overflow_mask;
  owner->handled++;
  return 0;
}

int raspi4b_pmu_irq_attach(struct raspi4b_pmu_irq_s *owner,
                           struct armv8_pmu_s *pmu, unsigned int irq)
{
  struct raspi4b_pmu_irq_s result;
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }

  if (owner == NULL || pmu == NULL || pmu->identity != pmu ||
      pmu->state != ARMV8_PMU_READY || irq <= 15u ||
      irq >= (unsigned int)NR_IRQS)
    {
      return -EINVAL;
    }

  if (owner->identity != NULL)
    {
      return -EBUSY;
    }

  if (pmu->cpu >= RASPI4B_PMU_CPUS ||
      irq != RASPI4B_PMU_INTERRUPT_BASE + pmu->cpu)
    {
      return -EINVAL;
    }

#ifndef CONFIG_SMP
  if (pmu->cpu != 0)
    {
      return -ENOTSUP;
    }
#endif

  if (up_cpu_index() != (int)pmu->cpu)
    {
      return -ECHILD;
    }

  memset(&result, 0, sizeof(result));
  result.identity = owner;
  result.pmu = pmu;
  result.cpu = pmu->cpu;
  result.irq = irq;
  result.ready = true;
  ret = irq_attach_exclusive((int)irq, pmu_irq_handler, owner);
  if (ret < 0)
    {
      return ret;
    }

  result.attached = true;
#ifdef CONFIG_SMP
  if (result.cpu != 0)
    {
      up_affinity_irq((int)irq, (cpu_set_t)(1u << result.cpu));
      result.routed = true;
    }
#endif

  *owner = result;
  return 0;
}

int raspi4b_pmu_irq_start_reload(
  struct raspi4b_pmu_irq_s *owner,
  const struct armv8_pmu_event_s *events, unsigned int event_count,
  uint32_t interrupt_mask, uint32_t reload_mask, unsigned int reload_limit,
  const uint64_t *reload_value)
{
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }

  if (!pmu_irq_valid(owner) || !owner->ready || !owner->attached)
    {
      return -ENODEV;
    }

  if (!pmu_irq_current(owner))
    {
      return -ECHILD;
    }

  if (owner->fault)
    {
      return -EUCLEAN;
    }

  if (owner->enabled || owner->running || interrupt_mask == 0)
    {
      return -EINVAL;
    }

  ret = armv8_pmu_group_start_reload(owner->pmu, events, event_count,
                                     interrupt_mask, reload_mask,
                                     reload_limit, reload_value);
  if (ret < 0)
    {
      if (owner->pmu->state == ARMV8_PMU_FAULT)
        {
          pmu_irq_fault(owner, ret);
        }
      return ret;
    }

  owner->enabled = true;
  owner->running = true;
  up_enable_irq((int)owner->irq);
  return 0;
}

int raspi4b_pmu_irq_start(struct raspi4b_pmu_irq_s *owner,
                          const struct armv8_pmu_event_s *events,
                          unsigned int event_count,
                          uint32_t interrupt_mask)
{
  return raspi4b_pmu_irq_start_reload(owner, events, event_count,
                                      interrupt_mask, 0, 0, NULL);
}

int raspi4b_pmu_irq_read(struct raspi4b_pmu_irq_s *owner,
                         struct armv8_pmu_group_values_s *values)
{
  struct armv8_pmu_group_values_s result;
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }

  if (!pmu_irq_valid(owner) || !owner->ready || !owner->attached ||
      values == NULL)
    {
      return -ENODEV;
    }

  if (!pmu_irq_current(owner))
    {
      return -ECHILD;
    }

  if (owner->fault)
    {
      return -EUCLEAN;
    }

  if (!owner->running)
    {
      return -EINVAL;
    }

  ret = armv8_pmu_group_read(owner->pmu, &result);
  if (ret < 0)
    {
      if (owner->pmu->state == ARMV8_PMU_FAULT)
        {
          pmu_irq_fault(owner, ret);
        }
      return ret;
    }

  result.overflow_mask |= owner->overflow_mask;
  *values = result;
  return 0;
}

int raspi4b_pmu_irq_stop(struct raspi4b_pmu_irq_s *owner,
                         struct armv8_pmu_group_values_s *values)
{
  struct armv8_pmu_group_values_s result;
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }

  if (!pmu_irq_valid(owner) || !owner->ready || !owner->attached ||
      values == NULL)
    {
      return -ENODEV;
    }

  if (!pmu_irq_current(owner))
    {
      return -ECHILD;
    }

  if (owner->fault)
    {
      return -EUCLEAN;
    }

  if (!owner->running)
    {
      return -EINVAL;
    }

  if (owner->enabled)
    {
      up_disable_irq((int)owner->irq);
      owner->enabled = false;
    }

  ret = armv8_pmu_group_stop(owner->pmu, &result);
  if (ret < 0)
    {
      if (owner->pmu->state == ARMV8_PMU_FAULT)
        {
          pmu_irq_fault(owner, ret);
        }
      return ret;
    }

  result.overflow_mask |= owner->overflow_mask;
  owner->running = false;
  *values = result;
  return 0;
}

static void pmu_irq_restore_route(struct raspi4b_pmu_irq_s *owner)
{
#ifdef CONFIG_SMP
  if (owner->routed)
    {
      up_affinity_irq((int)owner->irq, (cpu_set_t)1u);
      owner->routed = false;
    }
#else
  (void)owner;
#endif
}

int raspi4b_pmu_irq_close(struct raspi4b_pmu_irq_s *owner)
{
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }

  if (!pmu_irq_valid(owner) || !owner->ready || !owner->attached)
    {
      return -ENODEV;
    }

  if (!pmu_irq_current(owner))
    {
      return -ECHILD;
    }

  if (owner->fault)
    {
      return -EUCLEAN;
    }

  if (owner->enabled || owner->running)
    {
      return -EBUSY;
    }

  ret = irq_detach_exclusive((int)owner->irq, pmu_irq_handler, owner);
  if (ret < 0)
    {
      pmu_irq_fault(owner, ret);
      return ret;
    }

  pmu_irq_restore_route(owner);
  memset(owner, 0, sizeof(*owner));
  return 0;
}

int raspi4b_pmu_irq_recover_close(struct raspi4b_pmu_irq_s *owner)
{
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }

  if (!pmu_irq_valid(owner) || !owner->ready || !owner->fault)
    {
      return -EINVAL;
    }

  if (!pmu_irq_current(owner))
    {
      return -ECHILD;
    }

  if (owner->enabled)
    {
      up_disable_irq((int)owner->irq);
      owner->enabled = false;
    }

  if (owner->pmu->state == ARMV8_PMU_FAULT)
    {
      ret = armv8_pmu_recover_close(owner->pmu);
    }
  else if (owner->running)
    {
      struct armv8_pmu_group_values_s values;
      ret = armv8_pmu_group_stop(owner->pmu, &values);
    }
  else
    {
      ret = 0;
    }

  if (ret < 0)
    {
      pmu_irq_fault(owner, ret);
      return ret;
    }

  owner->running = false;
  if (owner->attached)
    {
      ret = irq_detach_exclusive((int)owner->irq, pmu_irq_handler, owner);
      if (ret < 0)
        {
          pmu_irq_fault(owner, ret);
          return ret;
        }
    }

  pmu_irq_restore_route(owner);
  memset(owner, 0, sizeof(*owner));
  return 0;
}
