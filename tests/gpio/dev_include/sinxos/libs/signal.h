/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include "sinxos/sys/types.h"

#define MAX_SIGNO 63
#define SIGEV_SIGNAL 1
#define SI_QUEUE 1

union sigval
{
  int sival_int;
  void *sival_ptr;
};

struct sigevent
{
  unsigned char sigev_notify;
  unsigned char sigev_signo;
  union sigval sigev_value;
};

struct sigwork_s
{
  int unused;
};

#define sigwork_init(work) ((void)(work))

int nxsig_notification(pid_t pid, struct sigevent *event, int code,
                       struct sigwork_s *work);
