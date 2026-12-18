#pragma once
#include <stddef.h>
typedef void (*worker_t)(void *);
struct work_s
{
  worker_t worker;
  void *arg;
};
struct kwork_wqueue_s;
#define work_available(work) ((work)->worker == NULL)
struct kwork_wqueue_s *work_queue_create(const char *name, int priority,
                                         void *stack_addr, int stack_size,
                                         int nthreads);
int work_queue_free(struct kwork_wqueue_s *queue);
int work_queue_wq(struct kwork_wqueue_s *queue, struct work_s *work,
                   worker_t worker, void *arg, unsigned long delay);
int work_cancel_sync_wq(struct kwork_wqueue_s *queue, struct work_s *work);
