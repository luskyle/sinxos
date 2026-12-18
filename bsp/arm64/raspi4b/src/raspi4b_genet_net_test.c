/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet_net_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/fcntl.h"
#include "sinxos/fs/fs.h"
#include "sinxos/libs/net/net.h"
#include "sinxos/libs/net/netdev.h"
#include "sinxos/libs/net/netstats.h"
#include "sinxos/libs/timers/watchdog.h"
#include "sinxos/netinet/in.h"
#include "sinxos/string.h"
#include "sinxos/sys/time.h"

#include "drivers/net/bcmgenet/bcmgenet_netdev.h"
#include "drivers/net/bcmgenet/bcmgenet_regs.h"
#include "drivers/net/phy/mii_link.h"
#include "raspi4b_genet.h"

#define GENET_NET_PORT 55557
#define GENET_NET_ROUNDS 513u
#define GENET_NET_RESTART_ROUNDS 16u
#define GENET_NET_PAYLOAD 1400u

/* The registered driver keeps these buffers and callback argument forever,
 * including after a diagnostic failure or a failed DMA stop.
 */

static unsigned char g_net_rx[BCMGENET_DMA_DESCS * BCMGENET_DMA_BUFFER_SIZE]
  __attribute__((aligned(64)));
static unsigned char g_net_tx[BCMGENET_DMA_BUFFER_SIZE]
  __attribute__((aligned(64)));
static struct raspi4b_genet_resources_s g_net_resources;

static void genet_net_sample(uintptr_t base,
                              struct raspi4b_genet_net_result_s *result)
{
  result->hw_packets += getreg32(base + BCMGENET_MAC_TX_PACKETS);
  result->hw_fcs += getreg32(base + BCMGENET_MAC_TX_FCS_ERRORS);
  result->hw_fragments += getreg32(base + BCMGENET_MAC_TX_FRAGMENTS);
  result->hw_good += getreg32(base + BCMGENET_MAC_TX_GOOD);
  result->hw_irq |= getreg32(base + BCMGENET_INTRL2_0_STATUS);
}

static int genet_net_link(void *arg, unsigned int *speed, unsigned int *full)
{
  struct raspi4b_genet_link_s link;
  int ret = raspi4b_genet_negotiated_link(arg, &link);

  if (ret == 0)
    {
      *speed = link.speed_mbps;
      *full = link.full_duplex;
    }

  return ret;
}

