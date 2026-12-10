#pragma once

#if CONFIG_ARCH_X86_64
#include "x86_64/syscall.h"
#elif CONFIG_ARCH_X86
#include "x86/syscall.h"
#elif CONFIG_ARCH_ARM64
#include "arm64/syscall.h"
#elif CONFIG_ARCH_ARM
#include "arm/syscall.h"
#elif CONFIG_ARCH_XTENSA
#include "xtensa/syscall.h"
#endif
