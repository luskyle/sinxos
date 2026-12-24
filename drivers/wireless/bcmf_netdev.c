/****************************************************************************
 * drivers/wireless/bcmf_netdev.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * SinxOS IPv4/ARP adapter for independently maintained SDPCM/station control.
 * Network/work queue contracts come from this tree's netdev and kwork APIs.
 ****************************************************************************/

#include "sinxos-conf.h"

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/clock.h"
#include "sinxos/libs/net/net.h"
#include "sinxos/libs/net/netdev.h"
#include "sinxos/libs/wqueue.h"
#include "sinxos/string.h"

#include "bcmf_netdev.h"

#if !defined(CONFIG_NET_IPv4) || !defined(CONFIG_NET_ARP) || \
    !defined(CONFIG_SCHED_WORKQUEUE) || !defined(CONFIG_DRIVERS_IEEE80211) || \
    defined(CONFIG_SMP) || defined(CONFIG_NET_IPv6) || \
    defined(CONFIG_NET_MCASTGROUP) || CONFIG_NET_ETH_PKTSIZE > BCMF_ETH_FRAME_MAX
#  error "BCMF netdev requires single-core IPv4/ARP, WLAN and work queues"
#endif

#define BCMF_NET_QUEUE_DEPTH 8u
#define BCMF_NET_BUDGET      32u
#define BCMF_NET_INTERVAL    10u

struct bcmf_net_packet_s
{
  size_t length;
  uint8_t frame[BCMF_ETH_FRAME_MAX];
};

struct bcmf_netdev_s
{
  struct bcmf_netdev_config_s config;
  struct bcmf_station_s station;
  struct bcmf_sdpcm_s *session;
  struct bcmf_firmware_ops_s saved_ops;
  struct bcmf_sdpcm_rx_ops_s saved_receive;
  struct net_driver_s dev;
  struct kwork_wqueue_s *queue;
  struct work_s work;
  struct work_s wake;
  struct bcmf_netdev_stats_s stats;
  struct bcmf_net_packet_s tx[BCMF_NET_QUEUE_DEPTH];
  struct bcmf_net_packet_s rx[BCMF_NET_QUEUE_DEPTH];
  uint8_t packet[BCMF_ETH_FRAME_MAX];
  unsigned int tx_head;
  unsigned int tx_count;
  unsigned int rx_head;
  unsigned int rx_count;
  uint32_t request_generation;
  uint32_t active_generation;
  bool registered;
  bool unregistering;
  bool opened;
  bool wrapped;
  bool carrier_dirty;
  bool irq_wake;
};

static struct bcmf_netdev_s g_bcmf;

static void bcmf_worker(void *arg);
static void bcmf_wake_worker(void *arg);

static bool requested(struct bcmf_netdev_s *priv)
{
  irqstate_t flags = enter_critical_section();
  bool up = priv->stats.requested_up &&
            priv->active_generation == priv->request_generation;
  leave_critical_section(flags);
  return up;
}

static void state_set(struct bcmf_netdev_s *priv,
                       enum bcmf_netdev_state_e state)
{
  irqstate_t flags = enter_critical_section();
  priv->stats.state = state;
  leave_critical_section(flags);
}

static int schedule(struct bcmf_netdev_s *priv, unsigned long delay)
{
  irqstate_t flags = enter_critical_section();
  int ret = 0;

  if (!priv->unregistering && work_available(&priv->work))
    {
      ret = work_queue_wq(priv->queue, &priv->work, bcmf_worker, priv, delay);
    }

  leave_critical_section(flags);
  return ret;
}

int bcmf_netdev_notify(void)
{
  struct bcmf_netdev_s *priv = &g_bcmf;
  irqstate_t flags = enter_critical_section();
  int ret = 0;

  if (priv->registered && !priv->unregistering)
    {
      priv->irq_wake = true;
      if (work_available(&priv->wake))
        {
          ret = work_queue_wq(priv->queue, &priv->wake, bcmf_wake_worker,
                              priv, 0);
          if (ret < 0)
            {
              priv->stats.queue_errors++;
            }
        }
    }
  leave_critical_section(flags);
  return ret;
}

static void bcmf_wake_worker(void *arg)
{
  struct bcmf_netdev_s *priv = arg;
  int ret;

  if (priv->registered && !priv->unregistering)
    {
      /* Replace a delayed main-work item so a device interrupt shortens
       * the 10 ms fallback interval. If main work is currently executing,
       * its tail consumes irq_wake and schedules the follow-up itself. */
      ret = work_queue_wq(priv->queue, &priv->work, bcmf_worker, priv, 0);
      if (ret < 0)
        {
          priv->stats.queue_errors++;
        }
    }
}

