/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_event.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/spinlock.h"
#include "sinxos/string.h"

#include "drivers/gpio/bcm2711_gpio_internal.h"
#include "raspi4b_gpio_event.h"

static bool valid(const struct raspi4b_gpio_event_queue_s *queue)
{
  return queue != NULL && queue->identity == queue && queue->ready;
}

static void event_callback(void *argument, unsigned int pin, bool high)
{
  struct raspi4b_gpio_event_queue_s *queue = argument;
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  if (valid(queue))
    {
      queue->sequence++;
      if (queue->count == RASPI4B_GPIO_EVENT_CAPACITY)
        {
          queue->dropped++;
        }
      else
        {
          unsigned int tail =
            (queue->head + queue->count) % RASPI4B_GPIO_EVENT_CAPACITY;
          queue->events[tail].pin = pin;
          queue->events[tail].high = high;
          queue->events[tail].sequence = queue->sequence;
          queue->count++;
        }
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
}

int raspi4b_gpio_event_initialize(
  struct raspi4b_gpio_event_queue_s *queue,
  struct raspi4b_gpio_irq_s *irq)
{
  if (queue == NULL || irq == NULL || irq->identity != irq || !irq->ready)
    {
      return -EINVAL;
    }
  if (queue->identity != NULL)
    {
      return -EBUSY;
    }
  memset(queue, 0, sizeof(*queue));
  queue->identity = queue;
  queue->irq = irq;
  queue->ready = true;
  return 0;
}

int raspi4b_gpio_event_watch(
  struct raspi4b_gpio_event_queue_s *queue, unsigned int pin,
  enum bcm2711_gpio_irq_trigger_e trigger)
{
  if (!valid(queue))
    {
      return -ENODEV;
    }
  if (pin >= BCM2711_GPIO_IRQ_PINS)
    {
      return -EINVAL;
    }
  int ret = raspi4b_gpio_irq_attach(queue->irq, pin, trigger,
                                    event_callback, queue);
  if (ret == 0)
    {
      irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
      queue->watched[pin / 32u] |= UINT64_C(1) << (pin % 32u);
      spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
    }
  return ret;
}

int raspi4b_gpio_event_unwatch(struct raspi4b_gpio_event_queue_s *queue,
                               unsigned int pin)
{
  if (!valid(queue))
    {
      return -ENODEV;
    }
  if (pin >= BCM2711_GPIO_IRQ_PINS)
    {
      return -EINVAL;
    }
  int ret = raspi4b_gpio_irq_detach(queue->irq, pin);
  if (ret == 0)
    {
      irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
      queue->watched[pin / 32u] &= ~(UINT64_C(1) << (pin % 32u));
      spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
    }
  return ret;
}

int raspi4b_gpio_event_drain(struct raspi4b_gpio_event_queue_s *queue,
                             struct raspi4b_gpio_event_s *event)
{
  if (!valid(queue) || event == NULL)
    {
      return -EINVAL;
    }
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  int ret = 0;
  if (queue->count != 0)
    {
      *event = queue->events[queue->head];
      queue->head = (queue->head + 1u) % RASPI4B_GPIO_EVENT_CAPACITY;
      queue->count--;
      ret = 1;
    }
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return ret;
}

int raspi4b_gpio_event_status(const struct raspi4b_gpio_event_queue_s *queue,
                              unsigned int *pending, uint64_t *dropped,
                              uint64_t *sequence)
{
  if (!valid(queue) || pending == NULL || dropped == NULL || sequence == NULL)
    {
      return -EINVAL;
    }
  irqstate_t flags = spin_lock_irqsave(&g_bcm2711_gpio_lock);
  *pending = queue->count;
  *dropped = queue->dropped;
  *sequence = queue->sequence;
  spin_unlock_irqrestore(&g_bcm2711_gpio_lock, flags);
  return 0;
}

int raspi4b_gpio_event_close(struct raspi4b_gpio_event_queue_s *queue)
{
  if (!valid(queue))
    {
      return -ENODEV;
    }
  int error = 0;
  for (unsigned int bank = 0; bank < 2u; bank++)
    {
      uint64_t bits = queue->watched[bank];
      for (unsigned int bit = 0; bit < 32u && bits != 0; bit++, bits >>= 1)
        {
          if ((bits & 1u) == 0)
            {
              continue;
            }
          int ret = raspi4b_gpio_event_unwatch(queue, bank * 32u + bit);
          if (ret < 0 && error == 0)
            {
              error = ret;
            }
        }
    }
  if (error < 0)
    {
      return error;
    }
  memset(queue, 0, sizeof(*queue));
  return 0;
}
