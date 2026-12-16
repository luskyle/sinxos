#pragma once

#include <stddef.h>
#include <stdint.h>

size_t up_get_dcache_linesize(void);
size_t up_get_dcache_size(void);
void up_clean_dcache(uintptr_t start, uintptr_t end);
void up_invalidate_dcache(uintptr_t start, uintptr_t end);
void up_flush_dcache(uintptr_t start, uintptr_t end);