int raspi4b_genet_net_selftest(
  const void *fdt, unsigned int fdt_size,
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_net_result_s *result)
{
  static const unsigned int sizes[] = { 12, 64, 256, 512, GENET_NET_PAYLOAD };
  struct bcmgenet_netdev_config_s config = { 0 };
  struct bcmgenet_netdev_stats_s stats = { 0 };
  struct raspi4b_genet_link_s link;
#ifdef CONFIG_RASPI4B_GENET_NET_100M_SELFTEST
  struct mii_phy_config_s phy_snapshot;
  struct raspi4b_genet_link_s original_link;
  int phy_saved = 0;
#endif
  struct net_driver_s *dev = NULL;
  struct watchdog_status_s status;
  struct file watchdog = { 0 };
  struct socket sock = { 0 };
  struct sockaddr_in local = { 0 };
  struct sockaddr_in peer = { 0 };
  struct sockaddr_in source;
  struct timeval timeout = { .tv_sec = 2, .tv_usec = 0 };
  unsigned char sent[GENET_NET_PAYLOAD];
  unsigned char received[GENET_NET_PAYLOAD];
  unsigned long long dma;
  unsigned int phase;
  unsigned int round;
  unsigned int sequence = 0;
  unsigned int length;
  unsigned int i;
  socklen_t source_length;
  ssize_t transferred;
  int opened = 0;
  int guarded = 0;
  int socket_open = 0;
  int cleanup = 0;
  int sample_pending = 0;
  int down;
  int ret;

  if (fdt == NULL || resources == NULL || result == NULL ||
      resources->address != RASPI4B_GENET_MMIO_BASE ||
      resources->size != RASPI4B_GENET_MMIO_SIZE ||
      resources->irq[0] != 189u || resources->irq_flags[0] != 4u)
    {
      return -EINVAL;
    }

  memset(result, 0, sizeof(*result));
  result->stage = 1;
  config.base = (uintptr_t)resources->address;
  config.irq = resources->irq[0];
  config.rx_buffer = (uintptr_t)g_net_rx;
  config.tx_buffer = (uintptr_t)g_net_tx;
  config.link = genet_net_link;
  config.arg = &g_net_resources;
  g_net_resources = *resources;
  ret = raspi4b_genet_dma_translate(fdt, fdt_size, config.rx_buffer,
                                    sizeof(g_net_rx), &dma);
  if (ret < 0)
    {
      return ret;
    }

  config.rx_dma = dma;
  ret = raspi4b_genet_dma_translate(fdt, fdt_size, config.tx_buffer,
                                    sizeof(g_net_tx), &dma);
  if (ret < 0)
    {
      return ret;
    }

  config.tx_dma = dma;
  ret = raspi4b_genet_mac_address(fdt, fdt_size, config.mac);
  if (ret < 0)
    {
      return ret;
    }

  ret = file_open(&watchdog, "/dev/watchdog0", O_RDWR);
  if (ret < 0)
    {
      return ret;
    }

  opened = 1;
  ret = file_ioctl(&watchdog, WDIOC_GETSTATUS,
                    (unsigned long)(uintptr_t)&status);
  if (ret < 0 || (status.flags & WDFLAGS_ACTIVE) != 0)
    {
      ret = ret < 0 ? ret : -EBUSY;
      goto out;
    }

  ret = file_ioctl(&watchdog, WDIOC_SETTIMEOUT, 15000);
  if (ret == 0)
    {
      ret = file_ioctl(&watchdog, WDIOC_START, 0);
    }

  if (ret < 0)
    {
      goto out;
    }

  guarded = 1;
  result->stage = 2;
  ret = raspi4b_genet_negotiated_link(resources, &link);
  if (ret < 0)
    {
      goto out;
    }

#ifdef CONFIG_RASPI4B_GENET_NET_100M_SELFTEST
  original_link = link;
  ret = raspi4b_genet_limit_speed(resources, 100, &phy_snapshot);
  if (ret < 0)
    {
      goto out;
    }

  phy_saved = 1;
  ret = raspi4b_genet_wait_link(resources, 5000, &link);
  if (ret < 0 || link.speed_mbps != 100 || !link.full_duplex)
    {
      ret = ret < 0 ? ret : -EIO;
      goto out;
    }
#endif
  result->speed = link.speed_mbps;
  ret = bcmgenet_netdev_register(&config, &dev);
  if (ret < 0)
    {
      goto out;
    }

  ret = net_lock();
  if (ret < 0)
    {
      goto out;
    }

  dev->d_ipaddr = HTONL(0xc0a80103u);
  dev->d_netmask = HTONL(0xffffff00u);
  dev->d_draddr = HTONL(0xc0a80102u);
  net_unlock();
  ret = psock_socket(PF_INET, SOCK_DGRAM, 0, &sock);
  if (ret < 0)
    {
      goto out;
    }

  socket_open = 1;
  local.sin_family = AF_INET;
  local.sin_port = HTONS(GENET_NET_PORT);
  local.sin_addr.s_addr = HTONL(0xc0a80103u);
  peer.sin_family = AF_INET;
  peer.sin_port = HTONS(GENET_NET_PORT);
  peer.sin_addr.s_addr = HTONL(0xc0a80102u);
  ret = psock_bind(&sock, (const struct sockaddr *)&local, sizeof(local));
  if (ret == 0)
    {
      ret = psock_setsockopt(&sock, SOL_SOCKET, SO_SNDTIMEO,
                              &timeout, sizeof(timeout));
    }

  if (ret == 0)
    {
      ret = psock_setsockopt(&sock, SOL_SOCKET, SO_RCVTIMEO,
                              &timeout, sizeof(timeout));
    }

  if (ret < 0)
    {
      goto out;
    }

  for (phase = 0; phase < 2; phase++)
    {
      result->stage = 3 + phase * 3;
      ret = net_lock();
      if (ret < 0)
        {
          goto out;
        }

      ret = netdev_ifup(dev);
      net_unlock();
      if (ret < 0)
        {
          goto out;
        }

      sample_pending = 1;
      result->stage++;
      for (round = 0; round < (phase == 0 ? GENET_NET_ROUNDS :
                                           GENET_NET_RESTART_ROUNDS); round++)
        {
          length = sizes[sequence % (sizeof(sizes) / sizeof(sizes[0]))];
          for (i = 0; i < length; i++)
            {
              sent[i] = (unsigned char)(sequence * 17u + i * 31u);
            }

          memcpy(sent, "SXGN", 4);
          sent[4] = sequence >> 24;
          sent[5] = sequence >> 16;
          sent[6] = sequence >> 8;
          sent[7] = sequence;
          transferred = psock_sendto(&sock, sent, length, 0,
                                      (const struct sockaddr *)&peer,
                                      sizeof(peer));
          if (transferred != length)
            {
              ret = transferred < 0 ? (int)transferred : -EIO;
              goto out;
            }

          result->sent++;
          source_length = sizeof(source);
          memset(&source, 0, sizeof(source));
          transferred = psock_recvfrom(&sock, received, sizeof(received), 0,
                                        (struct sockaddr *)&source,
                                        &source_length);
          if (transferred != length || source_length != sizeof(source) ||
              source.sin_family != AF_INET ||
              source.sin_port != peer.sin_port ||
              source.sin_addr.s_addr != peer.sin_addr.s_addr ||
              memcmp(sent, received, length) != 0)
            {
              ret = transferred < 0 ? (int)transferred : -EBADMSG;
              goto out;
            }

          result->matched++;
          result->bytes += length;
          sequence++;
          ret = file_ioctl(&watchdog, WDIOC_KEEPALIVE, 0);
          if (ret < 0)
            {
              goto out;
            }
        }

      result->stage++;
      genet_net_sample(config.base, result);
      sample_pending = 0;
      ret = net_lock();
      if (ret < 0)
        {
          goto out;
        }

      ret = netdev_ifdown(dev);
      net_unlock();
      if (ret < 0)
        {
          goto out;
        }

      result->cycles++;
    }

out:
  if (socket_open && psock_close(&sock) < 0)
    {
      cleanup = 1;
    }

  /* Also stop a partially initialized interface whose IFF_UP was never set. */

  if (dev != NULL)
    {
      if (sample_pending)
        {
          genet_net_sample(config.base, result);
        }

      down = net_lock();
      if (down == 0)
        {
          down = (dev->d_flags & IFF_UP) != 0 ? netdev_ifdown(dev) :
                                                dev->d_ifdown(dev);
          net_unlock();
        }

      result->stopped = down == 0;
      if (down < 0)
        {
          cleanup = 1;
        }

      if (bcmgenet_netdev_statistics(&stats) == 0)
        {
          result->tx_packets = stats.tx_packets;
          result->rx_packets = stats.rx_packets;
          result->irq_rx = stats.irq_rx;
          result->irq_tx = stats.irq_tx;
          result->dropped = stats.dropped;
          result->requeues = stats.rx_requeues;
          result->fault = stats.fault;
          if (ret == 0 && (stats.fault != 0 || stats.irq_rx == 0 ||
                           stats.irq_tx == 0))
            {
              ret = stats.fault != 0 ? stats.fault : -EIO;
            }
        }

      result->ip_received = g_netstats.ipv4.recv;
      result->ip_dropped = g_netstats.ipv4.drop;
      result->ip_checksums = g_netstats.ipv4.chkerr;
      result->udp_received = g_netstats.udp.recv;
      result->udp_dropped = g_netstats.udp.drop;
      result->udp_checksums = g_netstats.udp.chkerr;
    }

#ifdef CONFIG_RASPI4B_GENET_NET_100M_SELFTEST
  if (phy_saved && (dev == NULL || result->stopped))
    {
      down = raspi4b_genet_phy_restore(resources, &phy_snapshot);
      if (down == 0)
        {
          down = raspi4b_genet_wait_link(resources, 5000, &link);
        }

      if (down == 0 && link.speed_mbps == original_link.speed_mbps &&
          link.full_duplex == original_link.full_duplex)
        {
          result->restored_speed = link.speed_mbps;
        }
      else
        {
          cleanup = 1;
        }
    }
#endif
  if (guarded && (dev == NULL || result->stopped) &&
      file_ioctl(&watchdog, WDIOC_STOP, 0) < 0)
    {
      cleanup = 1;
    }

  if (opened && file_close(&watchdog) < 0)
    {
      cleanup = 1;
    }

  if (ret == 0 && !cleanup)
    {
      result->stage = 0;
    }

  return cleanup ? -EUCLEAN : ret;
}
