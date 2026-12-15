/****************************************************************************
 * kernel/arch/arm64/qemu/qemu_raspi4b_memory.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __KERNEL_ARCH_ARM64_QEMU_QEMU_RASPI4B_MEMORY_H
#define __KERNEL_ARCH_ARM64_QEMU_QEMU_RASPI4B_MEMORY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

int raspi4b_nomap_check(const void *fdt, unsigned int fdt_size,
                        uintptr_t ram_start, uintptr_t ram_end,
                        uintptr_t device_start, uintptr_t device_end,
                        bool allow_unverified);

int raspi4b_heap_limit(const void *fdt, unsigned int fdt_size,
                       uintptr_t image_start, uintptr_t start,
                       uintptr_t mapped_end,
                       bool allow_unverified, uintptr_t *heap_end,
                       bool *unverified, bool *dynamic_reserved);

#endif
