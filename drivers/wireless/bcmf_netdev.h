/****************************************************************************
 * drivers/wireless/bcmf_netdev.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "bcmf_station.h"

struct net_driver_s;

struct bcmf_netdev_irq_ops_s
{
  /* Optional Function-2 interrupt adapter. The pending callback runs in
   * worker context, sets *pending, and returns zero or a negative errno.
   * The same worker drains SDPCM before calling ack for that source.
   * context is required when either callback is set. */
  int (*pending)(void *context, bool *pending);
  int (*ack)(void *context);
  /* Optional idempotent re-arm after a real IRQ wakeup is checked and no
   * Function-2 source remains. Polling without an IRQ wake must never call
   * this, because it owns host masking state. */
  int (*rearm)(void *context);
  void *context;
};

enum bcmf_netdev_state_e
{
  BCMF_NETDEV_DOWN,
  BCMF_NETDEV_STARTING,
  BCMF_NETDEV_UP,
  BCMF_NETDEV_STOPPING,
  BCMF_NETDEV_FAULT
};

struct bcmf_netdev_config_s
{
  struct bcmf_station_config_s station;
  /* Only the dedicated worker calls these. open must be bounded and return
   * a fresh, unassociated, firmware/CLM-ready, permanently resident session
   * with deployment country verified. close is mandatory even on open error;
   * zero means chip/IRQ/resource ownership is verified released. On failure
   * the BSP must retain reset protection and all potentially live buffers.
   */
  int (*open)(void *context, struct bcmf_sdpcm_s **session, uint8_t mac[6]);
  int (*close)(void *context);
  struct bcmf_netdev_irq_ops_s irq;
  void *context;
};

struct bcmf_netdev_stats_s
{
  enum bcmf_netdev_state_e state;
  unsigned int workers;
  unsigned int starts;
  unsigned int stops;
  unsigned int tx_submitted;
  unsigned int tx_backpressure;
  unsigned int tx_dropped;
  unsigned int rx_packets;
  unsigned int rx_dropped;
  unsigned int queue_errors;
  unsigned int interrupt_polls;
  unsigned int interrupt_pending;
  unsigned int interrupt_acks;
  unsigned int interrupt_wakes;
  unsigned int tx_pending;
  int fault;
  int station_cleanup_error;
  int cleanup_error;
  bool requested_up;
  bool closed;
};

/* Register one IPv4/ARP WLAN interface. Config, credential pointer and BSP
 * context must outlive registration. ifup/ifdown enqueue desired state and
 * return before RF operations; statistics prove association/actual closure.
 * One private worker serializes open/join/poll/TX/leave/close. Never shares
 * SDPCM with another task and never calls the transport from an RX callback.
 */
int bcmf_netdev_register(const struct bcmf_netdev_config_s *config,
                          struct net_driver_s **device);
int bcmf_netdev_statistics(struct bcmf_netdev_stats_s *stats);
/* Wake the registered worker from a device IRQ. This only sets a bounded
 * coalescing flag and schedules the worker; it never calls the bus. */
int bcmf_netdev_notify(void);

/* Call outside net_lock, only after state DOWN and closed=true. Cancels any
 * remaining idle work synchronously before unregistering/freeing the queue.
 * FAULT retains all objects and requires BSP reset recovery.
 */
int bcmf_netdev_unregister(void);
