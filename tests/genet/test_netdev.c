/****************************************************************************
 * tests/genet/test_netdev.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Adapter contract model: a single level IRQ can cover an entire RX backlog,
 * the work queue removes entries before running callbacks, and DMA buffers
 * remain owned by the registered interface across faults and restart.
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/irq.h"
#include "sinxos/libs/net/netdev.h"
#include "sinxos/libs/wqueue.h"
#include "drivers/net/bcmgenet/bcmgenet_dma.h"
#include "drivers/net/bcmgenet/bcmgenet_mac.h"
#include "drivers/net/bcmgenet/bcmgenet_netdev.h"
#include "drivers/net/bcmgenet/bcmgenet_regs.h"

static unsigned char rx_memory[256 * 2048] __attribute__((aligned(64)));
static unsigned char tx_memory[2048] __attribute__((aligned(64)));
static unsigned char frame[1600];
static struct work_s *queued[8];
static unsigned int nqueued;
static xcpt_t handler;
static void *handler_arg;
static struct net_driver_s *device;
static unsigned int pending;
static unsigned int backlog;
static unsigned int consumed;
static unsigned int rx_length = 60;
static unsigned int ipv4_calls;
static unsigned int arp_calls;
static unsigned int sends;
static unsigned int send_length;
static unsigned int stop_calls;
static unsigned int attaches;
static bool irq_enabled;
static bool masked = true;
static bool carrier;
static bool dma_active;
static bool locked;
static bool reply;
static int queue_error;
static int send_error;
static int receive_error;
static int consume_error;
static int stop_error;
static int attach_error;
static int register_error;
static int link_error;
static int start_error;
static int ack_error;
static int lock_error;

int net_lock(void)
{
  assert(!locked);
  if (lock_error)
    {
      return -EINTR;
    }

  locked = true;
  return 0;
}

void net_unlock(void)
{
  assert(locked);
  locked = false;
}

int irq_attach(int irq, xcpt_t callback, void *arg)
{
  assert(irq == 189);
  attaches++;
  if (attach_error)
    {
      return -EIO;
    }

  handler = callback;
  handler_arg = arg;
  return 0;
}

int irq_detach(int irq)
{
  assert(irq == 189);
  handler = NULL;
  return 0;
}

void up_enable_irq(int irq)
{
  assert(irq == 189);
  irq_enabled = true;
}

void up_disable_irq(int irq)
{
  assert(irq == 189);
  irq_enabled = false;
}

irqstate_t enter_critical_section(void)
{
  return 0;
}

void leave_critical_section(irqstate_t flags)
{
  assert(flags == 0);
}

int netdev_register(struct net_driver_s *dev, int type)
{
  assert(type == NET_LL_ETHERNET);
  if (register_error)
    {
      return -ENOMEM;
    }

  device = dev;
  return 0;
}

void netdev_carrier_on(struct net_driver_s *dev)
{
  assert(dev == device);
  carrier = true;
}

void netdev_carrier_off(struct net_driver_s *dev)
{
  assert(dev == device && locked);
  carrier = false;
}

int work_queue(int qid, struct work_s *work, worker_t worker, void *arg,
               unsigned long delay)
{
  assert(qid == HPWORK && delay == 0);
  if (queue_error)
    {
      return -ENOMEM;
    }

  assert(work_available(work));
  assert(nqueued < 8);
  queued[nqueued++] = work;
  work->worker = worker;
  work->arg = arg;
  return 0;
}

int work_cancel(int qid, struct work_s *work)
{
  unsigned int i;

  assert(qid == HPWORK);
  for (i = 0; i < nqueued; i++)
    {
      if (queued[i] == work)
        {
          memmove(queued + i, queued + i + 1,
                  (nqueued - i - 1) * sizeof(queued[0]));
          nqueued--;
          work->worker = NULL;
          return 0;
        }
    }

  return -ENOENT;
}

static void run_work(void)
{
  unsigned int rounds = 0;

  while (nqueued)
    {
      struct work_s *work = queued[0];
      worker_t worker = work->worker;
      void *arg = work->arg;

      assert(++rounds <= 16);
      memmove(queued, queued + 1, --nqueued * sizeof(queued[0]));
      work->worker = NULL;
      worker(arg);
    }
}

static void interrupt(unsigned int bits)
{
  assert(irq_enabled && !masked && handler != NULL);
  pending |= bits;
  assert(handler(189, NULL, handler_arg) == 0);
}

int bcmgenet_dma_irq_configure(uintptr_t base, int enable)
{
  assert(base == 0xfd580000u);
  masked = !enable;
  return 0;
}

int bcmgenet_dma_irq_acknowledge(uintptr_t base, uint32_t *value)
{
  assert(base == 0xfd580000u);
  if (ack_error)
    {
      return -EIO;
    }

  *value = masked ? 0 : pending;
  pending &= ~*value;
  return 0;
}

int bcmgenet_dma_prepare_umac(uintptr_t base)
{
  assert(base == 0xfd580000u && !dma_active && locked);
  masked = true;
  pending = 0;
  return 0;
}

int bcmgenet_dma_ring16_setup(struct bcmgenet_dma_ring16_s *ring,
                              uintptr_t base, uintptr_t rx,
                              unsigned long long rx_dma,
                              uintptr_t tx, unsigned long long tx_dma)
{
  assert(locked && !dma_active);
  assert(rx == (uintptr_t)rx_memory && tx == (uintptr_t)tx_memory);
  assert(rx_dma == 0x200000u && tx_dma == 0x300000u);
  ring->base = base;
  ring->started = 0;
  return 0;
}

int bcmgenet_dma_ring16_start(struct bcmgenet_dma_ring16_s *ring)
{
  assert(locked && !dma_active);
  if (start_error)
    {
      return -ETIMEDOUT;
    }

  dma_active = true;
  ring->started = 1;
  return 0;
}

int bcmgenet_dma_stop(uintptr_t base)
{
  assert(locked && base == 0xfd580000u && masked && !irq_enabled);
  stop_calls++;
  if (stop_error)
    {
      return -ETIMEDOUT;
    }

  dma_active = false;
  return 0;
}

int bcmgenet_dma_ring16_receive(struct bcmgenet_dma_ring16_s *ring,
                                const unsigned char **data,
                                unsigned int *length, unsigned int timeout)
{
  assert(locked && dma_active && ring->started && masked && timeout > 0);
  if (receive_error == 2)
    {
      receive_error = 0;
      return -EBADMSG;
    }

  if (receive_error)
    {
      return -EOVERFLOW;
    }

  if (!backlog)
    {
      return -ETIMEDOUT;
    }

  *data = frame;
  *length = rx_length;
  return 0;
}

int bcmgenet_dma_ring16_consume(struct bcmgenet_dma_ring16_s *ring)
{
  assert(locked && dma_active && ring->started && backlog);
  if (consume_error)
    {
      return -EIO;
    }

  consumed++;
  backlog--;
  return 0;
}

int bcmgenet_dma_ring16_send(struct bcmgenet_dma_ring16_s *ring,
                             const unsigned char *data,
                             unsigned int length, unsigned int timeout)
{
  unsigned int i;

  assert(locked && dma_active && ring->started && timeout > 0);
  if (send_error)
    {
      return -ETIMEDOUT;
    }

  assert(length >= 60 && length <= 1536);
  for (i = 42; reply && i < 60; i++)
    {
      assert(data[i] == 0);
    }

  sends++;
  send_length = length;
  return 0;
}

int bcmgenet_mac_link_set(uintptr_t base, unsigned int speed,
                           unsigned int full,
                           struct bcmgenet_mac_link_snapshot_s *snapshot)
{
  assert(base == 0xfd580000u && speed == 1000 && full == 1 && locked);
  (void)snapshot;
  return 0;
}

int bcmgenet_mac_set(uintptr_t base, const unsigned char mac[6],
                      struct bcmgenet_mac_snapshot_s *snapshot)
{
  assert(base == 0xfd580000u && mac[0] == 2 && locked);
  (void)snapshot;
  return 0;
}

int bcmgenet_rgmii_rxid_set(uintptr_t base,
                            struct bcmgenet_rgmii_snapshot_s *snapshot)
{
  assert(base == 0xfd580000u && locked);
  (void)snapshot;
  return 0;
}

int bcmgenet_mac_traffic_start(
  uintptr_t base, struct bcmgenet_mac_traffic_snapshot_s *snapshot)
{
  assert(base == 0xfd580000u && locked);
  (void)snapshot;
  return 0;
}

int ipv4_input(struct net_driver_s *dev)
{
  assert(locked && dev->d_len == rx_length);
  assert(memcmp(dev->d_buf, frame, rx_length) == 0);
  ipv4_calls++;
  dev->d_len = reply ? 42 : 0;
  return 0;
}

void arp_input(struct net_driver_s *dev)
{
  assert(locked && dev->d_len == rx_length);
  arp_calls++;
  dev->d_len = 0;
}

int devif_poll(struct net_driver_s *dev, int (*callback)(struct net_driver_s *))
{
  assert(locked && dev == device);
  memset(dev->d_buf, 0xab, 100);
  dev->d_len = 100;
  return callback(dev);
}

static int link_state(void *arg, unsigned int *speed, unsigned int *full)
{
  assert(arg == rx_memory && locked);
  *speed = 1000;
  *full = 1;
  return link_error ? -ENETDOWN : 0;
}

static int up(void)
{
  int ret;

  assert(net_lock() == 0);
  ret = device->d_ifup(device);
  net_unlock();
  return ret;
}

static int down(void)
{
  int ret;

  assert(net_lock() == 0);
  ret = device->d_ifdown(device);
  net_unlock();
  return ret;
}

static int txavail(void)
{
  int ret;

  assert(net_lock() == 0);
  ret = device->d_txavail(device);
  net_unlock();
  return ret;
}

int main(void)
{
  struct bcmgenet_netdev_config_s config =
  {
    .base = 0xfd580000u, .irq = 189, .mac = { 2, 1, 2, 3, 4, 5 },
    .rx_buffer = (uintptr_t)rx_memory, .rx_dma = 0x200000,
    .tx_buffer = (uintptr_t)tx_memory, .tx_dma = 0x300000,
    .link = link_state, .arg = rx_memory
  };
  struct bcmgenet_netdev_config_s invalid = config;
  struct bcmgenet_netdev_stats_s stats;
  struct net_driver_s *dev = NULL;
  unsigned int before;

  assert(bcmgenet_netdev_statistics(&stats) == -ENODEV);
  assert(bcmgenet_netdev_statistics(NULL) == -EINVAL);
  assert(bcmgenet_netdev_register(NULL, &dev) == -EINVAL);
  assert(bcmgenet_netdev_register(&config, NULL) == -EINVAL);
  invalid.rx_buffer++;
  assert(bcmgenet_netdev_register(&invalid, &dev) == -EINVAL);
  invalid = config;
  invalid.tx_dma = config.rx_dma + 64;
  assert(bcmgenet_netdev_register(&invalid, &dev) == -EINVAL);
  invalid = config;
  invalid.tx_buffer = config.rx_buffer + 64;
  assert(bcmgenet_netdev_register(&invalid, &dev) == -EINVAL);
  invalid = config;
  invalid.rx_dma = UINT64_MAX & ~63ull;
  assert(bcmgenet_netdev_register(&invalid, &dev) == -EINVAL);
  invalid = config;
  invalid.mac[0] = 1;
  assert(bcmgenet_netdev_register(&invalid, &dev) == -EINVAL);
  assert(attaches == 0);
  attach_error = 1;
  assert(bcmgenet_netdev_register(&config, &dev) == -EIO && dev == NULL);
  attach_error = 0;
  register_error = 1;
  assert(bcmgenet_netdev_register(&config, &dev) == -ENOMEM);
  assert(handler == NULL);
  register_error = 0;
  assert(bcmgenet_netdev_register(&config, &dev) == 0 && dev == device);
  assert(bcmgenet_netdev_register(&config, &dev) == -EALREADY);
  assert(!carrier && !irq_enabled && txavail() == -ENETDOWN);

  link_error = 1;
  assert(up() == -ENETDOWN && !dma_active && !irq_enabled);
  link_error = 0;
  start_error = 1;
  assert(up() == -ETIMEDOUT && !dma_active && masked);
  start_error = 0;
  assert(up() == 0 && carrier && irq_enabled && !masked && dma_active);
  assert(up() == -EBUSY);

  /* One IRQ, 65 pre-existing frames, no new edge or pending status. */

  frame[12] = 8;
  frame[13] = 0;
  backlog = 65;
  interrupt(BCMGENET_IRQ_RXDMA_DONE);
  assert(nqueued == 1 && masked && pending == 0);
  run_work();
  assert(backlog == 0 && consumed == 65 && ipv4_calls == 65 && !masked);
  assert(bcmgenet_netdev_statistics(&stats) == 0 && stats.rx_requeues == 2);

  /* RX input replies are padded without leaking bytes from the old frame. */

  reply = true;
  memset(frame + 42, 0xcc, 18);
  backlog = 1;
  interrupt(BCMGENET_IRQ_RXDMA_DONE);
  run_work();
  assert(sends == 1 && send_length == 60);
  reply = false;
  frame[13] = 6;
  backlog = 1;
  interrupt(BCMGENET_IRQ_RXDMA_DONE);
  run_work();
  assert(arp_calls == 1);
  frame[12] = 0x86;
  frame[13] = 0xdd;
  backlog = 1;
  interrupt(BCMGENET_IRQ_RXDMA_DONE);
  run_work();
  rx_length = 1600;
  backlog = 1;
  interrupt(BCMGENET_IRQ_RXDMA_DONE);
  run_work();
  rx_length = 60;
  assert(bcmgenet_netdev_statistics(&stats) == 0 && stats.dropped == 2);

  assert(txavail() == 0 && txavail() == 0 && nqueued == 1);
  run_work();
  assert(sends == 2 && send_length == 100);
  interrupt(BCMGENET_IRQ_TXDMA_DONE);
  run_work();
  assert(!masked);

  /* A corrupt completed frame is consumed; the next valid packet is served. */

  before = consumed;
  frame[12] = 8;
  frame[13] = 0;
  backlog = 2;
  receive_error = 2;
  interrupt(BCMGENET_IRQ_RXDMA_DONE);
  run_work();
  assert(consumed == before + 2 && backlog == 0 && carrier && !masked);
  assert(bcmgenet_netdev_statistics(&stats) == 0 &&
         stats.dropped == 3 && stats.fault == 0);

  /* Pending work is canceled before stopping and retained buffers restart. */

  before = sends;
  assert(txavail() == 0);
  interrupt(BCMGENET_IRQ_RXDMA_DONE);
  assert(down() == 0 && nqueued == 0 && !dma_active && !carrier);
  run_work();
  assert(sends == before && up() == 0);
  send_error = 1;
  assert(txavail() == 0);
  run_work();
  assert(!irq_enabled && masked && !carrier);
  assert(bcmgenet_netdev_statistics(&stats) == 0 && stats.fault == -ETIMEDOUT);
  assert(txavail() == -ENETDOWN);
  assert(down() == 0);
  send_error = 0;
  assert(up() == 0);

  /* RX overflow, consume failure, ISR queue failure and failed stop. */

  receive_error = 1;
  interrupt(BCMGENET_IRQ_RXDMA_DONE);
  run_work();
  assert(masked && !carrier);
  assert(down() == 0);
  receive_error = 0;
  assert(up() == 0);
  consume_error = 1;
  backlog = 1;
  interrupt(BCMGENET_IRQ_RXDMA_DONE);
  run_work();
  assert(masked && backlog == 1);
  consume_error = 0;
  backlog = 0;
  assert(down() == 0 && up() == 0);
  queue_error = 1;
  interrupt(BCMGENET_IRQ_RXDMA_DONE);
  assert(masked && !irq_enabled && nqueued == 0);
  queue_error = 0;
  stop_error = 1;
  before = stop_calls;
  assert(down() == -ETIMEDOUT && dma_active && masked && !irq_enabled);
  assert(stop_calls == before + 1);
  stop_error = 0;
  assert(down() == 0 && !dma_active && up() == 0);
  ack_error = 1;
  interrupt(BCMGENET_IRQ_RXDMA_DONE);
  assert(!irq_enabled);
  ack_error = 0;
  assert(down() == 0 && up() == 0);
  interrupt(BCMGENET_IRQ_RXDMA_DONE);
  lock_error = 1;
  run_work();
  lock_error = 0;
  assert(bcmgenet_netdev_statistics(&stats) == 0 && stats.fault == -EINTR);
  assert(masked && down() == 0);
  assert(up() == 0);
  queue_error = 1;
  assert(txavail() == -ENOMEM && masked && !irq_enabled && !carrier);
  queue_error = 0;
  assert(down() == 0);
  puts("GENET netdev adapter contract tests passed.");
  return 0;
}
