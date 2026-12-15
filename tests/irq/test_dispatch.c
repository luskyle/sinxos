/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <limits.h>

#include "kernel/irq/irq.h"

static int expected_irq;
static void *expected_context;
static void *expected_arg;
static int calls;
static int unexpected;
static int disabled_irq = -1;
static int initialized;
static unsigned int mask;

void sched_trace_begin(void)
{
  assert(initialized == 0);
}

void sched_trace_end(void)
{
  assert(initialized == 1);
}

void up_irqinitialize(void)
{
  initialized++;
}

void up_disable_irq(int irq)
{
  assert(mask == 1);
  disabled_irq = irq;
}

irqstate_t spin_lock_irqsave(void *lock)
{
  irqstate_t previous = mask;
  assert(lock == NULL);
  mask = 1;
  return previous;
}

void spin_unlock_irqrestore(void *lock, irqstate_t flags)
{
  assert(lock == NULL && mask == 1);
  mask = flags;
}

int irq_unexpected_isr(int irq, void *context, void *arg)
{
  assert(irq == expected_irq && context == expected_context && arg == NULL);
  unexpected++;
  return 0;
}

static int handler(int irq, void *context, void *arg)
{
  assert(irq == expected_irq && context == expected_context &&
         arg == expected_arg);
  calls++;
  return 0;
}

int main(void)
{
  int context;
  int arg;

  irq_initialize();
  assert(initialized == 1);
  expected_context = &context;
  expected_arg = &arg;
  assert(irq_attach(-1, handler, &arg) == -EINVAL);
  assert(irq_attach(NR_IRQS, handler, &arg) == -EINVAL);
  assert(disabled_irq == -1 && mask == 0);
  assert(irq_attach(1, handler, &arg) == 0 && mask == 0);
  expected_irq = 1;
  irq_dispatch(expected_irq, expected_context);
  assert(calls == 1 && unexpected == 0);

  expected_irq = 0;
  irq_dispatch(expected_irq, expected_context);
  expected_irq = -1;
  irq_dispatch(expected_irq, expected_context);
  expected_irq = NR_IRQS;
  irq_dispatch(expected_irq, expected_context);
  expected_irq = INT_MAX;
  irq_dispatch(expected_irq, expected_context);
  assert(calls == 1 && unexpected == 4);

  mask = 1;
  assert(irq_attach(NR_IRQS - 1, handler, NULL) == 0 && mask == 1);
  mask = 0;
  expected_arg = NULL;
  expected_irq = NR_IRQS - 1;
  irq_dispatch(expected_irq, expected_context);
  assert(calls == 2 && unexpected == 4);
  expected_arg = &context;
  assert(irq_attach(1, handler, &context) == 0);
  expected_irq = 1;
  irq_dispatch(expected_irq, expected_context);
  assert(calls == 3 && unexpected == 4);
  assert(irq_attach(1, NULL, &arg) == 0 && disabled_irq == 1 && mask == 0);
  expected_irq = 1;
  irq_dispatch(expected_irq, expected_context);
  assert(calls == 3 && unexpected == 5);
  return 0;
}
