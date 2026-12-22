/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pmu_irq.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __BSP_ARM64_RASPI4B_SRC_RASPI4B_PMU_IRQ_H
#define __BSP_ARM64_RASPI4B_SRC_RASPI4B_PMU_IRQ_H

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

#include "drivers/perf/armv8_pmu.h"

struct raspi4b_pmu_irq_s
{
  struct raspi4b_pmu_irq_s *identity;
  struct armv8_pmu_s *pmu;
  unsigned int cpu;
  unsigned int irq;
  volatile uint32_t overflow_mask;
  volatile unsigned int dispatches;
  volatile unsigned int handled;
  volatile unsigned int errors;
  volatile int last_error;
  bool ready;
  bool attached;
  bool routed;
  bool enabled;
  bool running;
  bool fault;
};

/* Attach one exclusive PMU SPI to its owning CPU. The line stays masked
 * until start arms the PMU group and enables the GIC input. CPU0 uses the
 * board default target; CPU1..3 are routed explicitly through GICv2 when
 * SMP is enabled. No PMU register is modified here. */
int raspi4b_pmu_irq_attach(struct raspi4b_pmu_irq_s *owner,
                           struct armv8_pmu_s *pmu, unsigned int irq);

/* Start an interrupt-enabled event group on the owner CPU, then enable its
 * exclusive GIC line. If the PMU entered FAULT, the line remains masked and
 * the owner retains that FAULT for recover_close. */
int raspi4b_pmu_irq_start(struct raspi4b_pmu_irq_s *owner,
                          const struct armv8_pmu_event_s *events,
                          unsigned int event_count,
                          uint32_t interrupt_mask);

/* As start(), with bounded automatic rearming of selected interrupt slots.
 * reload_limit counts accepted automatic reloads, not delivered IRQs. A
 * limit of one therefore reloads after the first hit and permits one final
 * overflow interrupt before the source remains disarmed. */
int raspi4b_pmu_irq_start_reload(
  struct raspi4b_pmu_irq_s *owner,
  const struct armv8_pmu_event_s *events, unsigned int event_count,
  uint32_t interrupt_mask, uint32_t reload_mask, unsigned int reload_limit,
  const uint64_t *reload_value);

/* Read counter state without changing the GIC line. An ISR-observed overflow
 * remains visible in overflow_mask after PMOVSCLR has acknowledged it. */
int raspi4b_pmu_irq_read(struct raspi4b_pmu_irq_s *owner,
                         struct armv8_pmu_group_values_s *values);

/* Mask the GIC line first, then stop and restore the PMU group. A failed
 * restore latches FAULT and retains the exclusive handler for recovery. */
int raspi4b_pmu_irq_stop(struct raspi4b_pmu_irq_s *owner,
                         struct armv8_pmu_group_values_s *values);

/* Healthy close requires a stopped owner without FAULT. The GIC line must
 * already be masked; detach removes the exact exclusive handler and restores
 * a non-default CPU route to CPU0. */
int raspi4b_pmu_irq_close(struct raspi4b_pmu_irq_s *owner);

/* After an owner or PMU FAULT, disable the line, recover/stop the core
 * session, detach the exact handler and clear the owner. Failure retains the
 * masked resource for another recovery attempt. */
int raspi4b_pmu_irq_recover_close(struct raspi4b_pmu_irq_s *owner);

#endif /* __BSP_ARM64_RASPI4B_SRC_RASPI4B_PMU_IRQ_H */
