/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/barriers.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "raspi4b_gpio_irq.h"

#define GPIO_IRQ_MIN_SIZE 0x90u
#define GPIO_IRQ1_REG_END 0x90u

static bool wraps(const void *pointer, size_t size)
{
  return (uintptr_t)pointer > UINTPTR_MAX - size;
}

static bool overlaps(const void *left, size_t left_size,
                     const void *right, size_t right_size)
{
  return (uintptr_t)left < (uintptr_t)right + right_size &&
         (uintptr_t)right < (uintptr_t)left + left_size;
}

static bool valid(const struct raspi4b_gpio_irq_s *owner)
{
  return owner != NULL && owner->identity == owner;
}

static int mmio_read(void *context, unsigned int offset, uint32_t *value)
{
  struct bcm2711_gpio_s *gpio = context;
  if (gpio == NULL || gpio->base == NULL || value == NULL ||
      (offset & (sizeof(uint32_t) - 1u)) != 0 ||
      offset > gpio->size || gpio->size - offset < sizeof(uint32_t))
    {
      return -EINVAL;
    }
  *value = gpio->base[offset / sizeof(uint32_t)];
  return 0;
}

static int mmio_write(void *context, unsigned int offset, uint32_t value)
{
  struct bcm2711_gpio_s *gpio = context;
  if (gpio == NULL || gpio->base == NULL ||
      (offset & (sizeof(uint32_t) - 1u)) != 0 ||
      offset > gpio->size || gpio->size - offset < sizeof(uint32_t))
    {
      return -EINVAL;
    }
  gpio->base[offset / sizeof(uint32_t)] = value;
  return 0;
}

static void mmio_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

int raspi4b_gpio_irq_mmio_io(struct bcm2711_gpio_s *gpio,
                             struct bcm2711_gpio_irq_io_s *io)
{
  if (gpio == NULL || io == NULL || gpio->base == NULL ||
      gpio->size < GPIO_IRQ_MIN_SIZE)
    {
      return -EINVAL;
    }
  struct bcm2711_gpio_irq_io_s result =
    { mmio_read, mmio_write, mmio_barrier, gpio };
  *io = result;
  return 0;
}

static int bank_irq(const struct raspi4b_gpio_irq_s *owner, unsigned int bank)
{
  return (int)owner->resources.irq[bank];
}

static unsigned int bank_for_irq(const struct raspi4b_gpio_irq_s *owner,
                                 int irq)
{
  if (irq == bank_irq(owner, 0))
    {
      return 0;
    }
  return irq == bank_irq(owner, 1) ? 1u : 2u;
}

static uint32_t original_bank_mask(const struct raspi4b_gpio_irq_s *owner,
                                   unsigned int bank)
{
  uint32_t mask = 0;
  for (unsigned int row = 0; row < 6u; row++)
    {
      mask |= owner->core.original[bank * 6u + row];
    }
  return bank == 0 ? mask : mask & 0x03ffffffu;
}

static int bank_isr(int irq, void *context, void *argument)
{
  struct raspi4b_gpio_irq_s *owner = argument;
  (void)context;
  if (!valid(owner) || !owner->ready)
    {
      return -ENODEV;
    }
  unsigned int bank = bank_for_irq(owner, irq);
  if (bank >= 2u || (owner->handlers & (1u << bank)) == 0 ||
      (owner->enabled & (1u << bank)) == 0)
    {
      return -EINVAL;
    }

  int ret = bcm2711_gpio_irq_dispatch(&owner->core, bank);
  if (ret < 0)
    {
      up_disable_irq(irq);
      owner->enabled &= (uint8_t)~(1u << bank);
      owner->fault = true;
    }
  return ret;
}

static int attach_exclusive_handlers(struct raspi4b_gpio_irq_s *owner)
{
  for (unsigned int bank = 0; bank < 2u; bank++)
    {
      int ret = irq_attach_exclusive(bank_irq(owner, bank), bank_isr, owner);
      if (ret < 0)
        {
          return ret;
        }
      owner->handlers |= (uint8_t)(1u << bank);
    }
  return 0;
}

static int detach_handlers(struct raspi4b_gpio_irq_s *owner, int first_error)
{
  for (unsigned int bank = 0; bank < 2u; bank++)
    {
      if ((owner->handlers & (1u << bank)) == 0)
        {
          continue;
        }
      int ret = irq_detach_exclusive(bank_irq(owner, bank), bank_isr, owner);
      if (ret == 0)
        {
          owner->handlers &= (uint8_t)~(1u << bank);
        }
      else if (first_error == 0)
        {
          first_error = ret;
        }
    }
  return first_error;
}