static void fault_set(struct bcmf_netdev_s *priv, int error)
{
  irqstate_t flags = enter_critical_section();
  priv->stats.fault = error;
  if (priv->request_generation == priv->active_generation)
    {
      priv->stats.requested_up = false;
    }
  leave_critical_section(flags);
}

static int keepalive(void *context)
{
  struct bcmf_netdev_s *priv = context;
  int ret = priv->saved_ops.keepalive(priv->saved_ops.context);

  /* During station/host cleanup always feed the BSP guard. Cancellation
   * applies only to a live join/data transfer and never prevents teardown.
   */
  if (ret == 0 && !priv->station.cleaning &&
      (priv->stats.state == BCMF_NETDEV_STARTING ||
       priv->stats.state == BCMF_NETDEV_UP) && !requested(priv))
    {
      ret = -ECANCELED;
    }
  return ret;
}

static int receive_event(void *context, const struct bcmf_event_s *event)
{
  struct bcmf_netdev_s *priv = context;

  (void)event;
  if (priv->stats.state == BCMF_NETDEV_UP && !priv->station.connected)
    {
      fault_set(priv, -ENETDOWN);
    }
  return 0;
}

static int receive_data(void *context, const struct bcmf_bdc_view_s *view)
{
  struct bcmf_netdev_s *priv = context;
  struct bcmf_net_packet_s *packet;

  if (!requested(priv) || view->length < 14 ||
      view->length > sizeof(priv->packet) ||
      priv->rx_count == BCMF_NET_QUEUE_DEPTH)
    {
      priv->stats.rx_dropped++;
      return 0;
    }

  packet = &priv->rx[(priv->rx_head + priv->rx_count) % BCMF_NET_QUEUE_DEPTH];
  memcpy(packet->frame, view->frame, view->length);
  packet->length = view->length;
  priv->rx_count++;
  return 0;
}

static int enqueue_tx(struct bcmf_netdev_s *priv, const void *frame,
                        size_t length)
{
  struct bcmf_net_packet_s *packet;

  if (length == 0)
    {
      return 0;
    }
  if (length < 14 || length > sizeof(priv->packet))
    {
      return -EMSGSIZE;
    }
  if (priv->tx_count == BCMF_NET_QUEUE_DEPTH)
    {
      return -EAGAIN;
    }

  packet = &priv->tx[(priv->tx_head + priv->tx_count) % BCMF_NET_QUEUE_DEPTH];
  memcpy(packet->frame, frame, length);
  packet->length = length;
  priv->tx_count++;
  return 0;
}

static int txpoll(struct net_driver_s *dev)
{
  struct bcmf_netdev_s *priv = dev->d_private;
  int ret = enqueue_tx(priv, dev->d_buf, dev->d_len);

  if (ret < 0)
    {
      priv->stats.tx_dropped += dev->d_len != 0;
    }
  dev->d_len = 0;
  /* Reserve two queue entries for immediate ARP/IPv4 responses. */
  return ret < 0 || priv->tx_count >= BCMF_NET_QUEUE_DEPTH - 2 ? 1 : 0;
}

static int network_dispatch(struct bcmf_netdev_s *priv)
{
  struct net_driver_s *dev = &priv->dev;
  int ret = net_lock();

  if (ret < 0)
    {
      return ret;
    }
  while (requested(priv) && priv->station.connected && priv->rx_count != 0)
    {
      struct bcmf_net_packet_s *packet = &priv->rx[priv->rx_head];
      memcpy(dev->d_buf, packet->frame, packet->length);
      dev->d_len = packet->length;
      priv->rx_head = (priv->rx_head + 1) % BCMF_NET_QUEUE_DEPTH;
      priv->rx_count--;
      priv->stats.rx_packets++;
      if (dev->d_buf[12] == 8 && dev->d_buf[13] == 0)
        {
          ret = ipv4_input(dev);
          if (ret < 0)
            {
              dev->d_len = 0;
              priv->stats.rx_dropped++;
            }
        }
      else if (dev->d_buf[12] == 8 && dev->d_buf[13] == 6)
        {
          arp_input(dev);
        }
      else
        {
          dev->d_len = 0;
          priv->stats.rx_dropped++;
        }
      if (enqueue_tx(priv, dev->d_buf, dev->d_len) < 0)
        {
          priv->stats.tx_dropped += dev->d_len != 0;
        }
      dev->d_len = 0;
    }
  if (requested(priv) && priv->station.connected &&
      priv->tx_count < BCMF_NET_QUEUE_DEPTH - 2)
    {
      (void)devif_poll(dev, txpoll);
    }
  net_unlock();
  return 0;
}

