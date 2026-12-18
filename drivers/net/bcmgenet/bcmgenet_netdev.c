/****************************************************************************
 * drivers/net/bcmgenet/bcmgenet_netdev.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * SinxOS network adapter for the independently maintained GENET v5 ring-16
 * API. Uses the inherited NuttX netdev/flat-buffer and work-queue interfaces.
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/arch/arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/net/net.h"
#include "sinxos/libs/net/netdev.h"
#include "sinxos/libs/wqueue.h"
#include "sinxos/stdbool.h"
#include "sinxos/string.h"

#include "bcmgenet_dma.h"
#include "bcmgenet_mac.h"
#include "bcmgenet_netdev.h"
#include "bcmgenet_regs.h"

#if !defined(CONFIG_NET_IPv4) || !defined(CONFIG_NET_ARP) || \
    !defined(CONFIG_SCHED_HPWORK) || defined(CONFIG_SMP) || \
    defined(CONFIG_NET_IPv6) || defined(CONFIG_NET_MCASTGROUP) || \
    CONFIG_NET_ETH_PKTSIZE > BCMGENET_DMA_MAX_FRAME
#  error "GENET netdev requires single-core IPv4/ARP/HPWORK without multicast"
#endif

#define GENET_NETDEV_BUDGET        32u
#define GENET_NETDEV_TX_TIMEOUT_US 20000u
#define GENET_NETDEV_MIN_FRAME     60u

struct bcmgenet_netdev_s
{
  struct bcmgenet_netdev_config_s config;
  struct bcmgenet_dma_ring16_s ring;
  struct net_driver_s dev;
  struct work_s rx_work;
  struct work_s tx_work;
  struct bcmgenet_netdev_stats_s stats;
  unsigned char packet[BCMGENET_DMA_MAX_FRAME] __attribute__((aligned(64)));
  bool registered;
  bool up;
};

static struct bcmgenet_netdev_s g_genet_netdev;

static void genet_receive_work(void *arg);

static void genet_irq_fault(struct bcmgenet_netdev_s *priv, int error)
{
  priv->stats.fault = error;
  (void)bcmgenet_dma_irq_configure(priv->config.base, 0);
  up_disable_irq(priv->config.irq);
}

static void genet_fault(struct bcmgenet_netdev_s *priv, int error)
{
  genet_irq_fault(priv, error);
  netdev_carrier_off(&priv->dev);
}

static int genet_transmit(struct net_driver_s *dev)
{
  struct bcmgenet_netdev_s *priv = dev->d_private;
  unsigned int length = dev->d_len;
  int ret;

  if (length == 0)
    {
      return 0;
    }

  if (!priv->up || priv->stats.fault != 0)
    {
      dev->d_len = 0;
      return -ENETDOWN;
    }

  if (length > sizeof(priv->packet))
    {
      dev->d_len = 0;
      priv->stats.dropped++;
      return -EMSGSIZE;
    }

  if (length < GENET_NETDEV_MIN_FRAME)
    {
      memset(dev->d_buf + length, 0, GENET_NETDEV_MIN_FRAME - length);
      length = GENET_NETDEV_MIN_FRAME;
    }

  ret = bcmgenet_dma_ring16_send(&priv->ring, dev->d_buf, length,
                                 GENET_NETDEV_TX_TIMEOUT_US);
  dev->d_len = 0;
  if (ret < 0)
    {
      genet_fault(priv, ret);
      return ret;
    }

  priv->stats.tx_packets++;
  return 0;
}

static int genet_txpoll(struct net_driver_s *dev)
{
  return genet_transmit(dev) < 0 ? 1 : 0;
}

static void genet_transmit_work(void *arg)
{
  struct bcmgenet_netdev_s *priv = arg;
  int ret;

  ret = net_lock();
  if (ret < 0)
    {
      genet_irq_fault(priv, ret);
      return;
    }

  if (priv->up && priv->stats.fault == 0)
    {
      (void)devif_poll(&priv->dev, genet_txpoll);
    }

  net_unlock();
}

static int genet_txavail(struct net_driver_s *dev)
{
  struct bcmgenet_netdev_s *priv = dev->d_private;
  int ret;

  if (!priv->up || priv->stats.fault != 0)
    {
      return -ENETDOWN;
    }

  if (work_available(&priv->tx_work))
    {
      ret = work_queue(HPWORK, &priv->tx_work, genet_transmit_work, priv, 0);
      if (ret < 0)
        {
          genet_fault(priv, ret);
        }

      return ret;
    }

  return 0;
}

static int genet_interrupt(int irq, void *context, void *arg)
{
  struct bcmgenet_netdev_s *priv = arg;
  uint32_t pending;
  int ret;

  (void)irq;
  (void)context;
  ret = bcmgenet_dma_irq_acknowledge(priv->config.base, &pending);
  if (ret < 0)
    {
      genet_irq_fault(priv, ret);
      return 0;
    }

  if ((pending & BCMGENET_IRQ_RXDMA_DONE) != 0)
    {
      priv->stats.irq_rx++;
    }

  if ((pending & BCMGENET_IRQ_TXDMA_DONE) != 0)
    {
      priv->stats.irq_tx++;
    }

  if (pending == 0 || !priv->up || priv->stats.fault != 0)
    {
      return 0;
    }

  ret = bcmgenet_dma_irq_configure(priv->config.base, 0);
  if (ret == 0 && work_available(&priv->rx_work))
    {
      ret = work_queue(HPWORK, &priv->rx_work, genet_receive_work, priv, 0);
    }

  if (ret < 0)
    {
      genet_irq_fault(priv, ret);
    }

  return 0;
}

static void genet_receive_work(void *arg)
{
  struct bcmgenet_netdev_s *priv = arg;
  struct net_driver_s *dev = &priv->dev;
  const unsigned char *frame;
  unsigned int length;
  unsigned int count;
  int ret;

  ret = net_lock();
  if (ret < 0)
    {
      genet_irq_fault(priv, ret);
      return;
    }

  if (!priv->up || priv->stats.fault != 0)
    {
      net_unlock();
      return;
    }

  for (count = 0; count < GENET_NETDEV_BUDGET; count++)
    {
      ret = bcmgenet_dma_ring16_receive(&priv->ring, &frame, &length, 1u);
      if (ret == -ETIMEDOUT)
        {
          break;
        }

      if (ret == -EBADMSG)
        {
          ret = bcmgenet_dma_ring16_consume(&priv->ring);
          if (ret < 0)
            {
              genet_fault(priv, ret);
              break;
            }

          priv->stats.dropped++;
          continue;
        }

      if (ret < 0)
        {
          genet_fault(priv, ret);
          break;
        }

      if (length >= 14u && length <= sizeof(priv->packet))
        {
          memcpy(priv->packet, frame, length);
        }

      ret = bcmgenet_dma_ring16_consume(&priv->ring);
      if (ret < 0)
        {
          genet_fault(priv, ret);
          break;
        }

      if (length < 14u || length > sizeof(priv->packet))
        {
          priv->stats.dropped++;
          continue;
        }

      priv->stats.rx_packets++;
      dev->d_len = length;
      if (priv->packet[12] == 0x08 && priv->packet[13] == 0x00)
        {
          ret = ipv4_input(dev);
          if (ret < 0)
            {
              dev->d_len = 0;
              priv->stats.dropped++;
            }
        }
      else if (priv->packet[12] == 0x08 && priv->packet[13] == 0x06)
        {
          arp_input(dev);
        }
      else
        {
          dev->d_len = 0;
          priv->stats.dropped++;
        }

      if (genet_transmit(dev) < 0)
        {
          break;
        }
    }

  if (priv->up && priv->stats.fault == 0)
    {
      if (count == GENET_NETDEV_BUDGET)
        {
          /* A single acknowledged interrupt may cover more than one batch.
           * Keep IRQs masked and continue even without a new completion.
           * HPWORK removes the current work before invoking its callback.
           */

          priv->stats.rx_requeues++;
          ret = work_queue(HPWORK, &priv->rx_work, genet_receive_work,
                             priv, 0);
        }
      else
        {
          /* Do not clear completions accumulated while IRQs were masked. */

          ret = bcmgenet_dma_irq_configure(priv->config.base, 1);
        }

      if (ret < 0)
        {
          genet_fault(priv, ret);
        }
    }

  net_unlock();
}