static int discard_active(struct raspi4b_gpio_irq_s *owner)
{
  for (unsigned int bank = 0; bank < 2u; bank++)
    {
      for (unsigned int pin = bank * 32u; pin < (bank + 1u) * 32u &&
           pin < BCM2711_GPIO_IRQ_PINS; pin++)
        {
          if ((owner->core.active[bank] & (1u << (pin % 32u))) == 0)
            {
              continue;
            }
          int ret = bcm2711_gpio_irq_detach(&owner->core, pin);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  return 0;
}

static void mask_banks(struct raspi4b_gpio_irq_s *owner)
{
  for (unsigned int bank = 0; bank < 2u; bank++)
    {
      if ((owner->handlers & (1u << bank)) != 0)
        {
          up_disable_irq(bank_irq(owner, bank));
        }
    }
  owner->enabled = 0;
}

int raspi4b_gpio_irq_initialize(struct raspi4b_gpio_irq_s *owner,
                                const struct raspi4b_gpio_irq_config_s *config)
{
  struct raspi4b_gpio_irq_resources_s resources;
  int ret;

  if (owner == NULL || config == NULL || wraps(config, sizeof(*config)) ||
      overlaps(config, sizeof(*config), owner, sizeof(*owner)) ||
      config->gpio == NULL || config->gpio->base == NULL ||
      config->io.read == NULL || config->io.write == NULL ||
      config->io.barrier == NULL)
    {
      return -EINVAL;
    }
  if (owner->identity != NULL)
    {
      return -EBUSY;
    }

  ret = raspi4b_gpio_irq_resources(config->fdt, config->fdt_size, &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (config->mmio_base != resources.base ||
      (uintptr_t)config->gpio->base != resources.base ||
      config->mmio_size != config->gpio->size ||
      config->mmio_size < GPIO_IRQ_MIN_SIZE ||
      config->mmio_size > resources.access_size ||
      resources.access_size < GPIO_IRQ1_REG_END)
    {
      return -EINVAL;
    }

  memset(owner, 0, sizeof(*owner));
  owner->identity = owner;
  owner->resources = resources;
  owner->gpio = config->gpio;
  owner->io = config->io;

  ret = bcm2711_gpio_irq_initialize(&owner->core, owner->gpio, &owner->io);
  if (ret < 0)
    {
      memset(owner, 0, sizeof(*owner));
      return ret;
    }

  ret = attach_exclusive_handlers(owner);
  if (ret == 0)
    {
      owner->ready = true;
      return 0;
    }

  int cleanup = detach_handlers(owner, 0);
  if (cleanup == 0)
    {
      cleanup = bcm2711_gpio_irq_uninitialize(&owner->core);
    }
  if (cleanup < 0)
    {
      owner->fault = true;
      return -EUCLEAN;
    }
  memset(owner, 0, sizeof(*owner));
  return ret;
}

int raspi4b_gpio_irq_attach(struct raspi4b_gpio_irq_s *owner,
                            unsigned int pin,
                            enum bcm2711_gpio_irq_trigger_e trigger,
                            bcm2711_gpio_irq_callback_t callback,
                            void *argument)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner) || !owner->ready)
    {
      return -ENODEV;
    }
  if (owner->fault || owner->core.fault)
    {
      return -EUCLEAN;
    }
  if (pin >= BCM2711_GPIO_IRQ_PINS)
    {
      return -EINVAL;
    }

  unsigned int bank = pin / 32u;
  uint8_t bit = (uint8_t)(1u << bank);
  bool was_enabled = (owner->enabled & bit) != 0;
  if (was_enabled)
    {
      up_disable_irq(bank_irq(owner, bank));
      owner->enabled &= (uint8_t)~bit;
    }

  int ret = bcm2711_gpio_irq_attach(&owner->core, pin, trigger, callback,
                                    argument);
  if (ret < 0)
    {
      if (owner->core.fault)
        {
          owner->fault = true;
          owner->enabled &= (uint8_t)~bit;
        }
      else if (was_enabled && owner->core.active[bank] != 0)
        {
          up_enable_irq(bank_irq(owner, bank));
          owner->enabled |= bit;
        }
      return ret;
    }

  bool unhandled = false;
  ret = bcm2711_gpio_irq_unhandled(&owner->core, bank, &unhandled);
  if (ret == 0 && unhandled)
    {
      ret = -EBUSY;
    }
  else if (ret == 0)
    {
      up_enable_irq(bank_irq(owner, bank));
      owner->enabled |= bit;
      return 0;
    }

  if (owner->core.fault)
    {
      owner->fault = true;
      owner->enabled &= (uint8_t)~bit;
      return ret;
    }

  int rollback = bcm2711_gpio_irq_detach(&owner->core, pin);
  if (rollback < 0)
    {
      owner->fault = true;
      owner->enabled &= (uint8_t)~bit;
      return rollback;
    }
  if (was_enabled)
    {
      up_enable_irq(bank_irq(owner, bank));
      owner->enabled |= bit;
    }
  return ret;
}

