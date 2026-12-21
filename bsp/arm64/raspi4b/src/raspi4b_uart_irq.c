/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_uart_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_uart_irq.h"
#include "raspi4b_uart_resources.h"

static bool valid(const struct raspi4b_uart_irq_s *owner)
{
  return owner != NULL && owner->identity == owner;
}

static struct raspi4b_uart_irq_handler_s *slot(
  struct raspi4b_uart_irq_s *owner, unsigned int uart)
{
  if (owner == NULL || uart < 2u || uart > 5u)
    {
      return NULL;
    }
  return &owner->handlers[uart - 2u];
}

static int slot_pending(struct raspi4b_uart_irq_handler_s *handler)
{
  int ret = handler->pending(handler->argument);
  return ret < 0 ? ret : ret > 1 ? -EIO : ret;
}

static void mask_fault(struct raspi4b_uart_irq_s *owner, int error)
{
  if (owner->enabled)
    {
      up_disable_irq(RASPI4B_UART_PL011_IRQ);
      owner->enabled = false;
    }
  owner->fault = true;
  owner->last_error = error;
  owner->errors++;
}

static int gic_isr(int irq, void *context, void *argument)
{
  struct raspi4b_uart_irq_s *owner = argument;
  (void)context;
  if (irq != (int)RASPI4B_UART_PL011_IRQ || !valid(owner) || !owner->ready ||
      !owner->gic_attached || !owner->enabled || owner->fault)
    {
      return -EINVAL;
    }
  owner->dispatches++;
  for (unsigned int i = 0; i < RASPI4B_UART_IRQ_SLOTS; i++)
    {
      if ((owner->active & (1u << i)) == 0)
        {
          continue;
        }
      struct raspi4b_uart_irq_handler_s *handler = &owner->handlers[i];
      int pending = slot_pending(handler);
      if (pending < 0)
        {
          mask_fault(owner, pending);
          return pending;
        }
      if (pending == 0)
        {
          continue;
        }
      int ret = handler->handle(handler->argument);
      if (ret > 0)
        {
          ret = -EIO;
        }
      if (ret < 0)
        {
          mask_fault(owner, ret);
          return ret;
        }
      owner->handled++;
    }
  return 0;
}

static int detach_gic(struct raspi4b_uart_irq_s *owner)
{
  if (!owner->gic_attached)
    {
      return 0;
    }
  int ret = irq_detach_exclusive(RASPI4B_UART_PL011_IRQ, gic_isr, owner);
  if (ret < 0)
    {
      return ret;
    }
  owner->gic_attached = false;
  return 0;
}

int raspi4b_uart_irq_initialize(struct raspi4b_uart_irq_s *owner,
                                const struct raspi4b_uart_irq_config_s *config)
{
  struct raspi4b_uart_irq_s result;
  if (owner == NULL || config == NULL || config->fdt == NULL ||
      config->fdt_size == 0)
    {
      return -EINVAL;
    }
  if (owner->identity != NULL)
    {
      return -EBUSY;
    }
  memset(&result, 0, sizeof(result));
  for (unsigned int uart = 2u; uart <= 5u; uart++)
    {
      struct raspi4b_uart_resources_s resources;
      int ret = raspi4b_uart_resources(config->fdt, config->fdt_size,
                                      uart, &resources);
      if (ret == -ENODEV)
        {
          continue;
        }
      if (ret < 0)
        {
          return ret;
        }
      if (resources.irq != RASPI4B_UART_PL011_IRQ ||
          resources.base == 0 ||
          resources.base > UINTPTR_MAX - resources.size)
        {
          return -EINVAL;
        }
      result.bases[uart - 2u] = resources.base;
      result.available |= 1u << (uart - 2u);
    }
  if (result.available == 0)
    {
      return -ENODEV;
    }
  result.identity = owner;
  result.ready = true;
  *owner = result;
  return 0;
}

int raspi4b_uart_irq_attach(struct raspi4b_uart_irq_s *owner,
                            unsigned int uart,
                            const struct raspi4b_uart_irq_handler_s *handler)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (!owner->ready)
    {
      return -ENODEV;
    }
  if (owner->fault)
    {
      return -EUCLEAN;
    }
  struct raspi4b_uart_irq_handler_s *target = slot(owner, uart);
  if (target == NULL || (owner->available & (1u << (uart - 2u))) == 0)
    {
      return -ENODEV;
    }
  if (handler == NULL || handler->pending == NULL ||
      handler->handle == NULL || handler->quiesce == NULL)
    {
      return -EINVAL;
    }
  if ((owner->active & (1u << (uart - 2u))) != 0)
    {
      return -EBUSY;
    }
  bool was_enabled = owner->enabled;
  if (was_enabled)
    {
      up_disable_irq(RASPI4B_UART_PL011_IRQ);
      owner->enabled = false;
    }
  if (!owner->gic_attached)
    {
      int ret = irq_attach_exclusive(RASPI4B_UART_PL011_IRQ, gic_isr, owner);
      if (ret < 0)
        {
          return ret;
        }
      owner->gic_attached = true;
    }
  *target = *handler;
  owner->active |= 1u << (uart - 2u);
  owner->covered |= 1u << (uart - 2u);
  if (was_enabled)
    {
      up_enable_irq(RASPI4B_UART_PL011_IRQ);
      owner->enabled = true;
    }
  return 0;
}

