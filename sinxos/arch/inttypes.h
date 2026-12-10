#pragma once

#if CONFIG_ARCH_X86_64
#include "x86_64/inttypes.h"
#elif CONFIG_ARCH_X86
#include "x86/inttypes.h"
#elif CONFIG_ARCH_ARM64
#include "arm64/inttypes.h"
#elif CONFIG_ARCH_ARM
#include "arm/inttypes.h"
#elif CONFIG_ARCH_XTENSA
#include "xtensa/inttypes.h"
#endif
