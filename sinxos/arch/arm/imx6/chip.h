/****************************************************************************
 * arch/arm/include/imx6/chip.h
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

#ifndef __ARCH_ARM_INCLUDE_IMX6_CHIP_H
#define __ARCH_ARM_INCLUDE_IMX6_CHIP_H

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include "sinxos-conf.h"

#ifndef __ASSEMBLY__
#  include <sinxos/arch.h>
#endif

#include "hardware/imx_memorymap.h"


/****************************************************************************
 * Pre-processor Prototypes
 ****************************************************************************/

/* The i.MX6 6Quad and 6Dual/DualLite are the only support i.MX6 family
 * members.  Individual differences between members of the families are not
 * accounted for.
 */

#if defined(CONFIG_ARCH_CHIP_IMX6_6QUAD)
#  define IMX_OCRAM_SIZE   (256*1024)   /* Size of the On-Chip RAM (OCRAM) */
#  define IMX_L2CACHE_SIZE (1024*1024)  /* 1MB L2 Cache */
#  define IMX_NXCPUS       4            /* Four CPUs */
#  define IMX_NGPU3D       1            /* One 3D graphics engine */
#  define IMX_N32SHADERS   4            /* Four 3D shaders */
#  define IMX_NGPU2D       2            /* Two 2D graphics engines */
#  define IMX_HAVE_DDR64   1            /* 64-bit DDR3 */
#  undef  IMX_HAVE_DDR32                /* 32-bit DDR3 */
#  define IMX_HAVE_DDR32x2 1            /* Two channel 32-bit DDR3 */
#  define IMX_HAVE_SATAII  1            /* Integrated SATA-II */
#  undef  IMX_HAVE_EPD                  /* No integrated EPD controller */
#elif defined(CONFIG_ARCH_CHIP_IMX6_6DUAL)
#  define IMX_OCRAM_SIZE   (256*1024)   /* Size of the On-Chip RAM (OCRAM) */
#  define IMX_L2CACHE_SIZE (1024*1024)  /* 1MB L2 Cache */
#  define IMX_NXCPUS       2            /* Two CPUs */
#  define IMX_NGPU3D       1            /* One 3D graphics engine */
#  define IMX_N32SHADERS   4            /* Four 3D shaders */
#  define IMX_NGPU2D       2            /* Two 2D graphics engines */
#  define IMX_HAVE_DDR64   1            /* 64-bit DDR3 */
#  undef  IMX_HAVE_DDR32                /* 32-bit DDR3 */
#  define IMX_HAVE_DDR32x2 1            /* Two channel 32-bit DDR3 */
#  define IMX_HAVE_SATAII  1            /* Integrated SATA-II */
#  undef  IMX_HAVE_EPD                  /* No integrated EPD controller */
#elif defined(CONFIG_ARCH_CHIP_IMX6_6DUALLITE)
#  define IMX_OCRAM_SIZE   (256*1024)   /* Size of the On-Chip RAM (OCRAM) */
#  define IMX_L2CACHE_SIZE (512*1024)   /* 512KB L2 Cache */
#  define IMX_NXCPUS       2            /* Two CPUs */
#  define IMX_NGPU3D       1            /* One 3D graphics engine */
#  define IMX_N32SHADERS   1            /* One 3D shaders */
#  define IMX_NGPU2D       1            /* One 2D graphics engine */
#  define IMX_HAVE_DDR64   1            /* 64-bit DDR3 */
#  undef  IMX_HAVE_DDR32                /* No 32-bit DDR3 */
#  define IMX_HAVE_DDR32x2 1            /* Two channel 32-bit DDR3 */
#  undef  IMX_HAVE_SATAII               /* No integrated SATA-II */
#  define IMX_HAVE_EPD     1            /* Integrated EPD controller */
#elif defined(CONFIG_ARCH_CHIP_IMX6_6SOLO)
#  define IMX_OCRAM_SIZE   (256*1024)   /* Size of the On-Chip RAM (OCRAM) */
#  define IMX_L2CACHE_SIZE (512*1024)   /* 512KB L2 Cache */
#  define IMX_NXCPUS       1            /* One CPU */
#  define IMX_NGPU3D       1            /* One 3D graphics engine */
#  define IMX_N32SHADERS   1            /* One 3D shaders */
#  define IMX_NGPU2D       1            /* One 2D graphics engine */
#  undef  IMX_HAVE_DDR64                /* No 64-bit DDR3 */
#  define IMX_HAVE_DDR32   1            /* 32-bit DDR3 */
#  undef  IMX_HAVE_DDR32x2              /* No two channel 32-bit DDR3 */
#  undef  IMX_HAVE_SATAII               /* No integrated SATA-II */
#  define IMX_HAVE_EPD     1            /* Integrated EPD controller */
#elif defined(CONFIG_ARCH_CHIP_IMX6_6SOLOLITE)
#  define IMX_OCRAM_SIZE   (256*1024)   /* Size of the On-Chip RAM (OCRAM) */
#  define IMX_L2CACHE_SIZE (256*1024)   /* 256KB L2 Cache */
#  define IMX_NXCPUS       1            /* One CPU */
#  undef  IMX_NGPU3D                    /* No 3D graphics engine */
#  define IMX_N32SHADERS   0            /* No 3D shaders */
#  define IMX_NGPU2D       1            /* One 2D graphics engine */
#  undef  IMX_HAVE_DDR64                /* No 64-bit DDR3 */
#  define IMX_HAVE_DDR32   1            /* 32-bit DDR3 */
#  undef  IMX_HAVE_DDR32x2              /* No two channel 32-bit DDR3 */
#  undef  IMX_HAVE_SATAII               /* No integrated SATA-II */
#  define IMX_HAVE_EPD     1            /* Integrated EPD controller */
#else
#  error Unspecified i.MX6 chip
#endif

