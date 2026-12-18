/* SPDX-License-Identifier: Apache-2.0 */

#include <assert.h>
#include <errno.h>
#include <stdio.h>

#include "bsp/arm64/raspi4b/src/raspi4b_mmc_irq.h"

static xcpt_t attached;
static void *attached_arg;
static unsigned long locked;
static int enabled;
static int attach_error;
static int detach_error;
static unsigned int attach_calls;
static unsigned int detach_calls;
static unsigned int first_calls;
static unsigned int second_calls;
static int first_result;
static int first_arg;
static int second_arg;
static int cpu_context;

irqstate_t enter_critical_section(void)
{
  return locked++;
}

void leave_critical_section(irqstate_t flags)
{
  assert(locked == flags + 1);
  locked--;
}

int irq_attach(int irq, xcpt_t handler, void *arg)
{
  assert(irq == 158 && locked != 0 && !enabled);
  attach_calls++;
  if (attach_error != 0)
    {
      return attach_error;
    }

  attached = handler;
  attached_arg = arg;
  return 0;
}

int irq_detach(int irq)
{
  assert(irq == 158 && locked != 0 && !enabled);
  detach_calls++;
  if (detach_error != 0)
    {
      return detach_error;
    }

  attached = NULL;
  attached_arg = NULL;
  return 0;
}

void up_enable_irq(int irq)
{
  assert(irq == 158 && locked != 0 && attached != NULL);
  enabled = 1;
}

void up_disable_irq(int irq)
{
  assert(irq == 158 && locked != 0);
  enabled = 0;
}

static int first(int irq, void *context, void *arg)
{
  assert(irq == 158 && context == &cpu_context && arg == &first_arg);
  first_calls++;
  return first_result;
}

static int second(int irq, void *context, void *arg)
{
  assert(irq == 158 && context == &cpu_context && arg == &second_arg);
  second_calls++;
  return 0;
}

int main(void)
{
  assert(raspi4b_mmc_irq_register(2, first, &first_arg) == -EINVAL);
  assert(raspi4b_mmc_irq_register(0, NULL, NULL) == -EINVAL);
  assert(attach_calls == 0);
  attach_error = -ENOMEM;
  assert(raspi4b_mmc_irq_register(0, first, &first_arg) == -ENOMEM);
  assert(!enabled && attached == NULL && locked == 0);
  attach_error = 0;
  assert(raspi4b_mmc_irq_register(0, first, &first_arg) == 0);
  assert(raspi4b_mmc_irq_register(0, second, &second_arg) == -EBUSY);
  assert(enabled && attach_calls == 2);
  assert(attached(158, &cpu_context, attached_arg) == 0);
  assert(first_calls == 1 && second_calls == 0);
  assert(attached(157, &cpu_context, attached_arg) == -EINVAL);
  assert(first_calls == 1);

  assert(raspi4b_mmc_irq_register(1, second, &second_arg) == 0);
  assert(attach_calls == 2);
  first_result = -EIO;
  assert(attached(158, &cpu_context, attached_arg) == -EIO);
  assert(first_calls == 2 && second_calls == 1);
  assert(raspi4b_mmc_irq_unregister(2, first, &first_arg) == -EINVAL);
  assert(raspi4b_mmc_irq_unregister(0, NULL, &first_arg) == -EINVAL);
  assert(raspi4b_mmc_irq_unregister(0, first, &second_arg) == -ENOENT);
  assert(raspi4b_mmc_irq_unregister(0, second, &first_arg) == -ENOENT);
  assert(enabled && detach_calls == 0);
  assert(raspi4b_mmc_irq_unregister(1, second, &second_arg) == 0);
  assert(enabled && detach_calls == 0);
  assert(attached(158, &cpu_context, attached_arg) == -EIO);
  assert(first_calls == 3 && second_calls == 1);
  assert(raspi4b_mmc_irq_unregister(0, first, &first_arg) == 0);
  assert(!enabled && attached == NULL && detach_calls == 1);

  /* The other registration order and removing eMMC2 first preserve SDIO. */

  assert(raspi4b_mmc_irq_register(1, second, &second_arg) == 0);
  assert(raspi4b_mmc_irq_register(0, first, &first_arg) == 0);
  assert(raspi4b_mmc_irq_unregister(0, first, &first_arg) == 0);
  assert(attached(158, &cpu_context, attached_arg) == 0);
  assert(first_calls == 3 && second_calls == 2 && enabled);

  /* Even on a GIC detach failure, the client pointer is removed and the
   * source is disabled. A later registration can reuse the static router.
   */

  detach_error = -EIO;
  assert(raspi4b_mmc_irq_unregister(1, second, &second_arg) == -EIO);
  assert(!enabled && attached != NULL);
  assert(attached(158, &cpu_context, attached_arg) == 0);
  assert(second_calls == 2);
  assert(raspi4b_mmc_irq_unregister(1, second, &second_arg) == -ENOENT);
  assert(raspi4b_mmc_irq_register(1, second, &second_arg) == 0);
  assert(enabled && attach_calls == 3);
  assert(attached(158, &cpu_context, attached_arg) == 0);
  assert(second_calls == 3);
  detach_error = 0;
  assert(raspi4b_mmc_irq_unregister(1, second, &second_arg) == 0);
  assert(!enabled && attached == NULL && locked == 0);
  puts("Raspberry Pi MMC shared IRQ tests passed.");
  return 0;
}
