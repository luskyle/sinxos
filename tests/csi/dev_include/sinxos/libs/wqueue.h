#pragma once

#include <stddef.h>

#define HPWORK 0

typedef void (*worker_t)(void *);

struct work_s
{
  worker_t worker;
  void *arg;
};

#define work_available(work) ((work)->worker == NULL)

int work_queue(int qid, struct work_s *work, worker_t worker, void *argument,
               unsigned long delay);
int work_cancel_sync(int qid, struct work_s *work);
