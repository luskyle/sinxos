#pragma once

#include <pthread.h>
#include "sinxos/arch/irq.h"

typedef pthread_mutex_t spinlock_t;

#define SP_UNLOCKED PTHREAD_MUTEX_INITIALIZER

irqstate_t spin_lock_irqsave(volatile spinlock_t *lock);
void spin_unlock_irqrestore(volatile spinlock_t *lock, irqstate_t flags);
