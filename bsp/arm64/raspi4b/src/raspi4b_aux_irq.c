/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_aux_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_aux_irq.h"

#define AUX_IRQ_REGISTER 0x00u
#define AUX_IRQ_ALL 0x7u

static bool valid(const struct raspi4b_aux_irq_s *owner)
{
  return owner != NULL && owner->identity == owner && owner->ready;
}

static int read_status(struct raspi4b_aux_irq_s *owner, uint32_t *status)
{
  uintptr_t address = owner->aux_base + AUX_IRQ_REGISTER;
  int ret;

  ret = owner->mmio.read(owner->mmio.context, address, status);
  if (ret > 0)
    {
      return -EIO;
    }
  if (ret < 0)
    {
      return ret;
    }
  owner->mmio.barrier(owner->mmio.context);
  return 0;
}

static int slot_pending(struct raspi4b_aux_irq_handler_s *handler)
{
  int ret = handler->pending(handler->argument);
  if (ret < 0)
    {
      return ret;
    }
  return ret > 1 ? -EIO : ret;
}

static int aux_isr(int irq, void *context, void *argument)
{
  struct raspi4b_aux_irq_s *owner = argument;
  uint32_t status;
  unsigned int i;
  int ret;

  (void)context;
  if (irq != (int)RASPI4B_AUX_IRQ_LINE || !valid(owner) || !owner->attached ||
      !owner->enabled || owner->fault)
    {
      return -EINVAL;
    }
  owner->dispatches++;
  ret = read_status(owner, &status);
  if (ret < 0)
    {
      owner->fault = true;
      owner->last_error = ret;
      owner->errors++;
      if (owner->enabled)
        {
          owner->gic.disable(owner->gic.context);
          owner->enabled = false;
        }
      return ret;
    }

  /* Unattached top-level sources are never silently dropped: they cannot be
   * cleared here, so the masked line and FAULT state surface the ownership
   * gap instead of allowing an interrupt storm. */
  unsigned int owned = owner->active & AUX_IRQ_ALL;
  if ((status & AUX_IRQ_ALL & ~owned) != 0)
    {
      ret = -ENOENT;
      owner->fault = true;
      owner->last_error = ret;
      owner->errors++;
      if (owner->enabled)
        {
          owner->gic.disable(owner->gic.context);
          owner->enabled = false;
        }
      return ret;
    }

  for (i = 0; i < RASPI4B_AUX_IRQ_SLOTS; i++)
    {
      if ((owner->active & (1u << i)) == 0 ||
          (status & (1u << i)) == 0)
        {
          continue;
        }
      struct raspi4b_aux_irq_handler_s *handler = &owner->handlers[i];
      int pending = slot_pending(handler);
      if (pending < 0)
        {
          ret = pending;
          break;
        }
      if (pending == 0)
        {
          continue;
        }
      ret = handler->handle(handler->argument);
      if (ret > 0)
        {
          ret = -EIO;
        }
      if (ret < 0)
        {
          break;
        }
      owner->handled++;
    }
  if (ret < 0)
    {
      owner->fault = true;
      owner->last_error = ret;
      owner->errors++;
      if (owner->enabled)
        {
          owner->gic.disable(owner->gic.context);
          owner->enabled = false;
        }
    }
  return ret < 0 ? ret : 0;
}

int raspi4b_aux_irq_initialize(struct raspi4b_aux_irq_s *owner,
                               const struct raspi4b_aux_irq_config_s *config)
{
  struct raspi4b_aux_irq_s result;

  if (owner == NULL || config == NULL)
    {
      return -EINVAL;
    }
  if (config->aux_base == 0 || config->aux_size < 8u ||
      (config->aux_base & 3u) != 0 ||
      config->aux_base > UINTPTR_MAX - config->aux_size ||
      config->gic.attach == NULL || config->gic.detach == NULL ||
      config->gic.enable == NULL || config->gic.disable == NULL ||
      config->mmio.read == NULL || config->mmio.barrier == NULL)
    {
      return -EINVAL;
    }
  if (owner->identity != NULL)
    {
      return -EBUSY;
    }
  memset(&result, 0, sizeof(result));
  result.aux_base = config->aux_base;
  result.aux_size = config->aux_size;
  result.gic = config->gic;
  result.mmio = config->mmio;
  result.identity = owner;
  result.ready = true;
  *owner = result;
  return 0;
}

int raspi4b_aux_irq_attach(struct raspi4b_aux_irq_s *owner,
                           unsigned int slot,
                           const struct raspi4b_aux_irq_handler_s *handler)
{
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (owner->fault)
    {
      return -EUCLEAN;
    }
  if (slot >= RASPI4B_AUX_IRQ_SLOTS || handler == NULL ||
      handler->pending == NULL || handler->handle == NULL ||
      handler->quiesce == NULL)
    {
      return -EINVAL;
    }
  if ((owner->active & (1u << slot)) != 0)
    {
      return -EBUSY;
    }
  if (!owner->attached)
    {
      ret = owner->gic.attach(owner->gic.context, aux_isr, owner);
      if (ret < 0)
        {
          return ret;
        }
      owner->attached = true;
    }
  owner->handlers[slot] = *handler;
  owner->active |= 1u << slot;
  return 0;
}

