#pragma once

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include "sinxos-conf.h"

/* If CONFIG_ARCH_STDBOOL_H is set, then the architecture will provide its
 * own stdbool.h file.  In this case, this header file will simply re-direct
 * to the architecture-specfic stdbool.h header file.
 */

#ifdef CONFIG_ARCH_STDBOOL_H
#  include "sinxos/stdbool.h"

#else

/* sinxos will insist that the sizeof(bool) is 8-bits.  The sizeof of _Bool
 * used by any specific compiler is implementation specific: It can vary from
 * compiler-to-compiler and even vary between different versions of the same
 * compiler.  Compilers seems to be converging to sizeof(_Bool) == 1. If that
 * is true for your compiler, you should define CONFIG_C99_BOOL in your
 * sinxos configuration for better standards compatibility.
 *
 * CONFIG_C99_BOOL - Means (1) your C++ compiler has sizeof(_Bool) == 8,
 * (2) your C compiler supports the C99 _Bool intrinsic type, and (3) that
 * the C99 _Bool type also has size 1.
 */

/* sinxos/compiler.h define or undefine CONFIG_C99_BOOL */

#include "sinxos/compiler.h"
#include "sinxos/stdint.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

/* bool, true, and false must be provided as macros so that they can be
 * redefined by the application if necessary.
 *
 * NOTE: Under C99 'bool' is required to be defined to be the intrinsic type
 * _Bool.  However, in this sinxos context, we need backward compatibility
 * to pre-C99 standards where _Bool is not an intrinsic type.  Hence, we
 * use uint8_t as the underlying type (unless CONFIG_C99_BOOL is defined)
 */

#ifndef __cplusplus
    #ifdef CONFIG_C99_BOOL
        #define bool _Bool
    #else
        #define bool uint8_t
    #endif

    #define true  (bool)1
    #define false (bool)0
    #define __bool_true_false_are_defined 1
#else
    #define _Bool uint8_t
#endif /* __cplusplus */

#endif /* CONFIG_ARCH_STDBOOL_H */