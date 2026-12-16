#include <assert.h>
#include <stdio.h>
#include "loopback_stubs.h"

#include "../../drivers/net/loopback.c"

const uint32_t g_lo_ipv4addr = 0x7f000001;
const uint32_t g_lo_ipv4mask = 0xff000000;
static int register_result;
static int register_calls;
static int queue_result;
static int queue_calls;
static int lock_result;
static int locks;
static int unlocks;
static int polls;
static int more_polls;
static int errors;
static bool carrier;

int netdev_register(struct net_driver_s *dev, enum net_lltype_e type)
{
  assert(dev != NULL && type == NET_LL_LOOPBACK);
  register_calls++;
  return register_result;
}

void netdev_carrier_on(struct net_driver_s *dev)
{
  assert(dev != NULL);
  carrier = true;
}

void netdev_carrier_off(struct net_driver_s *dev)
{
  assert(dev != NULL);
  carrier = false;
}

int net_lock(void)
{
  locks++;
  return lock_result;
}

void net_unlock(void)
{
  unlocks++;
}

int devif_poll(struct net_driver_s *dev, void *callback)
{
  assert(dev == &g_loopback.dev && callback == NULL);
  polls++;
  return more_polls-- > 0;
}

int work_queue(int qid, struct work_s *work, void (*worker)(void *),
               void *arg, int delay)
{
  assert(qid == HPWORK && delay == 0);
  queue_calls++;
  if (queue_result < 0)
    {
      return queue_result;
    }

  work->worker = worker;
  work->arg = arg;
  return 0;
}

void test_nerr(const char *format, ...)
{
  assert(format != NULL);
  errors++;
}

static void run_work(void)
{
  void (*worker)(void *) = g_loopback.work.worker;
  void *arg = g_loopback.work.arg;

  assert(worker != NULL);
  g_loopback.work.worker = NULL;
  worker(arg);
}

int main(void)
{
  struct net_driver_s *dev = &g_loopback.dev;

  register_result = -ENOMEM;
  assert(localhost_initialize() == -ENOMEM);
  assert(!g_loopback_initialized && register_calls == 1);
  register_result = 0;
  assert(localhost_initialize() == 0);
  assert(register_calls == 2 && carrier && g_loopback.up);
  assert(dev->d_private == &g_loopback && (dev->d_flags & 1) != 0);
  assert(dev->d_ipaddr == g_lo_ipv4addr && dev->d_draddr == g_lo_ipv4addr);
  assert(dev->d_netmask == g_lo_ipv4mask);
  assert(localhost_initialize() == -EALREADY && register_calls == 2);

  queue_result = -EBUSY;
  assert(dev->d_txavail(dev) == -EBUSY && errors == 1);
  queue_result = 0;
  assert(dev->d_txavail(dev) == 0);
  assert(dev->d_txavail(dev) == 0 && queue_calls == 2);
  lock_result = -EINTR;
  run_work();
  assert(locks == 1 && unlocks == 0 && polls == 0 && errors == 2);

  lock_result = 0;
  assert(dev->d_ifdown(dev) == 0 && !carrier && !g_loopback.up);
  assert(dev->d_txavail(dev) == 0);
  run_work();
  assert(locks == 2 && unlocks == 1 && polls == 0);
  assert(dev->d_ifup(dev) == 0 && carrier && g_loopback.up);
  more_polls = 2;
  assert(dev->d_txavail(dev) == 0);
  run_work();
  assert(locks == 3 && unlocks == 2 && polls == 3);

  puts("Loopback driver error paths passed.");
  return 0;
}
