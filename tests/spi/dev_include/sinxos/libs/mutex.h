#pragma once

#include <pthread.h>
#include <stdbool.h>

typedef struct
{
  pthread_mutex_t mutex;
  bool initialized;
} mutex_t;

int nxmutex_init(mutex_t *mutex);
int nxmutex_lock(mutex_t *mutex);
int nxmutex_unlock(mutex_t *mutex);
int nxmutex_destroy(mutex_t *mutex);
