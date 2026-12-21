#pragma once

#include <stdbool.h>
#include <stdint.h>

#define POLLIN       (0x01u)
#define POLLRDNORM   (0x01u)
#define POLLRDBAND   (0x01u)
#define POLLPRI      (0x02u)
#define POLLOUT      (0x04u)
#define POLLWRNORM   (0x04u)
#define POLLWRBAND   (0x04u)
#define POLLERR      (0x08u)
#define POLLHUP      (0x10u)
#define POLLNVAL     (0x20u)

typedef uint32_t pollevent_t;

struct pollfd
{
  int fd;
  pollevent_t events;
  pollevent_t revents;
  void *arg;
  void (*cb)(struct pollfd *fds);
  void *priv;
};

void poll_notify(struct pollfd **fds, int count, pollevent_t events);
