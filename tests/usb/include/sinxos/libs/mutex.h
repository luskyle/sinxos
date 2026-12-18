#pragma once
#include <stdbool.h>
typedef struct { int holder; } mutex_t;
#define NXMUTEX_INITIALIZER { -1 }
bool nxmutex_is_hold(mutex_t *);
int nxmutex_timedlock(mutex_t *, unsigned int);
int nxmutex_unlock(mutex_t *);
