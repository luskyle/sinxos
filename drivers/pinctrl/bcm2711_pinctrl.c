/****************************************************************************
 * drivers/pinctrl/bcm2711_pinctrl.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Independent BCM2711 implementation; FSEL and PUP/PDN register geometry
 * checked against Linux v6.12 drivers/pinctrl/bcm/pinctrl-bcm2835.c.
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"
#include "drivers/gpio/bcm2711_gpio_internal.h"
#include "bcm2711_pinctrl.h"

#define PIN_SET0   0x1cu
#define PIN_CLEAR0 0x28u
#define PIN_LEVEL0 0x34u
#define PIN_PULL0  0xe4u

static bool valid(struct bcm2711_pinctrl_s *controller)
{
  return controller != NULL && controller->gpio != NULL &&
         controller->gpio->pinctrl == controller;
}

static int read_state(struct bcm2711_pinctrl_s *ctl, unsigned int pin,
                        struct bcm2711_pin_state_s *state)
{
  struct bcm2711_pin_state_s result = { 0 };
  uint32_t value;
  int ret = ctl->ops.read(ctl->ops.context, (pin / 10) * 4, &value);
  if (ret == 0)
    {
      result.function = (value >> ((pin % 10) * 3)) & 7u;
      ret = ctl->ops.read(ctl->ops.context, PIN_PULL0 + (pin / 16) * 4,
                          &value);
    }
  if (ret == 0)
    {
      result.pull = (value >> ((pin % 16) * 2)) & 3u;
      if (result.pull == 3)
        {
          ret = -ENOTSUP;
        }
    }
  if (ret == 0)
    {
      *state = result;
    }
  return ret;
}

static int verify(struct bcm2711_pinctrl_s *ctl, unsigned int pin,
                    const struct bcm2711_pin_state_s *expected)
{
  struct bcm2711_pin_state_s actual;
  uint32_t level;
  int ret = read_state(ctl, pin, &actual);
  if (ret == -ENOTSUP)
    {
      /* An acquired, valid pull encoding becoming reserved is also an
       * unexpected external change, not a transient transfer failure.
       */
      ret = -EUCLEAN;
    }
  if (ret == 0 && (actual.function != expected->function ||
                   actual.pull != expected->pull))
    {
      ret = -EUCLEAN;
    }
  if (ret == 0 && expected->function == BCM2711_PIN_OUTPUT)
    {
      if (!expected->latch_known)
        {
          return -EINVAL;
        }
      ret = ctl->ops.read(ctl->ops.context, PIN_LEVEL0 + (pin / 32) * 4,
                          &level);
      if (ret == 0 &&
          ((level & (1u << (pin % 32))) != 0) != expected->latch_value)
        {
          ret = -EUCLEAN;
        }
    }
  return ret;
}

static int field_write(struct bcm2711_pinctrl_s *ctl, unsigned int offset,
                         unsigned int shift, uint32_t mask, uint32_t value)
{
  uint32_t before;
  uint32_t after;
  int ret = ctl->ops.read(ctl->ops.context, offset, &before);
  if (ret == 0)
    {
      ret = ctl->ops.write(ctl->ops.context, offset,
                            (before & ~(mask << shift)) | (value << shift));
      ctl->ops.barrier(ctl->ops.context);
    }
  if (ret == 0)
    {
      ret = ctl->ops.read(ctl->ops.context, offset, &after);
      if (ret == 0 && after !=
          ((before & ~(mask << shift)) | (value << shift)))
        {
          /* A different owner's field changed while our RMW was in flight.
           * Do not "repair" it or let an automatic rollback clear the fault.
           */
          ret = ((after ^ before) & ~(mask << shift)) != 0 ?
                -EUCLEAN : -EIO;
        }
    }
  return ret;
}

