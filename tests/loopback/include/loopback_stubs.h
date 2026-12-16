#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>

#define CONFIG_SCHED_WORKQUEUE 1
#define CONFIG_SCHED_HPWORK 1
#define CONFIG_NET_IPv4 1

struct net_driver_s
{
  int (*d_ifup)(struct net_driver_s *);
  int (*d_ifdown)(struct net_driver_s *);
  int (*d_txavail)(struct net_driver_s *);
  void *d_private;
  uint32_t d_ipaddr;
  uint32_t d_draddr;
  uint32_t d_netmask;
  unsigned int d_flags;
};

struct work_s
{
  void (*worker)(void *);
  void *arg;
};

enum net_lltype_e
{
  NET_LL_LOOPBACK
};

#define HPWORK 0
#define IFF_SET_UP(flags) ((flags) |= 1)
#define work_available(work) ((work)->worker == NULL)
#define net_ipv4addr_copy(dest, src) ((dest) = (src))

extern const uint32_t g_lo_ipv4addr;
extern const uint32_t g_lo_ipv4mask;

int netdev_register(struct net_driver_s *dev, enum net_lltype_e type);
void netdev_carrier_on(struct net_driver_s *dev);
void netdev_carrier_off(struct net_driver_s *dev);
int net_lock(void);
void net_unlock(void);
int devif_poll(struct net_driver_s *dev, void *callback);
int work_queue(int qid, struct work_s *work, void (*worker)(void *),
               void *arg, int delay);
void test_nerr(const char *format, ...);
#define nerr(...) test_nerr(__VA_ARGS__)
