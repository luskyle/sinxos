#pragma once

#if CONFIG_ARCH_X86_64
#include "x86_64/types.h"
#elif CONFIG_ARCH_X86
#include "x86/types.h"
#elif CONFIG_ARCH_ARM64
#include "arm64/types.h"
#elif CONFIG_ARCH_ARM
#include "arm/types.h"
#elif CONFIG_ARCH_XTENSA
#include "xtensa/types.h"
#endif