int raspi4b_aux_irq_detach(struct raspi4b_aux_irq_s *owner,
                           unsigned int slot)
{
  struct raspi4b_aux_irq_handler_s *handler;
  int pending;
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (owner->fault)
    {
      return -EUCLEAN;
    }
  if (slot >= RASPI4B_AUX_IRQ_SLOTS ||
      (owner->active & (1u << slot)) == 0)
    {
      return -ENODEV;
    }
  bool was_enabled = owner->enabled;
  if (was_enabled)
    {
      owner->gic.disable(owner->gic.context);
      owner->enabled = false;
    }
  handler = &owner->handlers[slot];
  ret = handler->quiesce(handler->argument);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret < 0)
    {
      owner->fault = true;
      owner->last_error = ret;
      owner->errors++;
      return ret;
    }
  pending = slot_pending(handler);
  if (pending > 0)
    {
      ret = -EBUSY;
    }
  else if (pending < 0)
    {
      ret = pending;
    }
  else
    {
      ret = 0;
    }
  if (ret < 0)
    {
      owner->fault = true;
      owner->last_error = ret;
      owner->errors++;
      return ret;
    }
  memset(handler, 0, sizeof(*handler));
  owner->active &= ~(1u << slot);
  if (owner->active == 0)
    {
      ret = owner->gic.detach(owner->gic.context, aux_isr, owner);
      if (ret < 0)
        {
          owner->fault = true;
          owner->last_error = ret;
          owner->errors++;
          return ret;
        }
      owner->attached = false;
      owner->enabled = false;
      return 0;
    }
  if (was_enabled)
    {
      owner->gic.enable(owner->gic.context);
      owner->enabled = true;
    }
  return 0;
}

int raspi4b_aux_irq_enable(struct raspi4b_aux_irq_s *owner)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (owner->fault)
    {
      return -EUCLEAN;
    }
  if (!owner->attached || owner->active == 0)
    {
      return -EINVAL;
    }
  if (!owner->enabled)
    {
      owner->gic.enable(owner->gic.context);
      owner->enabled = true;
    }
  return 0;
}

int raspi4b_aux_irq_disable(struct raspi4b_aux_irq_s *owner)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (owner->enabled)
    {
      owner->gic.disable(owner->gic.context);
      owner->enabled = false;
    }
  return 0;
}

int raspi4b_aux_irq_close(struct raspi4b_aux_irq_s *owner)
{
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (owner->active != 0 || owner->fault)
    {
      return owner->fault ? -EUCLEAN : -EBUSY;
    }
  if (owner->enabled)
    {
      owner->gic.disable(owner->gic.context);
      owner->enabled = false;
    }
  if (owner->attached)
    {
      ret = owner->gic.detach(owner->gic.context, aux_isr, owner);
      if (ret < 0)
        {
          owner->fault = true;
          owner->last_error = ret;
          owner->errors++;
          return ret;
        }
      owner->attached = false;
    }
  memset(owner, 0, sizeof(*owner));
  return 0;
}

int raspi4b_aux_irq_recover_close(struct raspi4b_aux_irq_s *owner)
{
  int ret;

  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner))
    {
      return -ENODEV;
    }
  if (owner->enabled)
    {
      owner->gic.disable(owner->gic.context);
      owner->enabled = false;
    }
  if (owner->active != 0)
    {
      for (unsigned int i = 0; i < RASPI4B_AUX_IRQ_SLOTS; i++)
        {
          if ((owner->active & (1u << i)) == 0)
            {
              continue;
            }
          struct raspi4b_aux_irq_handler_s *handler = &owner->handlers[i];
          ret = handler->quiesce(handler->argument);
          if (ret > 0)
            {
              ret = -EIO;
            }
          if (ret < 0)
            {
              owner->last_error = ret;
              owner->errors++;
              return ret;
            }
          ret = slot_pending(handler);
          if (ret > 0)
            {
              ret = -EBUSY;
            }
          if (ret < 0)
            {
              owner->last_error = ret;
              owner->errors++;
              return ret;
            }
          memset(handler, 0, sizeof(*handler));
          owner->active &= ~(1u << i);
        }
    }
  if (owner->attached)
    {
      ret = owner->gic.detach(owner->gic.context, aux_isr, owner);
      if (ret < 0)
        {
          owner->last_error = ret;
          owner->errors++;
          return ret;
        }
      owner->attached = false;
    }
  memset(owner, 0, sizeof(*owner));
  return 0;
}
