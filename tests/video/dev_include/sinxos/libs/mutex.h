#pragma once

typedef int mutex_t;

int nxmutex_init(mutex_t *mutex);
int nxmutex_destroy(mutex_t *mutex);
int nxmutex_lock(mutex_t *mutex);
int nxmutex_unlock(mutex_t *mutex);
