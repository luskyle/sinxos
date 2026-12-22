/****************************************************************************
 * drivers/perf/armv8_pmu.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __DRIVERS_PERF_ARMV8_PMU_H
#define __DRIVERS_PERF_ARMV8_PMU_H

#include "sinxos/stdbool.h"
#include "sinxos/stdint.h"

enum armv8_pmu_register_e
{
  ARMV8_PMU_REG_ID_AA64DFR0 = 0,
  ARMV8_PMU_REG_PMCR,
  ARMV8_PMU_REG_PMCEID0,
  ARMV8_PMU_REG_PMCEID1,
  ARMV8_PMU_REG_PMCCFILTR,
  ARMV8_PMU_REG_PMCNTENSET,
  ARMV8_PMU_REG_PMCCNTR,
  ARMV8_PMU_REG_PMCNTENCLR,
  ARMV8_PMU_REG_PMSELR,
  ARMV8_PMU_REG_PMXEVTYPER,
  ARMV8_PMU_REG_PMXEVCNTR,
  ARMV8_PMU_REG_PMOVSCLR,
  ARMV8_PMU_REG_PMOVSSET,
  ARMV8_PMU_REG_PMINTENSET,
  ARMV8_PMU_REG_PMINTENCLR
};

#define ARMV8_PMU_EVENT_SW_INCR      0x00u
#define ARMV8_PMU_EVENT_INSTRUCTIONS 0x08u
#define ARMV8_PMU_EVENT_CPU_CYCLES   0x11u
#define ARMV8_PMU_EVENT_MAX          0x3fu
#define ARMV8_PMU_MAX_COUNTERS       31u

enum armv8_pmu_state_e
{
  ARMV8_PMU_UNINITIALIZED = 0,
  ARMV8_PMU_READY,
  ARMV8_PMU_RUNNING,
  ARMV8_PMU_FAULT
};

struct armv8_pmu_ops_s
{
  int (*read)(void *context, enum armv8_pmu_register_e reg,
              uint64_t *value);
  int (*write)(void *context, enum armv8_pmu_register_e reg,
               uint64_t value);
  unsigned int (*current_cpu)(void *context);
  uintptr_t (*irq_save)(void *context);
  void (*irq_restore)(void *context, uintptr_t flags);
};

struct armv8_pmu_info_s
{
  uint8_t pmu_version;
  uint8_t counters;
  uint8_t implementer;
  uint8_t idcode;
  uint32_t cpu;
  uint32_t cpu_count;
  uint64_t pmcr;
  uint64_t pmceid0;
  uint64_t pmceid1;
};

struct armv8_pmu_event_s
{
  uint8_t counter;
  uint8_t event;
  uint64_t initial_value;
};

struct armv8_pmu_group_values_s
{
  uint64_t counts[ARMV8_PMU_MAX_COUNTERS];
  uint32_t overflow_mask;
  uint32_t pending_mask;
  uint64_t interrupts;
};

struct armv8_pmu_s
{
  const struct armv8_pmu_s *identity;
  const struct armv8_pmu_ops_s *ops;
  void *context;
  uint32_t cpu;
  uint32_t cpu_count;
  enum armv8_pmu_state_e state;
  struct armv8_pmu_info_s info;
  bool session_valid;
  uint64_t saved_pmcr;
  uint64_t saved_pmcntenset;
  uint64_t saved_pmccfiltr;
  uint64_t saved_pmccntr;
  uint64_t saved_pmselr;
  uint64_t saved_pmxevtyper;
  uint64_t saved_pmxevcntr;
  uint64_t saved_pmintenset;
  uint64_t group_saved_type[ARMV8_PMU_MAX_COUNTERS];
  uint64_t group_saved_count[ARMV8_PMU_MAX_COUNTERS];
  uint64_t group_reload_value[ARMV8_PMU_MAX_COUNTERS];
  uint32_t group_counter_mask;
  uint32_t group_interrupt_mask;
  uint32_t group_interrupt_armed;
  uint32_t group_interrupt_observed;
  uint32_t group_values_saved;
  uint32_t group_reload_mask;
  uint32_t group_reload_remaining;
  uint32_t saved_overflow_mask;
  uint64_t group_interrupt_count;
  uint8_t event_counter;
  bool event_session;
  bool event_values_saved;
  bool saved_overflow;
  bool group_session;
  bool group_dirty;
};

/* Each object is bound to one CPU and every operation after initialization
 * must execute on that CPU. This permits independent PMU register ownership
 * on every core without a shared state lock.
 */

int armv8_pmu_initialize(struct armv8_pmu_s *pmu,
                         const struct armv8_pmu_ops_s *ops,
                         void *context, uint32_t cpu, uint32_t cpu_count);
int armv8_pmu_probe(struct armv8_pmu_s *pmu,
                    struct armv8_pmu_info_s *info);
int armv8_pmu_cycle_start(struct armv8_pmu_s *pmu);
int armv8_pmu_cycle_read(struct armv8_pmu_s *pmu, uint64_t *cycles);
int armv8_pmu_cycle_stop(struct armv8_pmu_s *pmu, uint64_t *cycles);
int armv8_pmu_event_start(struct armv8_pmu_s *pmu,
                          const struct armv8_pmu_event_s *event);
int armv8_pmu_event_read(struct armv8_pmu_s *pmu, uint64_t *count,
                         bool *overflow);
int armv8_pmu_event_stop(struct armv8_pmu_s *pmu, uint64_t *count,
                         bool *overflow);
int armv8_pmu_group_start(struct armv8_pmu_s *pmu,
                          const struct armv8_pmu_event_s *events,
                          unsigned int event_count,
                          uint32_t interrupt_mask);
/* As group_start(), with reload_value[counter] written from interrupt context
 * for each hit slot in reload_mask. reload_limit bounds the total automatic
 * reloads; the rearmed source may deliver one final overflow after the last
 * allowed reload before it remains disarmed. reload_mask must be a subset of
 * interrupt_mask; a nonzero mask requires reload_limit and reload_value. */
int armv8_pmu_group_start_reload(struct armv8_pmu_s *pmu,
                                 const struct armv8_pmu_event_s *events,
                                 unsigned int event_count,
                                 uint32_t interrupt_mask,
                                 uint32_t reload_mask,
                                 unsigned int reload_limit,
                                 const uint64_t *reload_value);
int armv8_pmu_group_read(struct armv8_pmu_s *pmu,
                         struct armv8_pmu_group_values_s *values);
int armv8_pmu_group_interrupt(struct armv8_pmu_s *pmu,
                              uint32_t *overflow_mask);
int armv8_pmu_group_stop(struct armv8_pmu_s *pmu,
                         struct armv8_pmu_group_values_s *values);
int armv8_pmu_recover_close(struct armv8_pmu_s *pmu);

const struct armv8_pmu_ops_s *armv8_pmu_native_ops(void);

#endif /* __DRIVERS_PERF_ARMV8_PMU_H */
