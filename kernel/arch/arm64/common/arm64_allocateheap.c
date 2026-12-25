/****************************************************************************
 * arch/arm64/src/common/arm64_allocateheap.c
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

#include "sinxos/sys/types.h"
#include "sinxos/stdint.h"

#include "sinxos/assert.h"
#include "sinxos/debug.h"
#include "sinxos/arch/arch.h"
#include <sinxos/board.h>
#include <arch/chip/chip.h>
#include "sinxos/libs/userspace.h"

#include "arm64_internal.h"

#if defined(CONFIG_ARCH_CHIP_QEMU_RASPI4B) && defined(CONFIG_DEVICE_TREE) && \
    defined(CONFIG_LIBC_FDT) && defined(CONFIG_BUILD_FLAT)
#  include "sinxos/libs/dtb.h"
#  include "sinxos/libs/fdt.h"
#  include "../qemu/qemu_raspi4b_memory.h"

#  ifdef CONFIG_RASPI4B_FRAMEBUFFER_EARLY
#    include "bsp/arm64/raspi4b/src/raspi4b_framebuffer_early.h"
#    include "drivers/mailbox/bcm2835_mailbox.h"
#  endif

extern bool g_raspi4b_qemu_dtb_fallback;

#  define RASPI4B_MIN_HEAP_SIZE (64 * 1024)

static void raspi4b_heap_message(const char *text)
{
#  ifdef CONFIG_ARCH_EARLY_PRINT
  while (*text != '\0')
    {
      arm64_lowputc(*text++);
    }
#  else
  ferr("%s", text);
#  endif
}

#  ifdef CONFIG_RASPI4B_FRAMEBUFFER_EARLY
static void raspi4b_heap_hex(uintptr_t value)
{
  static const char digits[] = "0123456789abcdef";
  bool started = false;
  int shift;

  raspi4b_heap_message("0x");
  for (shift = (int)(sizeof(value) * 8u) - 4;
       shift >= 0;
       shift -= 4)
    {
      unsigned int digit = (unsigned int)(value >> shift) & 15u;
      if (digit != 0 || started || shift == 0)
        {
          char text[2] = {digits[digit], '\0'};
          raspi4b_heap_message(text);
          started = true;
        }
    }
}

static void raspi4b_heap_error(int error)
{
  char digits[12];
  unsigned int value;
  char *end = digits + sizeof(digits);

  if (error < 0)
    {
      raspi4b_heap_message("-");
      value = (unsigned int)(-(error + 1)) + 1u;
    }
  else
    {
      value = (unsigned int)error;
    }

  *--end = '\0';
  do
    {
      *--end = (char)('0' + value % 10u);
      value /= 10u;
    }
  while (value != 0 && end > digits);

  raspi4b_heap_message(end);
}

static void raspi4b_heap_diagnostic(void)
{
  struct raspi4b_framebuffer_early_diagnostic_s diagnostic;
  unsigned int count;

  raspi4b_framebuffer_early_diagnostic_get(&diagnostic);
  raspi4b_heap_message(" diag_stage=");
  raspi4b_heap_error(diagnostic.stage_error);
  raspi4b_heap_message(" diag_cleanup=");
  raspi4b_heap_error(diagnostic.cleanup_error);
  raspi4b_heap_message(" diag_have_allocation=");
  raspi4b_heap_message(diagnostic.have_allocation ? "1" : "0");
  raspi4b_heap_message(" diag_physical=");
  raspi4b_heap_hex(diagnostic.physical);
  raspi4b_heap_message(" diag_config_error=");
  raspi4b_heap_error(diagnostic.framebuffer.configure_error);
  raspi4b_heap_message(" diag_allocation_error=");
  raspi4b_heap_error(diagnostic.framebuffer.allocation_error);
  raspi4b_heap_message(" diag_geometry_error=");
  raspi4b_heap_error(diagnostic.framebuffer.geometry_error);
  raspi4b_heap_message(" diag_normalize_error=");
  raspi4b_heap_error(diagnostic.framebuffer.normalize_error);
  raspi4b_heap_message(" diag_validate_error=");
  raspi4b_heap_error(diagnostic.framebuffer.validate_error);
  raspi4b_heap_message(" diag_config_status=");
  raspi4b_heap_hex(diagnostic.framebuffer.configure.response_status);
  raspi4b_heap_message(" diag_config_size=");
  raspi4b_heap_hex(diagnostic.framebuffer.configure.message_size);
  raspi4b_heap_message(" diag_config_terminator=");
  raspi4b_heap_hex(diagnostic.framebuffer.configure.terminator);

  count = diagnostic.framebuffer.configure.tag_count;
  if (count > BCM2835_MAILBOX_TAG_CAPACITY)
    {
      count = BCM2835_MAILBOX_TAG_CAPACITY;
    }
  for (unsigned int i = 0; i < count; i++)
    {
      raspi4b_heap_message(" diag_config_tag");
      raspi4b_heap_error((int)i);
      raspi4b_heap_message("=");
      raspi4b_heap_hex(diagnostic.framebuffer.configure.tags[i].tag);
      raspi4b_heap_message(":");
      raspi4b_heap_hex(
        diagnostic.framebuffer.configure.tags[i].response_status);
      raspi4b_heap_message(":");
      raspi4b_heap_hex(
        diagnostic.framebuffer.configure.tags[i].response_bytes);
    }

  raspi4b_heap_message(" diag_geometry_status=");
  raspi4b_heap_hex(diagnostic.framebuffer.geometry.response_status);
  raspi4b_heap_message(" diag_geometry_size=");
  raspi4b_heap_hex(diagnostic.framebuffer.geometry.message_size);
  raspi4b_heap_message(" diag_geometry_terminator=");
  raspi4b_heap_hex(diagnostic.framebuffer.geometry.terminator);
  count = diagnostic.framebuffer.geometry.tag_count;
  if (count > BCM2835_MAILBOX_TAG_CAPACITY)
    {
      count = BCM2835_MAILBOX_TAG_CAPACITY;
    }
  for (unsigned int i = 0; i < count; i++)
    {
      raspi4b_heap_message(" diag_geometry_tag");
      raspi4b_heap_error((int)i);
      raspi4b_heap_message("=");
      raspi4b_heap_hex(diagnostic.framebuffer.geometry.tags[i].tag);
      raspi4b_heap_message(":");
      raspi4b_heap_hex(
        diagnostic.framebuffer.geometry.tags[i].response_status);
      raspi4b_heap_message(":");
      raspi4b_heap_hex(
        diagnostic.framebuffer.geometry.tags[i].response_bytes);
    }

  raspi4b_heap_message(" diag_raw_address=");
  raspi4b_heap_hex(diagnostic.framebuffer.raw_allocate_address);
  raspi4b_heap_message(" diag_raw_size=");
  raspi4b_heap_hex(diagnostic.framebuffer.raw_allocation_size);
  raspi4b_heap_message(" diag_candidate_bus=");
  raspi4b_heap_hex(diagnostic.framebuffer.info.bus_address);
  raspi4b_heap_message(" diag_candidate_size=");
  raspi4b_heap_hex(diagnostic.framebuffer.info.size_bytes);
  raspi4b_heap_message(" diag_candidate_pitch=");
  raspi4b_heap_hex(diagnostic.framebuffer.info.pitch_bytes);
  raspi4b_heap_message(" diag_candidate_dimensions=");
  raspi4b_heap_hex(diagnostic.framebuffer.info.physical_width);
  raspi4b_heap_message("x");
  raspi4b_heap_hex(diagnostic.framebuffer.info.physical_height);
  raspi4b_heap_message("/");
  raspi4b_heap_hex(diagnostic.framebuffer.info.virtual_width);
  raspi4b_heap_message("x");
  raspi4b_heap_hex(diagnostic.framebuffer.info.virtual_height);
  raspi4b_heap_message(" diag_candidate_offset=");
  raspi4b_heap_hex(diagnostic.framebuffer.info.virtual_offset_x);
  raspi4b_heap_message(",");
  raspi4b_heap_hex(diagnostic.framebuffer.info.virtual_offset_y);
  raspi4b_heap_message(" diag_release_status=");
  raspi4b_heap_hex(diagnostic.release.response_status);
  raspi4b_heap_message(" diag_release_size=");
  raspi4b_heap_hex(diagnostic.release.message_size);
  raspi4b_heap_message(" diag_release_terminator=");
  raspi4b_heap_hex(diagnostic.release.terminator);
  raspi4b_heap_message(" diag_release_tag=");
  raspi4b_heap_hex(diagnostic.release.tags[0].tag);
  raspi4b_heap_message(":");
  raspi4b_heap_hex(diagnostic.release.tags[0].response_status);
  raspi4b_heap_message(":");
  raspi4b_heap_hex(diagnostic.release.tags[0].response_bytes);
}
#  endif
#endif

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* Configuration ************************************************************/

