#pragma once

struct net_driver_s;
int net_lock(void);
void net_unlock(void);
int ipv4_input(struct net_driver_s *dev);
void arp_input(struct net_driver_s *dev);
