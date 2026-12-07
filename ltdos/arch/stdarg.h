#pragma once

#if CONFIG_ARCH_X86_64
#include "x86_64/stdarg.h"
#elif CONFIG_ARCH_X86
#include "x86/stdarg.h"
#elif CONFIG_ARCH_ARM64
#include "arm64/stdarg.h"
#elif CONFIG_ARCH_ARM
#include "arm/stdarg.h"
#elif CONFIG_ARCH_XTENSA
#include "xtensa/stdarg.h"
#endif