/* Terminology.  In the flat build (CONFIG_BUILD_FLAT=y), there is only a
 * single heap access with the standard allocations (malloc/free).  This
 * heap is referred to as the user heap.  In the protected build
 * (CONFIG_BUILD_PROTECTED=y) where an MPU is used to protect a region of
 * otherwise flat memory, there will be two allocators:  One that allocates
 * protected (kernel) memory and one that allocates unprotected (user)
 * memory.  These are referred to as the kernel and user heaps,
 * respectively.
 *
 * The ARMv8 has no MPU but does have an MMU.  With this MMU, it can support
 * the kernel build (CONFIG_BUILD_KERNEL=y).  In this configuration, there
 * is one kernel heap but multiple user heaps:  One per task group.  However,
 * in this case, we need only be concerned about initializing the single
 * kernel heap here.
 */

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/****************************************************************************
 * Name: up_allocate_heap/up_allocate_kheap
 *
 * Description:
 *   This function will be called to dynamically set aside the heap region.
 *
 *   - For the normal "flat" build, this function returns the size of the
 *     single heap.
 *   - For the protected build (CONFIG_BUILD_PROTECTED=y) with both kernel-
 *     and user-space heaps (CONFIG_MM_KERNEL_HEAP=y), this function
 *     provides the size of the unprotected, user-space heap.
 *   - For the kernel build (CONFIG_BUILD_KERNEL=y), this function provides
 *     the size of the protected, kernel-space heap.
 *
 *   If a protected kernel-space heap is provided, the kernel heap must be
 *   allocated by an analogous up_allocate_kheap(). A custom version of this
 *   file is needed if memory protection of the kernel heap is required.
 *
 *   The following memory map is assumed for the flat build:
 *
 *     .data region.  Size determined at link time.
 *     .bss  region  Size determined at link time.
 *     IDLE thread stack.  Size determined by CONFIG_IDLETHREAD_STACKSIZE.
 *     Heap.  Extends to the end of SRAM.
 *
 *   The following memory map is assumed for the kernel build:
 *
 *     Kernel .data region.  Size determined at link time.
 *     Kernel .bss  region  Size determined at link time.
 *     Kernel IDLE thread stack.  Size determined by
 *       CONFIG_IDLETHREAD_STACKSIZE.
 *     Padding for alignment
 *     User .data region.  Size determined at link time.
 *     User .bss region  Size determined at link time.
 *     Kernel heap.  Size determined by CONFIG_MM_KERNEL_HEAPSIZE.
 *     User heap.  Extends to the end of SRAM.
 *
 ****************************************************************************/

