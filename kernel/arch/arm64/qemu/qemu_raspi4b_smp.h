/****************************************************************************
 * kernel/arch/arm64/qemu/qemu_raspi4b_smp.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __KERNEL_ARM64_QEMU_RASPI4B_SMP_H
#define __KERNEL_ARM64_QEMU_RASPI4B_SMP_H

#ifndef __ASSEMBLY__

#include "sinxos/stdint.h"

int qemu_raspi4b_spin_table_slot(uint32_t cpu, uint32_t configured_cpus,
                                 uintptr_t base, uintptr_t *slot);

#endif /* __ASSEMBLY__ */
#endif /* __KERNEL_ARM64_QEMU_RASPI4B_SMP_H */
