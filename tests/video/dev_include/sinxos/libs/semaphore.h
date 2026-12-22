#pragma once

#include <stdint.h>

typedef int sem_t;

int nxsem_init(sem_t *sem, int pshared, unsigned int value);
int nxsem_destroy(sem_t *sem);
int nxsem_post(sem_t *sem);
int nxsem_get_value(sem_t *sem, int *value);
int nxsem_trywait(sem_t *sem);
int nxsem_tickwait(sem_t *sem, uint32_t delay);