static int genet_ifdown(struct net_driver_s *dev)
{
  struct bcmgenet_netdev_s *priv = dev->d_private;
  int masked;
  int ret;

  priv->up = false;
  masked = bcmgenet_dma_irq_configure(priv->config.base, 0);
  up_disable_irq(priv->config.irq);
  (void)work_cancel(HPWORK, &priv->rx_work);
  (void)work_cancel(HPWORK, &priv->tx_work);
  ret = bcmgenet_dma_stop(priv->config.base);
  if (ret == 0)
    {
      priv->ring.started = 0;
    }

  netdev_carrier_off(dev);
  return ret < 0 ? ret : masked;
}

static int genet_ifup(struct net_driver_s *dev)
{
  struct bcmgenet_netdev_s *priv = dev->d_private;
  struct bcmgenet_mac_link_snapshot_s link_snapshot;
  struct bcmgenet_mac_snapshot_s mac_snapshot;
  struct bcmgenet_rgmii_snapshot_s rgmii_snapshot;
  struct bcmgenet_mac_traffic_snapshot_s traffic_snapshot;
  unsigned int speed;
  unsigned int full;
  int ret;

  if (priv->up)
    {
      return -EBUSY;
    }

  ret = priv->config.link(priv->config.arg, &speed, &full);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_dma_prepare_umac(priv->config.base);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_mac_link_set(priv->config.base, speed, full, &link_snapshot);
  if (ret == 0)
    {
      ret = bcmgenet_mac_set(priv->config.base, priv->config.mac,
                             &mac_snapshot);
    }

  if (ret == 0)
    {
      ret = bcmgenet_rgmii_rxid_set(priv->config.base, &rgmii_snapshot);
    }

  if (ret == 0)
    {
      ret = bcmgenet_dma_ring16_setup(&priv->ring, priv->config.base,
                                      priv->config.rx_buffer,
                                      priv->config.rx_dma,
                                      priv->config.tx_buffer,
                                      priv->config.tx_dma);
    }

  if (ret == 0)
    {
      ret = bcmgenet_mac_traffic_start(priv->config.base, &traffic_snapshot);
    }

  if (ret == 0)
    {
      ret = bcmgenet_dma_ring16_start(&priv->ring);
    }

  if (ret == 0)
    {
      ret = bcmgenet_dma_irq_configure(priv->config.base, 1);
    }

  if (ret < 0)
    {
      return genet_ifdown(dev) < 0 ? -EUCLEAN : ret;
    }

  priv->stats.fault = 0;
  priv->up = true;
  up_enable_irq(priv->config.irq);
  netdev_carrier_on(dev);
  return 0;
}