static int set_state(struct bcm2711_pinctrl_s *ctl, unsigned int pin,
                       const struct bcm2711_pin_state_s *target,
                       bool restore_latch)
{
  struct bcm2711_pin_state_s before;
  unsigned int fsel = (pin / 10) * 4;
  unsigned int shift = (pin % 10) * 3;
  int ret = read_state(ctl, pin, &before);
  if (ret == 0 && before.function != BCM2711_PIN_INPUT &&
      (before.function != target->function || before.pull != target->pull))
    {
      ret = field_write(ctl, fsel, shift, 7, BCM2711_PIN_INPUT);
      before.function = BCM2711_PIN_INPUT;
    }
  if (ret == 0 && (target->function == BCM2711_PIN_OUTPUT || restore_latch))
    {
      if (!target->latch_known)
        {
          return -EINVAL;
        }
      ret = ctl->ops.write(ctl->ops.context,
                            (target->latch_value ? PIN_SET0 : PIN_CLEAR0) +
                            (pin / 32) * 4, 1u << (pin % 32));
      ctl->ops.barrier(ctl->ops.context);
    }
  if (ret == 0 && before.pull != target->pull)
    {
      ret = field_write(ctl, PIN_PULL0 + (pin / 16) * 4,
                         (pin % 16) * 2, 3, target->pull);
    }
  if (ret == 0 && before.function != target->function)
    {
      ret = field_write(ctl, fsel, shift, 7, target->function);
    }
  if (ret == 0)
    {
      ret = verify(ctl, pin, target);
    }
  return ret;
}

static bool member(struct bcm2711_pin_lease_s *lease)
{
  struct bcm2711_pin_lease_s *item;
  if (lease == NULL || !lease->active || !valid(lease->controller))
    {
      return false;
    }
  for (item = lease->controller->leases; item != NULL; item = item->next)
    {
      if (item == lease)
        {
          return true;
        }
    }
  return false;
}

static int restore_locked(struct bcm2711_pin_lease_s *lease)
{
  unsigned int i;
  int ret = 0;
  for (i = 0; i < lease->count; i++)
    {
      const struct bcm2711_pin_config_s *original = &lease->original[i];
      /* A known latch may have been preloaded even while the pin was an
       * input/ALT. Restore it explicitly; unknown latches were never written.
       */
      int cleanup = set_state(lease->controller, original->pin,
                               &original->state, original->state.latch_known);
      if (cleanup == 0)
        {
          lease->current[i] = original->state;
        }
      else
        {
          ret = -EUCLEAN;
        }
    }
  lease->fault = ret != 0;
  return ret;
}

int bcm2711_pinctrl_initialize(struct bcm2711_pinctrl_s *ctl,
                               struct bcm2711_gpio_s *gpio,
                               const struct bcm2711_pinctrl_ops_s *ops)
{
  irqstate_t flags;
  if (ctl == NULL || gpio == NULL || gpio->base == NULL || ops == NULL ||
      ops->read == NULL || ops->write == NULL || ops->barrier == NULL ||
      ((uintptr_t)gpio->base & 3u) != 0 || gpio->size < BCM2711_PINCTRL_SIZE)
    {
      return -EINVAL;
    }
  flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  if (gpio->claimed != 0 || (gpio->pinctrl != NULL && gpio->pinctrl != ctl) ||
      ctl->leases != NULL || (ctl->gpio != NULL && ctl->gpio != gpio))
    {
      spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
      return -EBUSY;
    }
  ctl->gpio = gpio;
  ctl->ops = *ops;
  gpio->pinctrl = ctl;
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return 0;
}

