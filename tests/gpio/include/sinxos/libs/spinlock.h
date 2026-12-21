#pragma once

#include "sinxos/arch/irq.h"

typedef int spinlock_t;
#define SP_UNLOCKED 0

irqstate_t spin_lock_irqsave(spinlock_t *lock);
void spin_unlock_irqrestore(spinlock_t *lock, irqstate_t flags);
