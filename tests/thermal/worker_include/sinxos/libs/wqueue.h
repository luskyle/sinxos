#pragma once

#include <stddef.h>

struct kwork_wqueue_s;

struct work_s
{
  void (*worker)(void *);
  void *arg;
};

#define work_available(work) ((work)->worker == NULL)

struct kwork_wqueue_s *work_queue_create(const char *name, int priority,
                                        void *stack, int size, int threads);
int work_queue_free(struct kwork_wqueue_s *queue);
int work_queue_wq(struct kwork_wqueue_s *queue, struct work_s *work,
                  void (*worker)(void *), void *argument,
                  unsigned long delay);
int work_cancel_sync_wq(struct kwork_wqueue_s *queue, struct work_s *work);
