#pragma once

typedef int mutex_t;
#define NXMUTEX_INITIALIZER 0

int nxmutex_lock(mutex_t *mutex);
int nxmutex_unlock(mutex_t *mutex);
int nxmutex_init(mutex_t *mutex);
int nxmutex_destroy(mutex_t *mutex);
