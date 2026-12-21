/****************************************************************************
 * drivers/gpio/bcm2711_gpio_irq.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/spinlock.h"
#include "sinxos/string.h"

#include "bcm2711_gpio.h"
#include "bcm2711_gpio_internal.h"
#include "bcm2711_gpio_irq.h"

#define GPIO_GPEDS 0x40u
#define GPIO_GPREN 0x4cu
#define GPIO_GPFEN 0x58u
#define GPIO_GPHEN 0x64u
#define GPIO_GPLEN 0x70u
#define GPIO_GPAREN 0x7cu
#define GPIO_GPAFEN 0x88u
#define GPIO_GPLEV 0x34u
#define GPIO_IRQ_REGISTER_COUNT 6u

static const unsigned int g_trigger_offsets[GPIO_IRQ_REGISTER_COUNT] =
{
  GPIO_GPREN, GPIO_GPFEN, GPIO_GPHEN,
  GPIO_GPLEN, GPIO_GPAREN, GPIO_GPAFEN
};

static bool valid(const struct bcm2711_gpio_irq_s *irq)
{
  return irq != NULL && irq->identity == irq && irq->gpio != NULL &&
         irq->ready &&
         irq->io.read != NULL && irq->io.write != NULL &&
         irq->io.barrier != NULL;
}

static unsigned int register_offset(unsigned int bank, unsigned int row)
{
  return g_trigger_offsets[row] + bank * sizeof(uint32_t);
}

static uint32_t bank_mask(unsigned int bank)
{
  return bank == 0 ? UINT32_MAX : 0x03ffffffu;
}

static int read_triggers(struct bcm2711_gpio_irq_s *irq, uint32_t values[12])
{
  for (unsigned int bank = 0; bank < BCM2711_GPIO_IRQ_BANKS; bank++)
    {
      for (unsigned int row = 0; row < GPIO_IRQ_REGISTER_COUNT; row++)
        {
          int ret = irq->io.read(irq->io.context,
                                 register_offset(bank, row),
                                 &values[bank * GPIO_IRQ_REGISTER_COUNT + row]);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  return 0;
}

static int write_triggers(struct bcm2711_gpio_irq_s *irq,
                          const uint32_t values[12])
{
  for (unsigned int bank = 0; bank < BCM2711_GPIO_IRQ_BANKS; bank++)
    {
      for (unsigned int row = 0; row < GPIO_IRQ_REGISTER_COUNT; row++)
        {
          int ret = irq->io.write(irq->io.context,
                                  register_offset(bank, row),
                                  values[bank * GPIO_IRQ_REGISTER_COUNT + row]);
          irq->io.barrier(irq->io.context);
          if (ret < 0)
            {
              return ret;
            }
        }
    }
  return 0;
}

static bool restore_matches(struct bcm2711_gpio_irq_s *irq)
{
  uint32_t actual[12];
  return read_triggers(irq, actual) == 0 &&
         memcmp(actual, irq->original, sizeof(actual)) == 0;
}

static int restore_locked(struct bcm2711_gpio_irq_s *irq, int error)
{
  int write_ret = write_triggers(irq, irq->original);
  if (write_ret < 0 || !restore_matches(irq))
    {
      irq->fault = true;
      return -EUCLEAN;
    }
  return error;
}

static uint32_t trigger_bit(unsigned int pin)
{
  return 1u << (pin % 32u);
}

static bool trigger_valid(enum bcm2711_gpio_irq_trigger_e trigger)
{
  switch (trigger)
    {
      case BCM2711_GPIO_IRQ_NONE:
      case BCM2711_GPIO_IRQ_RISING:
      case BCM2711_GPIO_IRQ_FALLING:
      case BCM2711_GPIO_IRQ_BOTH:
      case BCM2711_GPIO_IRQ_ASYNC_RISING:
      case BCM2711_GPIO_IRQ_ASYNC_FALLING:
      case BCM2711_GPIO_IRQ_ASYNC_BOTH:
        return true;
      default:
        return false;
    }
}

static uint32_t trigger_masks(enum bcm2711_gpio_irq_trigger_e trigger,
                              unsigned int row)
{
  bool rising = trigger == BCM2711_GPIO_IRQ_RISING ||
                trigger == BCM2711_GPIO_IRQ_BOTH ||
                trigger == BCM2711_GPIO_IRQ_ASYNC_RISING ||
                trigger == BCM2711_GPIO_IRQ_ASYNC_BOTH;
  bool falling = trigger == BCM2711_GPIO_IRQ_FALLING ||
                 trigger == BCM2711_GPIO_IRQ_BOTH ||
                 trigger == BCM2711_GPIO_IRQ_ASYNC_FALLING ||
                 trigger == BCM2711_GPIO_IRQ_ASYNC_BOTH;
  bool asynchronous = trigger == BCM2711_GPIO_IRQ_ASYNC_RISING ||
                      trigger == BCM2711_GPIO_IRQ_ASYNC_FALLING ||
                      trigger == BCM2711_GPIO_IRQ_ASYNC_BOTH;
  if (asynchronous)
    {
      return (row == 4 && rising) || (row == 5 && falling) ? 1u : 0u;
    }
  return (row == 0 && rising) || (row == 1 && falling) ? 1u : 0u;
}

static int configure_locked(struct bcm2711_gpio_irq_s *irq,
                            unsigned int pin,
                            enum bcm2711_gpio_irq_trigger_e trigger,
                            bool restore_original)
{
  uint32_t old[12];
  uint32_t desired[12];
  unsigned int bank = pin / 32u;
  uint32_t bit = trigger_bit(pin);
  int ret = read_triggers(irq, old);
  if (ret < 0)
    {
      irq->fault = true;
      return -EUCLEAN;
    }
  memcpy(desired, old, sizeof(desired));
  for (unsigned int row = 0; row < GPIO_IRQ_REGISTER_COUNT; row++)
    {
      unsigned int index = bank * GPIO_IRQ_REGISTER_COUNT + row;
      desired[index] &= ~bit;
      if (restore_original)
        {
          desired[index] |= irq->original[index] & bit;
        }
      else if (trigger_masks(trigger, row) != 0)
        {
          desired[index] |= bit;
        }
    }
  ret = write_triggers(irq, desired);
  if (ret >= 0)
    {
      uint32_t actual[12];
      ret = read_triggers(irq, actual);
      if (ret == 0 && memcmp(actual, desired, sizeof(actual)) != 0)
        {
          ret = -EIO;
        }
    }
  if (ret >= 0)
    {
      ret = irq->io.write(irq->io.context, GPIO_GPEDS + bank * sizeof(uint32_t),
                          bit);
      irq->io.barrier(irq->io.context);
    }
  return ret < 0 ? restore_locked(irq, ret) : 0;
}

int bcm2711_gpio_irq_initialize(struct bcm2711_gpio_irq_s *irq,
                                struct bcm2711_gpio_s *gpio,
                                const struct bcm2711_gpio_irq_io_s *io)
{
  uint32_t original[12];
  if (irq == NULL || gpio == NULL || io == NULL || io->read == NULL ||
      io->write == NULL || io->barrier == NULL)
    {
      return -EINVAL;
    }
  if (irq->identity != NULL)
    {
      return -EBUSY;
    }
  struct bcm2711_gpio_irq_s local =
    { .identity = irq, .gpio = gpio, .io = *io };
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  int ret = read_triggers(&local, original);
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  if (ret < 0)
    {
      return ret;
    }
  memcpy(local.original, original, sizeof(original));
  local.ready = true;
  *irq = local;
  return 0;
}

int bcm2711_gpio_irq_attach(struct bcm2711_gpio_irq_s *irq,
                            unsigned int pin,
                            enum bcm2711_gpio_irq_trigger_e trigger,
                            bcm2711_gpio_irq_callback_t callback,
                            void *argument)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(irq))
    {
      return -ENODEV;
    }
  if (pin >= BCM2711_GPIO_IRQ_PINS || callback == NULL ||
      trigger == BCM2711_GPIO_IRQ_NONE || !trigger_valid(trigger))
    {
      return -EINVAL;
    }
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  int ret = 0;
  if (irq->fault)
    {
      ret = -EUCLEAN;
    }
  else if (((irq->gpio->claimed | irq->gpio->reserved) &
            (UINT64_C(1) << pin)) == 0)
    {
      ret = -EPERM;
    }
  else if (irq->callback[pin] != NULL)
    {
      ret = -EBUSY;
    }
  else
    {
      ret = configure_locked(irq, pin, trigger, false);
      if (ret == 0)
        {
          irq->callback[pin] = callback;
          irq->argument[pin] = argument;
          irq->trigger[pin] = (uint8_t)trigger;
          irq->active[pin / 32u] |= trigger_bit(pin);
        }
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}

int bcm2711_gpio_irq_detach(struct bcm2711_gpio_irq_s *irq,
                            unsigned int pin)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(irq))
    {
      return -ENODEV;
    }
  if (pin >= BCM2711_GPIO_IRQ_PINS)
    {
      return -EINVAL;
    }
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  int ret;
  if (irq->fault)
    {
      ret = -EUCLEAN;
    }
  else if (irq->callback[pin] == NULL)
    {
      ret = -ENOENT;
    }
  else
    {
      ret = configure_locked(irq, pin, BCM2711_GPIO_IRQ_NONE, true);
      if (ret == 0)
        {
          irq->callback[pin] = NULL;
          irq->argument[pin] = NULL;
          irq->trigger[pin] = BCM2711_GPIO_IRQ_NONE;
          irq->active[pin / 32u] &= ~trigger_bit(pin);
        }
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}

int bcm2711_gpio_irq_dispatch(struct bcm2711_gpio_irq_s *irq,
                              unsigned int bank)
{
  if (!valid(irq))
    {
      return -ENODEV;
    }
  if (bank >= BCM2711_GPIO_IRQ_BANKS)
    {
      return -EINVAL;
    }
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  if (irq->fault)
    {
      spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
      return -EUCLEAN;
    }
  uint32_t status;
  int ret = irq->io.read(irq->io.context,
                         GPIO_GPEDS + bank * sizeof(uint32_t), &status);
  uint32_t active = ret == 0 ? status & irq->active[bank] & bank_mask(bank) : 0;
  if (ret == 0 && active != 0)
    {
      ret = irq->io.write(irq->io.context,
                          GPIO_GPEDS + bank * sizeof(uint32_t), active);
      irq->io.barrier(irq->io.context);
    }
  uint32_t levels = 0;
  if (ret == 0 && active != 0)
    {
      ret = irq->io.read(irq->io.context,
                         GPIO_GPLEV + bank * sizeof(uint32_t), &levels);
    }
  if (ret < 0)
    {
      irq->fault = true;
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  if (ret < 0)
    {
      return -EUCLEAN;
    }
  for (unsigned int bit = 0; active != 0; bit++, active >>= 1)
    {
      if ((active & 1u) != 0)
        {
          unsigned int pin = bank * 32u + bit;
          irq->callback[pin](irq->argument[pin], pin,
                             (levels & (1u << bit)) != 0);
        }
    }
  return 0;
}

int bcm2711_gpio_irq_unhandled(struct bcm2711_gpio_irq_s *irq,
                               unsigned int bank, bool *unhandled)
{
  if (!valid(irq))
    {
      return -ENODEV;
    }
  if (bank >= BCM2711_GPIO_IRQ_BANKS || unhandled == NULL)
    {
      return -EINVAL;
    }

  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  if (irq->fault)
    {
      spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
      return -EUCLEAN;
    }

  uint32_t status;
  uint32_t present = 0;
  int ret = irq->io.read(irq->io.context,
                         GPIO_GPEDS + bank * sizeof(uint32_t), &status);
  if (ret == 0)
    {
      present = status;
      for (unsigned int row = 0;
           ret == 0 && row < GPIO_IRQ_REGISTER_COUNT; row++)
        {
          uint32_t value;
          ret = irq->io.read(irq->io.context, register_offset(bank, row),
                             &value);
          present |= value;
        }
    }
  if (ret < 0)
    {
      irq->fault = true;
    }
  else
    {
      *unhandled = ((present & bank_mask(bank)) & ~irq->active[bank]) != 0;
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret < 0 ? -EUCLEAN : 0;
}

int bcm2711_gpio_irq_uninitialize(struct bcm2711_gpio_irq_s *irq)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(irq))
    {
      return -ENODEV;
    }
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  int ret;
  if (irq->fault)
    {
      ret = -EUCLEAN;
    }
  else if (irq->active[0] != 0 || irq->active[1] != 0)
    {
      ret = -EBUSY;
    }
  else
    {
      ret = restore_locked(irq, 0);
      if (ret == 0)
        {
          memset(irq, 0, sizeof(*irq));
        }
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}

int bcm2711_gpio_irq_recover(struct bcm2711_gpio_irq_s *irq)
{
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!valid(irq))
    {
      return -ENODEV;
    }
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  int ret;
  if (!irq->fault)
    {
      ret = -EINVAL;
    }
  else
    {
      ret = restore_locked(irq, 0);
      if (ret == 0)
        {
          memset(irq, 0, sizeof(*irq));
        }
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}