int raspi4b_gpio_irq_detach(struct raspi4b_gpio_irq_s *owner,
                            unsigned int pin)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner) || !owner->ready)
    {
      return -ENODEV;
    }
  if (owner->fault || owner->core.fault)
    {
      return -EUCLEAN;
    }
  if (pin >= BCM2711_GPIO_IRQ_PINS)
    {
      return -EINVAL;
    }
  if (owner->core.callback[pin] == NULL)
    {
      return -ENOENT;
    }

  unsigned int bank = pin / 32u;
  uint32_t pin_bit = 1u << (pin % 32u);
  uint8_t bank_bit = (uint8_t)(1u << bank);
  if ((owner->enabled & bank_bit) == 0)
    {
      return -EUCLEAN;
    }

  up_disable_irq(bank_irq(owner, bank));
  owner->enabled &= (uint8_t)~bank_bit;

  uint32_t remaining = owner->core.active[bank] & ~pin_bit;
  if (remaining != 0 &&
      (original_bank_mask(owner, bank) & ~remaining) != 0)
    {
      up_enable_irq(bank_irq(owner, bank));
      owner->enabled |= bank_bit;
      return -EBUSY;
    }

  int ret = bcm2711_gpio_irq_detach(&owner->core, pin);
  if (ret < 0)
    {
      if (owner->core.fault)
        {
          owner->fault = true;
        }
      else
        {
          up_enable_irq(bank_irq(owner, bank));
          owner->enabled |= bank_bit;
        }
      return ret;
    }

  if (remaining != 0)
    {
      bool unhandled = false;
      ret = bcm2711_gpio_irq_unhandled(&owner->core, bank, &unhandled);
      if (ret < 0 || unhandled)
        {
          owner->fault = true;
          return ret < 0 ? ret : -EBUSY;
        }
      up_enable_irq(bank_irq(owner, bank));
      owner->enabled |= bank_bit;
    }
  return 0;
}

static int finish_close(struct raspi4b_gpio_irq_s *owner, bool recover)
{
  mask_banks(owner);
  int error = detach_handlers(owner, 0);
  if (error < 0)
    {
      owner->fault = true;
      return error;
    }

  if (owner->core.identity != NULL)
    {
      int ret;
      if (owner->core.fault)
        {
          if (!recover)
            {
              owner->fault = true;
              return -EUCLEAN;
            }
          ret = bcm2711_gpio_irq_recover(&owner->core);
        }
      else if (recover)
        {
          ret = discard_active(owner);
          if (ret == 0)
            {
              ret = bcm2711_gpio_irq_uninitialize(&owner->core);
            }
        }
      else
        {
          ret = bcm2711_gpio_irq_uninitialize(&owner->core);
        }
      if (ret < 0)
        {
          owner->fault = true;
          return ret;
        }
    }
  memset(owner, 0, sizeof(*owner));
  return 0;
}

int raspi4b_gpio_irq_close(struct raspi4b_gpio_irq_s *owner)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner) || !owner->ready)
    {
      return -ENODEV;
    }
  if (owner->fault || owner->core.fault)
    {
      return -EUCLEAN;
    }
  if (owner->core.active[0] != 0 || owner->core.active[1] != 0)
    {
      return -EBUSY;
    }
  return finish_close(owner, false);
}

int raspi4b_gpio_irq_recover_close(struct raspi4b_gpio_irq_s *owner)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(owner) || owner->core.identity == NULL)
    {
      return -ENODEV;
    }
  if (!owner->fault && !owner->core.fault &&
      (owner->core.active[0] != 0 || owner->core.active[1] != 0))
    {
      return -EBUSY;
    }
  return finish_close(owner, true);
}
