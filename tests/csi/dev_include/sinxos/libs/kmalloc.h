#pragma once

#include <stddef.h>

void *kmm_memalign(size_t alignment, size_t size);
void kmm_free(void *pointer);