int raspi4b_uart_irq_detach(struct raspi4b_uart_irq_s *owner,
                            unsigned int uart)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (!owner->ready)
    {
      return -ENODEV;
    }
  if (owner->fault)
    {
      return -EUCLEAN;
    }
  struct raspi4b_uart_irq_handler_s *target = slot(owner, uart);
  unsigned int bit = uart >= 2u && uart <= 5u ? 1u << (uart - 2u) : 0;
  if (target == NULL || bit == 0 || (owner->active & bit) == 0)
    {
      return -ENODEV;
    }
  bool was_enabled = owner->enabled;
  if (was_enabled)
    {
      up_disable_irq(RASPI4B_UART_PL011_IRQ);
      owner->enabled = false;
    }
  int ret = target->quiesce(target->argument);
  if (ret == 0)
    {
      ret = slot_pending(target);
      if (ret > 0)
        {
          ret = -EUCLEAN;
        }
    }
  if (ret < 0)
    {
      mask_fault(owner, ret);
      return ret;
    }
  memset(target, 0, sizeof(*target));
  owner->active &= ~bit;
  if (owner->active == 0)
    {
      ret = detach_gic(owner);
      if (ret < 0)
        {
          mask_fault(owner, ret);
          return ret;
        }
      return 0;
    }
  if (was_enabled)
    {
      up_enable_irq(RASPI4B_UART_PL011_IRQ);
      owner->enabled = true;
    }
  return 0;
}

int raspi4b_uart_irq_enable(struct raspi4b_uart_irq_s *owner)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (!owner->ready)
    {
      return -ENODEV;
    }
  if (owner->fault)
    {
      return -EUCLEAN;
    }
  if (!owner->gic_attached || owner->active == 0)
    {
      return -EINVAL;
    }
  if ((owner->covered & owner->available) != owner->available)
    {
      return -EBUSY;
    }
  if (!owner->enabled)
    {
      up_enable_irq(RASPI4B_UART_PL011_IRQ);
      owner->enabled = true;
    }
  return 0;
}

int raspi4b_uart_irq_disable(struct raspi4b_uart_irq_s *owner)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (!owner->ready)
    {
      return -ENODEV;
    }
  if (owner->enabled)
    {
      up_disable_irq(RASPI4B_UART_PL011_IRQ);
      owner->enabled = false;
    }
  return 0;
}

int raspi4b_uart_irq_cover_quiet(struct raspi4b_uart_irq_s *owner,
                                 unsigned int uart)
{
  if (!valid(owner) || !owner->ready || owner->fault)
    {
      return valid(owner) && owner->fault ? -EUCLEAN : -ENODEV;
    }
  if (uart < 2u || uart > 5u ||
      (owner->available & (1u << (uart - 2u))) == 0)
    {
      return -ENODEV;
    }
  owner->covered |= 1u << (uart - 2u);
  return 0;
}

int raspi4b_uart_irq_close(struct raspi4b_uart_irq_s *owner)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (!owner->ready)
    {
      return -ENODEV;
    }
  if (owner->fault)
    {
      return -EUCLEAN;
    }
  if (owner->active != 0)
    {
      return -EBUSY;
    }
  if (owner->enabled)
    {
      up_disable_irq(RASPI4B_UART_PL011_IRQ);
      owner->enabled = false;
    }
  int ret = detach_gic(owner);
  if (ret < 0)
    {
      mask_fault(owner, ret);
      return ret;
    }
  memset(owner, 0, sizeof(*owner));
  return 0;
}

int raspi4b_uart_irq_recover_close(struct raspi4b_uart_irq_s *owner)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (!owner->ready)
    {
      return -ENODEV;
    }
  if (!owner->fault)
    {
      return -EINVAL;
    }
  if (owner->enabled)
    {
      up_disable_irq(RASPI4B_UART_PL011_IRQ);
      owner->enabled = false;
    }
  for (unsigned int i = 0; i < RASPI4B_UART_IRQ_SLOTS; i++)
    {
      if ((owner->active & (1u << i)) == 0)
        {
          continue;
        }
      struct raspi4b_uart_irq_handler_s *handler = &owner->handlers[i];
      int ret = handler->quiesce(handler->argument);
      if (ret == 0)
        {
          ret = slot_pending(handler);
          if (ret > 0)
            {
              ret = -EUCLEAN;
            }
        }
      if (ret < 0)
        {
          mask_fault(owner, ret);
          return ret;
        }
      memset(handler, 0, sizeof(*handler));
      owner->active &= ~(1u << i);
    }
  int ret = detach_gic(owner);
  if (ret < 0)
    {
      mask_fault(owner, ret);
      return ret;
    }
  memset(owner, 0, sizeof(*owner));
  return 0;
}