static int transmit(struct bcmf_netdev_s *priv)
{
  while (requested(priv) && priv->station.connected && priv->tx_count != 0)
    {
      struct bcmf_net_packet_s *packet = &priv->tx[priv->tx_head];
      int ret = bcmf_sdpcm_send_data(priv->session, packet->frame,
                                     packet->length, 0);
      if (ret == -EAGAIN)
        {
          priv->stats.tx_backpressure++;
          return 0; /* Keep this exact frame until a new credit arrives. */
        }
      if (ret < 0)
        {
          return ret;
        }
      priv->tx_head = (priv->tx_head + 1) % BCMF_NET_QUEUE_DEPTH;
      priv->tx_count--;
      priv->stats.tx_submitted++;
    }
  return 0;
}

static void carrier_off(struct bcmf_netdev_s *priv)
{
  if (net_lock() < 0)
    {
      priv->carrier_dirty = true;
      return;
    }
  netdev_carrier_off(&priv->dev);
  net_unlock();
  priv->carrier_dirty = false;
}

static void stop(struct bcmf_netdev_s *priv)
{
  int cleanup = 0;

  if (priv->stats.state == BCMF_NETDEV_FAULT &&
      priv->stats.cleanup_error != 0)
    {
      /* A failed BSP close is quarantined, never retried by idle work. */
      carrier_off(priv);
      return;
    }
  state_set(priv, BCMF_NETDEV_STOPPING);
  carrier_off(priv);
  priv->stats.tx_dropped += priv->tx_count;
  priv->stats.rx_dropped += priv->rx_count;
  priv->tx_head = priv->tx_count = priv->rx_head = priv->rx_count = 0;
  if (priv->station.active)
    {
      priv->stats.station_cleanup_error = bcmf_station_leave(&priv->station);
    }
  if (priv->wrapped)
    {
      priv->session->ops = priv->saved_ops;
      priv->session->receive = priv->saved_receive;
      priv->wrapped = false;
    }
  if (priv->opened)
    {
      cleanup = priv->config.close(priv->config.context);
      priv->stats.stops++;
    }
  priv->stats.cleanup_error = cleanup;
  priv->stats.closed = cleanup == 0;
  if (cleanup == 0)
    {
      priv->opened = false;
      priv->session = NULL;
      state_set(priv, BCMF_NETDEV_DOWN);
    }
  else
    {
      fault_set(priv, -EUCLEAN);
      state_set(priv, BCMF_NETDEV_FAULT);
    }
}

static bool valid_mac(const uint8_t mac[6])
{
  static const uint8_t zero[6];
  return (mac[0] & 1u) == 0 && memcmp(mac, zero, 6) != 0;
}

static int start(struct bcmf_netdev_s *priv)
{
  struct bcmf_sdpcm_rx_ops_s receive = {
    .event = receive_event, .data = receive_data, .context = priv };
  uint8_t mac[6] = { 0 };
  irqstate_t flags;
  int ret;

  flags = enter_critical_section();
  priv->active_generation = priv->request_generation;
  priv->stats.state = BCMF_NETDEV_STARTING;
  priv->stats.fault = 0;
  priv->stats.station_cleanup_error = 0;
  priv->stats.cleanup_error = 0;
  priv->stats.closed = false;
  leave_critical_section(flags);
  priv->stats.starts++;
  /* close must also resolve partially acquired resources on open error. */
  priv->opened = true;
  ret = priv->config.open(priv->config.context, &priv->session, mac);
  if (ret == 0 && !requested(priv))
    {
      ret = -ECANCELED;
    }
  if (ret == 0 && (priv->session == NULL || !valid_mac(mac) ||
      priv->session->ops.keepalive == NULL))
    {
      ret = -EPROTO;
    }
  if (ret == 0)
    {
      priv->saved_ops = priv->session->ops;
      priv->saved_receive = priv->session->receive;
      priv->session->ops.keepalive = keepalive;
      priv->session->ops.context = priv;
      priv->wrapped = true;
      ret = bcmf_sdpcm_set_receive(priv->session, &receive);
    }
  if (ret == 0)
    {
      ret = bcmf_station_join(&priv->station, priv->session,
                              &priv->config.station);
    }
  if (ret == 0 && !requested(priv))
    {
      ret = -ECANCELED;
    }
  if (ret == 0)
    {
      ret = net_lock();
      if (ret == 0)
        {
          if (requested(priv) && priv->station.connected)
            {
              memcpy(priv->dev.d_mac.ether.ether_addr_octet, mac, 6);
              state_set(priv, BCMF_NETDEV_UP);
              netdev_carrier_on(&priv->dev);
            }
          else
            {
              ret = -ECANCELED;
            }
          net_unlock();
        }
    }
  return ret;
}