int bcmgenet_netdev_register(const struct bcmgenet_netdev_config_s *config,
                              struct net_driver_s **device)
{
  struct bcmgenet_netdev_s *priv = &g_genet_netdev;
  int ret;

  if (config == NULL || device == NULL || config->base == 0 ||
      config->irq == 0 || config->link == NULL ||
      !bcmgenet_mac_valid(config->mac) || config->rx_buffer == 0 ||
      config->tx_buffer == 0 ||
      ((config->rx_buffer | config->tx_buffer |
        config->rx_dma | config->tx_dma) & 63u) != 0 ||
      config->rx_buffer > UINTPTR_MAX -
        BCMGENET_DMA_DESCS * BCMGENET_DMA_BUFFER_SIZE ||
      config->tx_buffer > UINTPTR_MAX - BCMGENET_DMA_BUFFER_SIZE ||
      config->rx_dma > UINT64_MAX -
        BCMGENET_DMA_DESCS * BCMGENET_DMA_BUFFER_SIZE ||
      config->tx_dma > UINT64_MAX - BCMGENET_DMA_BUFFER_SIZE)
    {
      return -EINVAL;
    }

  if ((config->rx_buffer < config->tx_buffer + BCMGENET_DMA_BUFFER_SIZE &&
       config->tx_buffer < config->rx_buffer +
         BCMGENET_DMA_DESCS * BCMGENET_DMA_BUFFER_SIZE) ||
      (config->rx_dma < config->tx_dma + BCMGENET_DMA_BUFFER_SIZE &&
       config->tx_dma < config->rx_dma +
         BCMGENET_DMA_DESCS * BCMGENET_DMA_BUFFER_SIZE))
    {
      return -EINVAL;
    }

  if (priv->registered)
    {
      return -EALREADY;
    }

  memset(priv, 0, sizeof(*priv));
  priv->config = *config;
  priv->dev.d_buf = priv->packet;
  priv->dev.d_ifup = genet_ifup;
  priv->dev.d_ifdown = genet_ifdown;
  priv->dev.d_txavail = genet_txavail;
  priv->dev.d_private = priv;
  memcpy(priv->dev.d_mac.ether.ether_addr_octet, config->mac, 6);
  up_disable_irq(config->irq);
  ret = irq_attach(config->irq, genet_interrupt, priv);
  if (ret < 0)
    {
      return ret;
    }

  ret = netdev_register(&priv->dev, NET_LL_ETHERNET);
  if (ret < 0)
    {
      (void)irq_detach(config->irq);
      return ret;
    }

  priv->registered = true;
  *device = &priv->dev;
  return 0;
}

int bcmgenet_netdev_statistics(struct bcmgenet_netdev_stats_s *stats)
{
  irqstate_t flags;

  if (stats == NULL)
    {
      return -EINVAL;
    }

  if (!g_genet_netdev.registered)
    {
      return -ENODEV;
    }

  flags = enter_critical_section();
  *stats = g_genet_netdev.stats;
  leave_critical_section(flags);
  return 0;
}
