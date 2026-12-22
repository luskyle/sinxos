/****************************************************************************
 * arch/arm64/src/qemu/qemu_boot.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.  The
 * ASF licenses this file to you under the Apache License, Version 2.0 (the
 * "License"); you may not use this file except in compliance with the
 * License.  You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.  See the
 * License for the specific language governing permissions and limitations
 * under the License.
 *
 ****************************************************************************/

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/stdint.h"
#include "sinxos/assert.h"
#include "sinxos/debug.h"
#include "sinxos/errno.h"
#include "sinxos/arch/arm64/barriers.h"

#include "sinxos/libs/cache.h"
#include "sinxos/libs/syslog/syslog_rpmsg.h"
#ifdef CONFIG_LEGACY_PAGING
#  include <sinxos/page.h>
#endif

#include <arch/chip/chip.h>

#ifdef CONFIG_SMP
#include "arm64_smp.h"
#endif

#include "arm64_arch.h"
#include "arm64_internal.h"
#include "arm64_mmu.h"
#include "qemu_boot.h"
#include "qemu_raspi4b_smp.h"
#include "qemu_serial.h"

#if defined(CONFIG_ARCH_CHIP_QEMU_RASPI4B) && defined(CONFIG_DEVICE_TREE) && \
    defined(CONFIG_LIBC_FDT) && defined(CONFIG_BUILD_FLAT)
#  include "sinxos/libs/fdt.h"
#  include "qemu_raspi4b_memory.h"

extern bool g_raspi4b_qemu_dtb_fallback;
#endif

/****************************************************************************
 * Private Data
 ****************************************************************************/

static const struct arm_mmu_region g_mmu_regions[] =
{
  MMU_REGION_FLAT_ENTRY("DEVICE_REGION",
                        CONFIG_DEVICEIO_BASEADDR, CONFIG_DEVICEIO_SIZE,
                        MT_DEVICE_NGNRNE | MT_RW | MT_SECURE),

#if defined(CONFIG_ARCH_CHIP_QEMU_RASPI4B) && \
    defined(CONFIG_RASPI4B_GENET_PHY_SELFTEST)
  MMU_REGION_FLAT_ENTRY("GENET_REGION",
                        RASPI4B_GENET_MMIO_BASE, RASPI4B_GENET_MMIO_SIZE,
                        MT_DEVICE_NGNRNE | MT_RW | MT_SECURE),
#endif

#if defined(CONFIG_ARCH_CHIP_QEMU_RASPI4B) && \
    defined(CONFIG_RASPI4B_THERMAL)
  MMU_REGION_FLAT_ENTRY("AVS_REGION",
                        RASPI4B_AVS_MMIO_BASE, RASPI4B_AVS_MMIO_SIZE,
                        MT_DEVICE_NGNRNE | MT_RW | MT_SECURE),
#endif

#if defined(CONFIG_ARCH_CHIP_QEMU_RASPI4B) && \
    defined(CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST)
  MMU_REGION_FLAT_ENTRY("PCIE_REGION",
                        RASPI4B_PCIE_MMIO_BASE, RASPI4B_PCIE_MMIO_SIZE,
                        MT_DEVICE_NGNRNE | MT_RW | MT_SECURE),
  MMU_REGION_FLAT_ENTRY("PCIE_CPU_WINDOW",
                        RASPI4B_PCIE_CPU_WINDOW_BASE,
                        RASPI4B_PCIE_CPU_WINDOW_SIZE,
                        MT_DEVICE_NGNRNE | MT_RW | MT_SECURE),
#endif

  MMU_REGION_FLAT_ENTRY("DRAM0_S0",
                        CONFIG_RAMBANK1_ADDR, CONFIG_RAMBANK1_SIZE,
                        MT_NORMAL | MT_RW | MT_SECURE),

#ifndef CONFIG_ARCH_CHIP_QEMU_RASPI4B
  MMU_REGION_FLAT_ENTRY("PCI_CFG",
                        CONFIG_PCI_CFG_BASEADDR, CONFIG_PCI_CFG_SIZE,
                        MT_NORMAL | MT_RW | MT_SECURE),

  MMU_REGION_FLAT_ENTRY("PCI_MEM",
                        CONFIG_PCI_MEM_BASEADDR, CONFIG_PCI_MEM_SIZE,
                        MT_NORMAL | MT_RW | MT_SECURE),

  MMU_REGION_FLAT_ENTRY("PCI_IO",
                        CONFIG_PCI_IO_BASEADDR, CONFIG_PCI_IO_SIZE,
                        MT_NORMAL | MT_RW | MT_SECURE),
#endif
};

const struct arm_mmu_config g_mmu_config =
{
  .num_regions = nitems(g_mmu_regions),
  .mmu_regions = g_mmu_regions,
};

#ifdef CONFIG_SYSLOG_RPMSG
static char g_syslog_rpmsg_buf[4096];
#endif

/****************************************************************************
 * Public Functions
 ****************************************************************************/

#ifdef CONFIG_SMP

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/****************************************************************************
 * Name: arm64_get_mpid
 *
 * Description:
 *   The function from cpu index to get cpu mpid which is reading
 * from mpidr_el1 register. Different ARM64 Core will use different
 * Affn define, the mpidr_el1 value is not CPU number, So we need
 * to change CPU number to mpid and vice versa
 *
 ****************************************************************************/

uint64_t arm64_get_mpid(int cpu)
{
  return CORE_TO_MPID(cpu, 0);
}

/****************************************************************************
 * Name: arm64_get_cpuid
 *
 * Description:
 *   The function from mpid to get cpu id
 *
 ****************************************************************************/

