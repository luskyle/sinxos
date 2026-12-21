#pragma once

#include <stddef.h>

void *kmm_malloc(size_t size);
void *kmm_zalloc(size_t size);
void kmm_free(void *pointer);
