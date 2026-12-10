#pragma once

#include "sinxos-conf.h"

/* If CONFIG_ARCH_SETJMP_H is defined, then the top-level Makefile will copy
 * this header file to include/setjmp.h where it will become the system
 * setjmp.h header file.  In this case, the architecture specific code must
 * provide an arch/<architecture>/include/setjmp.h file which will be
 * included below:
 */

#ifdef CONFIG_ARCH_SETJMP_H

#if CONFIG_ARCH_X86_64
#include "sinxos/arch/x86_64/setjmp.h"
#elif CONFIG_ARCH_X86
#include "sinxos/arch/x86_64/setjmp.h"
#elif CONFIG_ARCH_ARM64
#include "sinxos/arch/arm64/setjmp.h"
#elif CONFIG_ARCH_ARM
#include "sinxos/arch/arm/setjmp.h"
#elif CONFIG_ARCH_XTENSA
#include "sinxos/arch/xtensa/setjmp.h"
#endif

#endif
