/****************************************************************************
 * drivers/media/bcm2835_unicam_irq_capture.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"

#include "bcm2835_unicam_irq_capture.h"

#define UNICAM_IRQ_FRAME_EVENTS \
  (BCM2835_UNICAM_IRQ_FE | BCM2835_UNICAM_IRQ_IBOB)

int bcm2835_unicam_irq_wait_frame(
  struct bcm2835_unicam_irq_s *irq,
  struct bcm2835_unicam_device_s *device,
  unsigned int poll_limit, struct bcm2835_unicam_frame_s *frame)
{
  unsigned int poll;
  uint32_t events;
  int ret;

  if (irq == NULL || device == NULL || frame == NULL || poll_limit == 0 ||
      irq->identity != irq || !irq->ready || !irq->active ||
      device->identity != device || !device->ready || !device->active ||
      !device->prepared || !device->core_initialized ||
      device->core.identity != &device->core || !device->core.active ||
      !device->core.owned || irq->mmio != device->core_ops ||
      irq->mmio_context != device->core_context ||
      irq->base != device->base ||
      (irq->event_mask & UNICAM_IRQ_FRAME_EVENTS) == 0)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (irq->fault || device->fault)
    {
      return -EUCLEAN;
    }

  for (poll = 1; poll <= poll_limit; poll++)
    {
      events = bcm2835_unicam_irq_take(irq, UNICAM_IRQ_FRAME_EVENTS);
      if (events != 0)
        {
          ret = bcm2835_unicam_device_complete_frame(device, frame);
          if (ret != -EAGAIN)
            {
              return ret;
            }
        }
      if (irq->fault || device->fault)
        {
          return -EUCLEAN;
        }
      if (poll != poll_limit && irq->mmio->relax != NULL)
        {
          irq->mmio->relax(irq->mmio_context);
        }
    }
  return -ETIMEDOUT;
}
