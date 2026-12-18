#pragma once
#include <stdbool.h>
typedef struct { bool initialized; bool held; } mutex_t;
int nxmutex_init(mutex_t *mutex);
int nxmutex_timedlock(mutex_t *mutex, unsigned int milliseconds);
int nxmutex_unlock(mutex_t *mutex);
int nxmutex_destroy(mutex_t *mutex);
bool nxmutex_is_hold(mutex_t *mutex);