#ifdef CONFIG_BUILD_KERNEL
void up_allocate_kheap(void **heap_start, size_t *heap_size)
#else
void up_allocate_heap(void **heap_start, size_t *heap_size)
#endif
{
#if defined(CONFIG_BUILD_PROTECTED) && defined(CONFIG_MM_KERNEL_HEAP)
  /* Get the unaligned size and position of the user-space heap.
   * This heap begins after the user-space .bss section at an offset
   * of CONFIG_MM_KERNEL_HEAPSIZE (subject to alignment).
   */

  uintptr_t ubase = (uintptr_t)USERSPACE->us_bssend +
                    CONFIG_MM_KERNEL_HEAPSIZE;
  size_t    usize = CONFIG_RAM_END - ubase;

  /* Return the user-space heap settings */

  board_autoled_on(LED_HEAPALLOCATE);
  *heap_start = (void *)ubase;
  *heap_size  = usize;
#else

  /* Return the heap settings */

  *heap_start = g_idle_topstack;
  *heap_size  = CONFIG_RAM_END - (size_t)g_idle_topstack;
#if defined(CONFIG_ARCH_CHIP_QEMU_RASPI4B) && defined(CONFIG_DEVICE_TREE) && \
    defined(CONFIG_LIBC_FDT) && defined(CONFIG_BUILD_FLAT)
  {
    uintptr_t end;
    uintptr_t start = (uintptr_t)g_idle_topstack;
    bool unverified;
    bool dynamic_reserved;
    int ret = raspi4b_heap_limit(fdt_get(), fdt_get_size(),
                                 (uintptr_t)_stext, start, CONFIG_RAM_END,
                                 g_raspi4b_qemu_dtb_fallback,
                                 &end, &unverified, &dynamic_reserved);

    if (ret < 0 || end - start < RASPI4B_MIN_HEAP_SIZE)
      {
        raspi4b_heap_message("heap: unsafe or invalid DTB memory layout");
        if (ret < 0)
          {
            raspi4b_heap_message(": ");
            raspi4b_heap_message(dtb_error(ret));
          }

        raspi4b_heap_message("\r\n");
        PANIC();
      }

    if (unverified)
      {
        raspi4b_heap_message(
          "heap: QEMU compatibility fallback; RAM is unverified\r\n");
      }

    if (dynamic_reserved)
      {
        raspi4b_heap_message(
          "heap: dynamic DTB reservations are not allocated\r\n");
      }

#  ifdef CONFIG_RASPI4B_FRAMEBUFFER_EARLY
    {
      uintptr_t framebuffer_end;
      int fbret = raspi4b_framebuffer_early_reserve(
        fdt_get(), fdt_get_size(), bcm2835_mailbox_buffer_address(), start,
        end, CONFIG_RAM_START, CONFIG_RAM_END, &framebuffer_end);

      if (fbret == 0 && (framebuffer_end <= start || framebuffer_end >= end))
        {
          raspi4b_heap_message(
            "heap: invalid early framebuffer reservation result\r\n");
          PANIC();
        }

      if (fbret == -EUCLEAN)
        {
          raspi4b_heap_message(
            "heap: early framebuffer release is uncertain\r\n");
          raspi4b_heap_diagnostic();
          raspi4b_heap_message("\r\n");
          PANIC();
        }

      if (fbret < 0)
        {
          struct raspi4b_framebuffer_early_probe_s probe;

          raspi4b_heap_message(
            "heap: early framebuffer reservation failed: ");
          raspi4b_heap_error(fbret);
          raspi4b_heap_message("; continuing without framebuffer");
          raspi4b_heap_diagnostic();

          if (raspi4b_framebuffer_early_probe(
                fdt_get(), fdt_get_size(), bcm2835_mailbox_buffer_address(),
                start, end, CONFIG_RAM_START, CONFIG_RAM_END, &probe) == 0)
            {
              raspi4b_heap_message(
                " probe_phys=");
              raspi4b_heap_hex(probe.physical);
              raspi4b_heap_message(" probe_size=");
              raspi4b_heap_hex(probe.info.size_bytes);
              raspi4b_heap_message(" heap=");
              raspi4b_heap_hex(probe.heap_start);
              raspi4b_heap_message("..");
              raspi4b_heap_hex(probe.heap_end);
              raspi4b_heap_message(" ram=");
              raspi4b_heap_hex(probe.ram_start);
              raspi4b_heap_message("..");
              raspi4b_heap_hex(probe.ram_end);
              raspi4b_heap_message(" within_heap=");
              raspi4b_heap_message(probe.within_heap ? "1" : "0");
              raspi4b_heap_message(" within_ram=");
              raspi4b_heap_message(probe.within_ram ? "1" : "0");
              raspi4b_heap_message(" aligned=");
              raspi4b_heap_message(probe.aligned ? "1" : "0");
            }
          else
            {
              raspi4b_heap_message(" probe=failed");
            }

          raspi4b_heap_message("\r\n");
        }
      else
        {
          end = framebuffer_end;
        }
    }
#  endif

    *heap_size = end - start;
  }
#endif
  sinfo("heap_start=0x%p, heap_size=0x%"PRIx64"\n", *heap_start, *heap_size);
#endif
}

/****************************************************************************
 * Name: up_allocate_kheap
 *
 * Description:
 *   For the kernel build (CONFIG_BUILD_PROTECTED/KERNEL=y) with both kernel-
 *   and user-space heaps (CONFIG_MM_KERNEL_HEAP=y), this function allocates
 *   the kernel-space heap.  A custom version of this function is needed if
 *   memory protection of the kernel heap is required.
 *
 ****************************************************************************/

#if defined(CONFIG_BUILD_PROTECTED) && defined(CONFIG_MM_KERNEL_HEAP)
void up_allocate_kheap(void **heap_start, size_t *heap_size)
{
  /* Get the unaligned size and position of the user-space heap.
   * This heap begins after the user-space .bss section at an offset
   * of CONFIG_MM_KERNEL_HEAPSIZE (subject to alignment).
   */

  uintptr_t ubase = (uintptr_t)USERSPACE->us_bssend +
                    CONFIG_MM_KERNEL_HEAPSIZE;

  /* Return the kernel heap settings (i.e., the part of the heap region
   * that was not dedicated to the user heap).
   */

  *heap_start = (void *)USERSPACE->us_bssend;
  *heap_size  = ubase - (uintptr_t)USERSPACE->us_bssend;
}
#endif
