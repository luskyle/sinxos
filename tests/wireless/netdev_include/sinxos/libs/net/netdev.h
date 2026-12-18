#pragma once
#include <stdint.h>

#define NET_LL_IEEE80211 11
struct net_driver_s
{
  unsigned char *d_buf;
  unsigned int d_len;
  int (*d_ifup)(struct net_driver_s *);
  int (*d_ifdown)(struct net_driver_s *);
  int (*d_txavail)(struct net_driver_s *);
  void *d_private;
  struct
  {
    struct
    {
      unsigned char ether_addr_octet[6];
    } ether;
  } d_mac;
};

int netdev_register(struct net_driver_s *dev, int type);
int netdev_unregister(struct net_driver_s *dev);
void netdev_carrier_on(struct net_driver_s *dev);
void netdev_carrier_off(struct net_driver_s *dev);
int devif_poll(struct net_driver_s *dev, int (*callback)(struct net_driver_s *));
