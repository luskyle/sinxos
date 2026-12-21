/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_gpio_event.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "raspi4b_gpio_irq.h"

#define RASPI4B_GPIO_EVENT_CAPACITY 32u

struct raspi4b_gpio_event_s
{
  unsigned int pin;
  uint64_t sequence;
  bool high;
};

struct raspi4b_gpio_event_queue_s
{
  struct raspi4b_gpio_event_queue_s *identity;
  struct raspi4b_gpio_irq_s *irq;
  uint64_t watched[2];
  uint64_t sequence;
  uint64_t dropped;
  struct raspi4b_gpio_event_s events[RASPI4B_GPIO_EVENT_CAPACITY];
  unsigned int head;
  unsigned int count;
  bool ready;
};

/* Attach the event queue to one initialized, resident board GPIO IRQ route.
 * No callback, GIC change or hardware access occurs during initialization. */
int raspi4b_gpio_event_initialize(
  struct raspi4b_gpio_event_queue_s *queue,
  struct raspi4b_gpio_irq_s *irq);

/* Watch/unwatch one owned pin through the board route.  The ISR places a
 * bounded event and never calls consumers or blocks.  A full queue drops the
 * newest event and advances dropped/sequence without corrupting queued order. */
int raspi4b_gpio_event_watch(
  struct raspi4b_gpio_event_queue_s *queue, unsigned int pin,
  enum bcm2711_gpio_irq_trigger_e trigger);
int raspi4b_gpio_event_unwatch(struct raspi4b_gpio_event_queue_s *queue,
                               unsigned int pin);
int raspi4b_gpio_event_drain(struct raspi4b_gpio_event_queue_s *queue,
                             struct raspi4b_gpio_event_s *event);
int raspi4b_gpio_event_status(const struct raspi4b_gpio_event_queue_s *queue,
                              unsigned int *pending, uint64_t *dropped,
                              uint64_t *sequence);

/* Attempt to unwatch every watched pin even after an individual failure.
 * Successful detaches are retained; a failed pin remains marked and retryable.
 * The caller-owned GPIO IRQ route is not closed or recovered here. */
int raspi4b_gpio_event_close(struct raspi4b_gpio_event_queue_s *queue);