int arm64_get_cpuid(uint64_t mpid)
{
  return MPID_TO_CORE(mpid);
}

#endif /* CONFIG_SMP */

#if defined(CONFIG_ARCH_CHIP_QEMU_RASPI4B) && defined(CONFIG_SMP) && \
    !defined(CONFIG_ARM64_PSCI)

int arm64_chip_release_cpu(int cpu)
{
  uintptr_t address;
  int ret;

  ret = qemu_raspi4b_spin_table_slot((uint32_t)cpu, CONFIG_SMP_NCPUS,
                                     RASPI4B_SPIN_TABLE_BASE, &address);
  if (ret < 0)
    {
      return ret;
    }

  volatile uint64_t *release = (volatile uint64_t *)address;
  *release = (uint64_t)(uintptr_t)__start;
  up_clean_dcache(address, address + sizeof(*release));
  ARM64_DSB();
  return 0;
}

#endif

/****************************************************************************
 * Name: arm64_el_init
 *
 * Description:
 *   The function called from arm64_head.S at very early stage for these
 * platform, it's use to:
 *   - Handling special hardware initialize routine which is need to
 *     run at high ELs
 *   - Initialize system software such as hypervisor or security firmware
 *     which is need to run at high ELs
 *
 ****************************************************************************/

void arm64_el_init(void)
{
}

/****************************************************************************
 * Name: arm64_chip_boot
 *
 * Description:
 *   Complete boot operations started in arm64_head.S
 *
 ****************************************************************************/

void arm64_chip_boot(void)
{
#if defined(CONFIG_ARCH_CHIP_QEMU_RASPI4B) && defined(CONFIG_DEVICE_TREE) && \
    defined(CONFIG_LIBC_FDT) && defined(CONFIG_BUILD_FLAT)
  int ret = raspi4b_nomap_check(fdt_get(), fdt_get_size(),
                                CONFIG_RAMBANK1_ADDR, CONFIG_RAM_END,
                                CONFIG_DEVICEIO_BASEADDR,
                                (uintptr_t)CONFIG_DEVICEIO_BASEADDR +
                                CONFIG_DEVICEIO_SIZE,
                                g_raspi4b_qemu_dtb_fallback);
#  ifdef CONFIG_RASPI4B_GENET_PHY_SELFTEST
  if (ret == 0)
    {
      ret = raspi4b_nomap_check(fdt_get(), fdt_get_size(),
                                CONFIG_RAMBANK1_ADDR, CONFIG_RAM_END,
                                RASPI4B_GENET_MMIO_BASE,
                                RASPI4B_GENET_MMIO_BASE +
                                RASPI4B_GENET_MMIO_SIZE,
                                false);
    }
#  endif
#  ifdef CONFIG_RASPI4B_THERMAL
  if (ret == 0)
    {
      ret = raspi4b_nomap_check(fdt_get(), fdt_get_size(),
                                CONFIG_RAMBANK1_ADDR, CONFIG_RAM_END,
                                RASPI4B_AVS_MMIO_BASE,
                                RASPI4B_AVS_MMIO_BASE +
                                RASPI4B_AVS_MMIO_SIZE,
                                false);
    }
#  endif
#  ifdef CONFIG_RASPI4B_PCIE_BRINGUP_SELFTEST
  if (ret == 0)
    {
      ret = raspi4b_nomap_check(fdt_get(), fdt_get_size(),
                                CONFIG_RAMBANK1_ADDR, CONFIG_RAM_END,
                                RASPI4B_PCIE_MMIO_BASE,
                                RASPI4B_PCIE_MMIO_BASE +
                                RASPI4B_PCIE_MMIO_SIZE,
                                false);
    }
  if (ret == 0)
    {
      ret = raspi4b_nomap_check(fdt_get(), fdt_get_size(),
                                CONFIG_RAMBANK1_ADDR, CONFIG_RAM_END,
                                RASPI4B_PCIE_CPU_WINDOW_BASE,
                                RASPI4B_PCIE_CPU_WINDOW_BASE +
                                RASPI4B_PCIE_CPU_WINDOW_SIZE,
                                false);
    }
#  endif
  if (ret < 0)
    {
#  ifdef CONFIG_ARCH_EARLY_PRINT
      const char *message = "MMU: invalid DTB or unsupported no-map mapping\r\n";

      while (*message != '\0')
        {
          arm64_lowputc(*message++);
        }
#  else
      ferr("MMU: invalid DTB or unsupported no-map mapping: %d\n", ret);
#  endif
      for (;;)
        {
          __asm__ volatile ("wfe");
        }
    }
#endif

  /* MAP IO and DRAM, enable MMU. */

  arm64_mmu_init(true);

  arm64_enable_mte();

#if defined(CONFIG_ARCH_CHIP_QEMU_WITH_HV) && defined(CONFIG_ARM64_PSCI)
  arm64_psci_init("hvc");
#elif defined(CONFIG_ARM64_PSCI)
  arm64_psci_init("smc");
#endif

  /* Perform board-specific device initialization. This would include
   * configuration of board specific resources such as GPIOs, LEDs, etc.
   */

  qemu_board_initialize();

#ifdef USE_EARLYSERIALINIT
  /* Perform early serial initialization if we are going to use the serial
   * driver.
   */

  arm64_earlyserialinit();
#endif

#ifdef CONFIG_SYSLOG_RPMSG
  syslog_rpmsg_init_early(g_syslog_rpmsg_buf, sizeof(g_syslog_rpmsg_buf));
#endif
}
