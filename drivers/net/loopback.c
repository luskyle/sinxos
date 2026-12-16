/****************************************************************************
 * drivers/net/loopback.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.  The
 * ASF licenses this file to you under the Apache License, Version 2.0 (the
 * "License"); you may not use this file except in compliance with the
 * License.  You may obtain a copy of the License at
 *
 *   http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.  See the
 * License for the specific language governing permissions and limitations
 * under the License.
 *
 ****************************************************************************/

/* Adapted from Apache NuttX drivers/net/loopback.c at
 * 5f6ac1eac1b062e39b8a1ac3855ceef975f5fa38.
 */

#include "sinxos-conf.h"
#include "sinxos/debug.h"
#include "sinxos/errno.h"
#include "sinxos/stdbool.h"
#include "sinxos/string.h"
#include "sinxos/libs/net/ip.h"
#include "sinxos/libs/net/loopback.h"
#include "sinxos/libs/net/net.h"
#include "sinxos/libs/net/netdev.h"
#include "sinxos/libs/wqueue.h"

#if !defined(CONFIG_SCHED_WORKQUEUE) || !defined(CONFIG_SCHED_HPWORK) || \
    defined(CONFIG_SMP) || defined(CONFIG_NET_MCASTGROUP)
#  error "Loopback requires a single-core high-priority work queue without multicast"
#endif

struct loopback_driver_s
{
  bool up;
  struct work_s work;
  struct net_driver_s dev;
};

static struct loopback_driver_s g_loopback;
static bool g_loopback_initialized;

static int loopback_ifup(struct net_driver_s *dev)
{
  struct loopback_driver_s *priv = dev->d_private;

  priv->up = true;
  netdev_carrier_on(dev);
  return 0;
}

static int loopback_ifdown(struct net_driver_s *dev)
{
  struct loopback_driver_s *priv = dev->d_private;

  netdev_carrier_off(dev);
  priv->up = false;
  return 0;
}

static void loopback_poll(void *arg)
{
  struct loopback_driver_s *priv = arg;

  int ret = net_lock();

  if (ret < 0)
    {
      nerr("ERROR: Loopback network lock failed: %d\n", ret);
      return;
    }

  if (priv->up)
    {
      while (devif_poll(&priv->dev, NULL))
        {
        }
    }

  net_unlock();
}

static int loopback_txavail(struct net_driver_s *dev)
{
  struct loopback_driver_s *priv = dev->d_private;
  int ret;

  if (work_available(&priv->work))
    {
      ret = work_queue(HPWORK, &priv->work, loopback_poll, priv, 0);
      if (ret < 0)
        {
          nerr("ERROR: Loopback queue failed: %d\n", ret);
        }

      return ret;
    }

  return 0;
}

int localhost_initialize(void)
{
  struct loopback_driver_s *priv = &g_loopback;
  int ret;

  if (g_loopback_initialized)
    {
      return -EALREADY;
    }

  memset(priv, 0, sizeof(*priv));
  priv->dev.d_ifup = loopback_ifup;
  priv->dev.d_ifdown = loopback_ifdown;
  priv->dev.d_txavail = loopback_txavail;
  priv->dev.d_private = priv;
  ret = netdev_register(&priv->dev, NET_LL_LOOPBACK);
  if (ret < 0)
    {
      return ret;
    }

  g_loopback_initialized = true;
#ifdef CONFIG_NET_IPv4
  net_ipv4addr_copy(priv->dev.d_ipaddr, g_lo_ipv4addr);
  net_ipv4addr_copy(priv->dev.d_draddr, g_lo_ipv4addr);
  net_ipv4addr_copy(priv->dev.d_netmask, g_lo_ipv4mask);
#endif
#ifdef CONFIG_NET_IPv6
  net_ipv6addr_copy(priv->dev.d_ipv6addr, g_lo_ipv6addr);
  net_ipv6addr_copy(priv->dev.d_ipv6draddr, g_lo_ipv6addr);
  net_ipv6addr_copy(priv->dev.d_ipv6netmask, g_lo_ipv6mask);
#endif

  IFF_SET_UP(priv->dev.d_flags);
  return loopback_ifup(&priv->dev);
}
