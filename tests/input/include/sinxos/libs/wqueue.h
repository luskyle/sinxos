/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include "test_kernel.h"
struct kwork_wqueue_s;
struct work_s { void (*worker)(void *);void *arg; };
#define work_available(w) ((w)->worker==NULL)
struct kwork_wqueue_s *work_queue_create(const char *,int,void *,int,int);
int work_queue_free(struct kwork_wqueue_s *);
int work_queue_wq(struct kwork_wqueue_s *,struct work_s *,void (*)(void *),void *,unsigned long);
int work_cancel_sync_wq(struct kwork_wqueue_s *,struct work_s *);