static void bcmf_worker(void *arg)
{
  struct bcmf_netdev_s *priv = arg;
  unsigned int budget;
  bool interrupt_pending = false;
  bool drained = false;
  int ret = 0;

  priv->stats.workers++;
  if (priv->unregistering)
    {
      return;
    }
  if (priv->carrier_dirty)
    {
      carrier_off(priv);
    }
  if (priv->opened && !requested(priv) && priv->stats.cleanup_error == 0)
    {
      stop(priv);
    }
  if (priv->stats.state == BCMF_NETDEV_DOWN && priv->stats.requested_up)
    {
      ret = start(priv);
    }
  if (ret == 0 && priv->stats.state == BCMF_NETDEV_UP && priv->opened &&
      priv->session != NULL && priv->station.connected)
    {
      bool woke = false;
      irqstate_t irqflags = enter_critical_section();
      if (priv->irq_wake)
        {
          woke = true;
        }
      leave_critical_section(irqflags);
      if (priv->config.irq.pending != NULL)
        {
          ret = priv->config.irq.pending(priv->config.irq.context,
                                         &interrupt_pending);
          priv->stats.interrupt_polls++;
          if (ret == 0 && interrupt_pending)
            {
              priv->stats.interrupt_pending++;
            }
        }
      if (ret == 0 && woke && !interrupt_pending &&
          priv->config.irq.rearm != NULL)
        {
          ret = priv->config.irq.rearm(priv->config.irq.context);
        }
    }
  {
    irqstate_t flags = enter_critical_section();
    if (priv->irq_wake)
      {
        priv->stats.interrupt_wakes++;
      }
    leave_critical_section(flags);
  }
  if (ret == 0 && priv->stats.state == BCMF_NETDEV_UP)
    {
      ret = network_dispatch(priv);
      for (budget = 0; ret == 0 && budget < BCMF_NET_BUDGET &&
           requested(priv) && priv->station.connected; budget++)
        {
          ret = transmit(priv);
          if (ret < 0)
            {
              break;
            }
          ret = bcmf_sdpcm_poll(priv->session);
          if (ret == -EAGAIN)
            {
              drained = true;
              ret = 0;
              break;
            }
          if (ret < 0 && !priv->session->failed &&
              (ret == -EPROTO || ret == -ENOTSUP || ret == -EMSGSIZE))
            {
              priv->stats.rx_dropped++;
              ret = 0;
              continue;
            }
          if (ret == 0)
            {
              ret = network_dispatch(priv);
            }
        }
      if (ret == 0)
        {
          ret = transmit(priv);
        }
      if (ret == 0 && interrupt_pending && drained)
        {
          ret = priv->config.irq.ack(priv->config.irq.context);
          if (ret == 0)
            {
              priv->stats.interrupt_acks++;
            }
        }
      if (ret == 0 && !priv->station.connected)
        {
          ret = -ENETDOWN;
        }
    }
  if (ret < 0)
    {
      if (ret != -ECANCELED || requested(priv))
        {
          fault_set(priv, ret);
        }
      stop(priv);
    }
  else if (priv->opened && !requested(priv) && priv->stats.cleanup_error == 0)
    {
      stop(priv);
    }
  priv->stats.tx_pending = priv->tx_count;
  if ((priv->stats.state != BCMF_NETDEV_FAULT &&
       priv->stats.requested_up) || priv->carrier_dirty)
    {
      bool wake = false;
      irqstate_t flags = enter_critical_section();

      wake = priv->irq_wake;
      if (wake)
        {
          priv->irq_wake = false;
        }
      leave_critical_section(flags);
      unsigned long delay = priv->stats.state == BCMF_NETDEV_DOWN || wake ?
                            0 : MSEC2TICK(BCMF_NET_INTERVAL);
      ret = schedule(priv, delay != 0 ? delay : 1);
      if (ret < 0)
        {
          priv->stats.queue_errors++;
          fault_set(priv, ret);
          stop(priv);
        }
    }
}

