/****************************************************************************
 * drivers/net/bcmgenet/bcmgenet_dma.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdint.h"

/* Caller owns the validated mapped controller and serializes all users.
 * The call can leave a partially stopped controller on failure. Even success
 * is not a buffer-reclamation guarantee; callers must retain DMA buffers
 * until device-specific ownership and recovery have been established.
 */

int bcmgenet_dma_stop(uintptr_t base);

/* Configure only ring-16 RX/TX completion notifications on interrupt bank 0.
 * The BSP owns IRQ attachment/routing. Acknowledge returns only unmasked
 * DMA completion bits and leaves unrelated sources untouched.
 */

int bcmgenet_dma_irq_configure(uintptr_t base, int enable);
int bcmgenet_dma_irq_acknowledge(uintptr_t base, uint32_t *pending);

struct bcmgenet_dma_ring16_s
{
  uintptr_t base;
  uintptr_t rx_buffer;
  unsigned long long rx_dma;
  uintptr_t tx_buffer;
  unsigned long long tx_dma;
  unsigned int rx_index;
  unsigned int tx_index;
  unsigned int rx_cons;
  unsigned int tx_prod;
  unsigned int started;
};

/* Prepare the v5 UniMAC receive/transmit data path while DMA and MAC TX/RX
 * are stopped. Masks interrupts, resets UMAC and MIB counters, configures
 * maximum frame length and 2-byte RX alignment, and leaves the controller
 * stopped. Does not preserve prior RBUF/MTU/MAC configuration.
 */

int bcmgenet_dma_prepare_umac(uintptr_t base);

/* Set up the v5 ring-16 descriptors and registers using 256 RX buffers of
 * 2048 bytes and one reusable TX buffer. Buffers and DMA addresses must be
 * 64-byte aligned. Caller must keep buffers exclusive until DMA is stopped
 * and restored; this does not enable DMA or MAC TX/RX.
 */

int bcmgenet_dma_ring16_setup(struct bcmgenet_dma_ring16_s *ring,
                              uintptr_t base, uintptr_t rx_buffer,
                              unsigned long long rx_dma,
                              uintptr_t tx_buffer,
                              unsigned long long tx_dma);
int bcmgenet_dma_ring16_start(struct bcmgenet_dma_ring16_s *ring);
int bcmgenet_dma_ring16_send(struct bcmgenet_dma_ring16_s *ring,
                             const unsigned char *frame,
                             unsigned int length, unsigned int timeout_us);
/* -EBADMSG means this completed descriptor contains a bad frame; discard it
 * with consume() before receiving again. Other failures require controller
 * recovery. An empty-ring -ETIMEDOUT leaves the ring usable.
 */
int bcmgenet_dma_ring16_receive(struct bcmgenet_dma_ring16_s *ring,
                                const unsigned char **frame,
                                unsigned int *length,
                                unsigned int timeout_us);
int bcmgenet_dma_ring16_consume(struct bcmgenet_dma_ring16_s *ring);
