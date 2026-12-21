#pragma once

#include <stddef.h>

void *kmm_zalloc(size_t size);
void kmm_free(void *pointer);