static int request(struct net_driver_s *dev, bool up)
{
  struct bcmf_netdev_s *priv = dev->d_private;
  irqstate_t flags = enter_critical_section();
  int ret;

  if (!priv->registered || priv->unregistering)
    {
      leave_critical_section(flags);
      return -ENODEV;
    }
  if (priv->stats.state == BCMF_NETDEV_FAULT)
    {
      leave_critical_section(flags);
      return -EUCLEAN;
    }
  priv->stats.requested_up = up;
  priv->request_generation++;
  leave_critical_section(flags);
  netdev_carrier_off(dev); /* netdev calls ifup/ifdown while net_lock held. */
  ret = schedule(priv, 0);
  if (ret < 0)
    {
      flags = enter_critical_section();
      priv->stats.requested_up = false;
      priv->stats.fault = ret;
      priv->stats.queue_errors++;
      if (!priv->stats.closed)
        {
          priv->stats.state = BCMF_NETDEV_FAULT;
        }
      leave_critical_section(flags);
    }
  return ret;
}

static int ifup(struct net_driver_s *dev)
{
  return request(dev, true);
}

static int ifdown(struct net_driver_s *dev)
{
  return request(dev, false);
}

static int txavail(struct net_driver_s *dev)
{
  struct bcmf_netdev_s *priv = dev->d_private;
  int ret;
  if (!priv->registered || priv->unregistering || !priv->stats.requested_up)
    {
      return -ENETDOWN;
    }
  ret = schedule(priv, 0);
  if (ret < 0)
    {
      priv->stats.queue_errors++;
      fault_set(priv, ret);
      state_set(priv, BCMF_NETDEV_FAULT);
    }
  return ret;
}

int bcmf_netdev_register(const struct bcmf_netdev_config_s *config,
                          struct net_driver_s **device)
{
  struct bcmf_netdev_s *priv = &g_bcmf;
  int ret;

  if (config == NULL || device == NULL || config->open == NULL ||
      config->close == NULL || bcmf_station_validate(&config->station) < 0 ||
      ((config->irq.pending == NULL) != (config->irq.ack == NULL)) ||
      (config->irq.rearm != NULL && config->irq.pending == NULL) ||
      (config->irq.pending != NULL && config->irq.context == NULL))
    {
      return -EINVAL;
    }
  if (priv->registered)
    {
      return -EALREADY;
    }
  if (priv->queue != NULL)
    {
      return -EUCLEAN;
    }
  memset(priv, 0, sizeof(*priv));
  priv->config = *config;
  priv->stats.closed = true;
  priv->dev.d_buf = priv->packet;
  priv->dev.d_ifup = ifup;
  priv->dev.d_ifdown = ifdown;
  priv->dev.d_txavail = txavail;
  priv->dev.d_private = priv;
  priv->queue = work_queue_create("bcmf", 96, NULL, 8192, 1);
  if (priv->queue == NULL)
    {
      return -ENOMEM;
    }
  ret = netdev_register(&priv->dev, NET_LL_IEEE80211);
  if (ret < 0)
    {
      if (work_queue_free(priv->queue) == 0)
        {
          priv->queue = NULL;
        }
      return ret;
    }
  priv->registered = true;
  *device = &priv->dev;
  return 0;
}

int bcmf_netdev_statistics(struct bcmf_netdev_stats_s *stats)
{
  irqstate_t flags;
  if (stats == NULL)
    {
      return -EINVAL;
    }
  if (!g_bcmf.registered)
    {
      return -ENODEV;
    }
  flags = enter_critical_section();
  *stats = g_bcmf.stats;
  leave_critical_section(flags);
  return 0;
}

int bcmf_netdev_unregister(void)
{
  struct bcmf_netdev_s *priv = &g_bcmf;
  irqstate_t flags = enter_critical_section();
  int ret;

  if (!priv->registered)
    {
      leave_critical_section(flags);
      return -ENODEV;
    }
  if (priv->stats.requested_up || priv->stats.state != BCMF_NETDEV_DOWN ||
      !priv->stats.closed)
    {
      leave_critical_section(flags);
      return -EBUSY;
    }
  priv->unregistering = true;
  leave_critical_section(flags);
  ret = work_cancel_sync_wq(priv->queue, &priv->wake);
  if (ret == -ENOENT || ret == 1)
    {
      ret = 0;
    }
  if (ret == 0)
    {
      ret = work_cancel_sync_wq(priv->queue, &priv->work);
      if (ret == 1)
        {
          ret = 0;
        }
    }
  if (ret == -ENOENT)
    {
      ret = 0;
    }
  if (ret == 0)
    {
      ret = netdev_unregister(&priv->dev);
    }
  if (ret < 0)
    {
      priv->unregistering = false;
      return ret;
    }
  priv->registered = false;
  ret = work_queue_free(priv->queue);
  if (ret == 0)
    {
      priv->queue = NULL;
    }
  return ret;
}
