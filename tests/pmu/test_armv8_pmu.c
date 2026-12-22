/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "drivers/perf/armv8_pmu.h"

struct fake_pmu_s
{
  uint64_t regs[8];
  unsigned int cpu;
  int fail_read;
  int fail_write;
  bool fail_once;
  unsigned int writes;
};

static int fake_read(void *context, enum armv8_pmu_register_e reg,
                     uint64_t *value)
{
  struct fake_pmu_s *fake = context;

  if (fake == NULL || value == NULL || reg > ARMV8_PMU_REG_PMCCNTR)
    {
      return -EINVAL;
    }
  if ((int)reg == fake->fail_read)
    {
      return -EIO;
    }
  *value = fake->regs[reg];
  return 0;
}

static int fake_write(void *context, enum armv8_pmu_register_e reg,
                      uint64_t value)
{
  struct fake_pmu_s *fake = context;

  if (fake == NULL ||
      (reg != ARMV8_PMU_REG_PMCR &&
       reg != ARMV8_PMU_REG_PMCCFILTR &&
       reg != ARMV8_PMU_REG_PMCNTENSET &&
       reg != ARMV8_PMU_REG_PMCCNTR &&
       reg != ARMV8_PMU_REG_PMCNTENCLR))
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

static const struct armv8_pmu_ops_s g_fake_ops =
{
  .read = fake_read,
  .write = fake_write,
  .current_cpu = fake_current_cpu
};

static void reset_fake(struct fake_pmu_s *fake)
{
  memset(fake, 0, sizeof(*fake));
  fake->regs[ARMV8_PMU_REG_ID_AA64DFR0] = 3u << 8;
  fake->regs[ARMV8_PMU_REG_PMCR] = UINT64_C(0x41003000);
  fake->regs[ARMV8_PMU_REG_PMCEID0] = UINT64_C(0x0000000000020001);
  fake->regs[ARMV8_PMU_REG_PMCEID1] = 0;
  fake->regs[ARMV8_PMU_REG_PMCCFILTR] = 1;
  fake->regs[ARMV8_PMU_REG_PMCNTENSET] = 3;
  fake->regs[ARMV8_PMU_REG_PMCCNTR] = UINT64_C(0x12345678);
  fake->fail_read = -1;
  fake->fail_write = -1;
}

static void assert_unchanged(const struct fake_pmu_s *fake,
                             const uint64_t saved[8])
{
  for (unsigned int i = 0;
       i <= (unsigned int)ARMV8_PMU_REG_PMCCNTR; i++)
    {
      assert(fake->regs[i] == saved[i]);
    }
}

int main(void)
{
  struct armv8_pmu_s pmu = { 0 };
  struct armv8_pmu_info_s info;
  struct fake_pmu_s fake;
  uint64_t saved[8];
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
         info.pmceid0 == UINT64_C(0x20001));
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