/* MPCore registers are memory mapped and accessed through a processor
 * specific private address space via the SCU.  The Cortex-A9 MCU chip.h
 * header file must provide the definition CHIP_MPCORE_VBASE to access this
 * the registers in this memory region.
 */

#define CHIP_MPCORE_VBASE IMX_ARMMP_VSECTION
/* MPCore registers are memory mapped and accessed through a processor
 * specific private address space via the SCU.  The Cortex-A9 MCU chip.h
 * header file must provide the definition CHIP_MPCORE_VBASE to access this
 * the registers in this memory region.
 */
#define L2CC_VBASE IMX_PL310_VBASE

/****************************************************************************
 * Macro Definitions
 ****************************************************************************/

#ifdef __ASSEMBLY__

/****************************************************************************
 * Name: cpuindex
 *
 * Description:
 *   Return an index idenifying the current CPU.
 *
 ****************************************************************************/

#if defined(CONFIG_SMP) && CONFIG_ARCH_INTERRUPTSTACK > 7
  .macro  cpuindex, index
  mrc  p15, 0, \index, c0, c0, 5  /* Read the MPIDR */
  and  \index, \index, #3         /* Bits 0-1=CPU ID */
  .endm
#endif

/****************************************************************************
 * Name: setirqstack
 *
 * Description:
 *   Set the current stack pointer to the  -"top" of the IRQ interrupt
 *   stack for the current CPU.
 *
 ****************************************************************************/

#if defined(CONFIG_SMP) && CONFIG_ARCH_INTERRUPTSTACK > 7
  .macro  setirqstack, tmp1, tmp2
  mrc  p15, 0, \tmp1, c0, c0, 5  /* tmp1=MPIDR */
  and  \tmp1, \tmp1, #3          /* Bits 0-1=CPU ID */
  ldr  \tmp2, =g_irqstack_top    /* tmp2=Array of IRQ stack pointers */
  lsls \tmp1, \tmp1, #2          /* tmp1=Array byte offset */
  add  \tmp2, \tmp2, \tmp1       /* tmp2=Offset address into array */
  ldr  sp, [\tmp2, #0]           /* sp=Address in stack allocation */
  .endm
#endif

/****************************************************************************
 * Name: setfiqstack
 *
 * Description:
 *   Set the current stack pointer to the  -"top" of the FIQ interrupt
 *   stack for the current CPU.
 *
 ****************************************************************************/

#if defined(CONFIG_SMP) && CONFIG_ARCH_INTERRUPTSTACK > 7
  .macro  setfiqstack, tmp1, tmp2
  mrc  p15, 0, \tmp1, c0, c0, 5  /* tmp1=MPIDR */
  and  \tmp1, \tmp1, #3          /* Bits 0-1=CPU ID */
  ldr  \tmp2, =g_fiqstack_top    /* tmp2=Array of FIQ stack pointers */
  lsls \tmp1, \tmp1, #2          /* tmp1=Array byte offset */
  add  \tmp2, \tmp2, \tmp1       /* tmp2=Offset address into array */
  ldr  sp, [\tmp2, #0]           /* sp=Address in stack allocation */
  .endm
#endif

#endif /* __ASSEMBLY__ */


#endif /* __ARCH_ARM_INCLUDE_IMX6_CHIP_H */