int bcm2711_pinctrl_uninitialize(struct bcm2711_pinctrl_s *ctl)
{
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  int ret = 0;
  if (!valid(ctl))
    {
      ret = -ENODEV;
    }
  else if (ctl->leases != NULL || ctl->gpio->claimed != 0)
    {
      ret = -EBUSY;
    }
  else
    {
      ctl->gpio->pinctrl = NULL;
      memset(ctl, 0, sizeof(*ctl));
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}

int bcm2711_pinctrl_read(struct bcm2711_pinctrl_s *ctl, unsigned int pin,
                         struct bcm2711_pin_state_s *state)
{
  irqstate_t flags;
  int ret;
  if (!valid(ctl) || state == NULL || pin >= BCM2711_PIN_COUNT)
    {
      return -EINVAL;
    }
  flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  ret = read_state(ctl, pin, state);
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}

int bcm2711_pinctrl_acquire(struct bcm2711_pinctrl_s *ctl,
                            struct bcm2711_pin_lease_s *lease,
                            const struct bcm2711_pin_config_s *expected,
                            unsigned int count)
{
  irqstate_t flags;
  uint64_t mask = 0;
  unsigned int i;
  int ret = 0;
  if (!valid(ctl) || lease == NULL || expected == NULL ||
      count == 0 || count > BCM2711_PIN_COUNT)
    {
      return -EINVAL;
    }
  for (i = 0; i < count; i++)
    {
      unsigned int pin = expected[i].pin;
      if (pin >= BCM2711_PIN_COUNT || expected[i].state.function > 7 ||
          expected[i].state.pull > 2 ||
          (expected[i].state.function == BCM2711_PIN_OUTPUT &&
           !expected[i].state.latch_known) ||
          (mask & (UINT64_C(1) << pin)) != 0)
        {
          return -EINVAL;
        }
      mask |= UINT64_C(1) << pin;
    }
  flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  if (lease->active || lease->controller != NULL ||
      ((ctl->gpio->claimed | ctl->gpio->reserved) & mask) != 0)
    {
      ret = -EBUSY;
    }
  for (i = 0; ret == 0 && i < count; i++)
    {
      ret = verify(ctl, expected[i].pin, &expected[i].state);
    }
  if (ret == 0)
    {
      memset(lease, 0, sizeof(*lease));
      lease->controller = ctl;
      lease->next = ctl->leases;
      lease->mask = mask;
      lease->count = count;
      lease->active = true;
      for (i = 0; i < count; i++)
        {
          lease->original[i] = expected[i];
          lease->current[i] = expected[i].state;
        }
      ctl->gpio->claimed |= mask;
      ctl->leases = lease;
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}

int bcm2711_pinctrl_apply(struct bcm2711_pin_lease_s *lease,
                          const struct bcm2711_pin_config_s *desired,
                          unsigned int count)
{
  irqstate_t flags;
  unsigned int i;
  bool touched = false;
  bool uncertain = false;
  int ret = 0;
  if (lease == NULL || desired == NULL)
    {
      return -EINVAL;
    }
  flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  if (!member(lease))
    {
      ret = -ENOENT;
    }
  else if (lease->fault)
    {
      ret = -EUCLEAN;
    }
  else if (count != lease->count)
    {
      ret = -EINVAL;
    }
  for (i = 0; ret == 0 && i < count; i++)
    {
      if (desired[i].pin != lease->original[i].pin ||
          desired[i].state.function > 7 || desired[i].state.pull > 2 ||
          (desired[i].state.function == BCM2711_PIN_OUTPUT &&
           (!lease->original[i].state.latch_known ||
            !desired[i].state.latch_known)))
        {
          ret = -EINVAL;
        }
    }
  for (i = 0; ret == 0 && i < count; i++)
    {
      ret = verify(lease->controller, lease->original[i].pin,
                     &lease->current[i]);
      lease->fault |= ret == -EUCLEAN;
    }
  for (i = 0; ret == 0 && i < count; i++)
    {
      struct bcm2711_pin_state_s target = desired[i].state;
      target.latch_known = lease->original[i].state.latch_known;
      if (target.function != BCM2711_PIN_OUTPUT)
        {
          target.latch_value = lease->current[i].latch_value;
        }
      touched = true;
      ret = set_state(lease->controller, desired[i].pin, &target, false);
      if (ret == 0)
        {
          lease->current[i] = target;
        }
    }
  uncertain = ret == -EUCLEAN && touched;
  if (ret < 0 && touched && restore_locked(lease) < 0)
    {
      ret = -EUCLEAN;
    }
  if (uncertain)
    {
      lease->fault = true;
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}

int bcm2711_pinctrl_output(struct bcm2711_pin_lease_s *lease,
                           unsigned int pin, bool value)
{
  irqstate_t flags;
  unsigned int i;
  int ret;
  flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  if (!member(lease))
    {
      ret = -ENOENT;
    }
  else if (lease->fault)
    {
      ret = -EUCLEAN;
    }
  else
    {
      ret = -EINVAL;
      for (i = 0; i < lease->count; i++)
        {
          if (lease->original[i].pin == pin)
            {
              ret = 0;
              break;
            }
        }
    }
  if (ret == 0 && lease->current[i].function != BCM2711_PIN_OUTPUT)
    {
      ret = -ENOTSUP;
    }
  if (ret == 0 && !lease->current[i].latch_known)
    {
      ret = -EINVAL;
    }
  if (ret == 0)
    {
      struct bcm2711_pin_state_s target = lease->current[i];
      ret = verify(lease->controller, pin, &target);
      if (ret == -EUCLEAN)
        {
          lease->fault = true;
        }
      else if (ret > 0)
        {
          ret = -EIO;
        }
      if (ret == 0 && target.latch_value != value)
        {
          unsigned int offset = (value ? PIN_SET0 : PIN_CLEAR0) +
                                (pin / 32) * 4;
          target.latch_value = value;
          ret = lease->controller->ops.write(
            lease->controller->ops.context, offset, 1u << (pin % 32));
          /* A failed write may still have landed; order it before any fault
           * handling or later explicit restore read/write.
           */
          lease->controller->ops.barrier(lease->controller->ops.context);
          if (ret > 0)
            {
              ret = -EIO;
            }
          if (ret == 0)
            {
              ret = verify(lease->controller, pin, &target);
            }
          if (ret != 0)
            {
              /* The bit write may have landed even when a callback or
               * verification failed. Never infer or publish a pending
               * output value; owner repair and explicit restore are needed.
               */
              lease->fault = true;
              ret = -EUCLEAN;
            }
        }
      if (ret == 0)
        {
          lease->current[i] = target;
        }
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}

int bcm2711_pinctrl_check(struct bcm2711_pin_lease_s *lease)
{
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  unsigned int i;
  int ret = !member(lease) ? -ENOENT : lease->fault ? -EUCLEAN : 0;
  for (i = 0; ret == 0 && i < lease->count; i++)
    {
      ret = verify(lease->controller, lease->original[i].pin,
                     &lease->current[i]);
      lease->fault |= ret == -EUCLEAN;
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}

int bcm2711_pinctrl_restore(struct bcm2711_pin_lease_s *lease)
{
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  int ret = member(lease) ? restore_locked(lease) : -ENOENT;
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}

int bcm2711_pinctrl_release(struct bcm2711_pin_lease_s *lease)
{
  struct bcm2711_pin_lease_s **link;
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  unsigned int i;
  int ret = 0;
  if (!member(lease))
    {
      ret = -ENOENT;
    }
  else if (lease->fault)
    {
      ret = -EUCLEAN;
    }
  for (i = 0; ret == 0 && i < lease->count; i++)
    {
      const struct bcm2711_pin_state_s *original = &lease->original[i].state;
      if (lease->current[i].function != original->function ||
          lease->current[i].pull != original->pull ||
          (original->latch_known &&
           lease->current[i].latch_value != original->latch_value))
        {
          ret = -EBUSY;
          break;
        }
      ret = verify(lease->controller, lease->original[i].pin, original);
      lease->fault |= ret == -EUCLEAN;
    }
  if (ret == 0)
    {
      for (link = &lease->controller->leases; *link != lease;
           link = &(*link)->next)
        {
        }
      *link = lease->next;
      lease->controller->gpio->claimed &= ~lease->mask;
      memset(lease, 0, sizeof(*lease));
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}
