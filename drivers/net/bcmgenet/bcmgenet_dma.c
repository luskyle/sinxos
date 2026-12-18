/*
 * Copyright (c) 2006-2020, RT-Thread Development Team
 * Copyright (c) 2026 Muhammad Waleed Badar
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * DMA and MAC enable register layout adapted from Zephyr
 * drivers/ethernet/eth_bcmgenet.c at
 * 9c14df822162046618a90ca6b3a65b45350bdf3f. The bounded status checks,
 * drain ordering, UMAC reset sequence and ring-16 data-path configuration
 * were cross-checked against Linux v6.12 and U-Boot v2025.01 GENET
 * reference implementations.
 */

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/cache.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcmgenet_dma.h"
#include "bcmgenet_regs.h"

#define BCMGENET_POLL_US       10u
#define BCMGENET_TIMEOUT_US    5000u
#define BCMGENET_DRAIN_MS      10u

static int bcmgenet_clear_enable(uintptr_t address, uint32_t mask)
{
  uint32_t value = getreg32(address);

  if (value == UINT32_MAX)
    {
      return -EIO;
    }

  if ((value & mask) != 0)
    {
      putreg32(value & ~mask, address);
      value = getreg32(address);
      if (value == UINT32_MAX || (value & mask) != 0)
        {
          return -EIO;
        }
    }

  return 0;
}

static int bcmgenet_wait_disabled(uintptr_t address)
{
  unsigned int elapsed;

  for (elapsed = 0; elapsed < BCMGENET_TIMEOUT_US;
       elapsed += BCMGENET_POLL_US)
    {
      uint32_t status = getreg32(address);

      if (status == UINT32_MAX)
        {
          return -EIO;
        }

      if ((status & BCMGENET_DMA_DISABLED) != 0)
        {
          return 0;
        }

      up_udelay(BCMGENET_POLL_US);
    }

  return -ETIMEDOUT;
}

int bcmgenet_dma_stop(uintptr_t base)
{
  int ret;

  if (base == 0 || (base & 3u) != 0 ||
      base > UINTPTR_MAX - BCMGENET_TX_DMA_STATUS)
    {
      return -EINVAL;
    }

  ret = bcmgenet_clear_enable(base + BCMGENET_MAC_CMD,
                              BCMGENET_MAC_RX_ENABLE);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_clear_enable(base + BCMGENET_TX_DMA_CTRL,
                              BCMGENET_DMA_ENABLE);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_wait_disabled(base + BCMGENET_TX_DMA_STATUS);
  if (ret < 0)
    {
      return ret;
    }

  up_mdelay(BCMGENET_DRAIN_MS);
  ret = bcmgenet_clear_enable(base + BCMGENET_RX_DMA_CTRL,
                              BCMGENET_DMA_ENABLE);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_wait_disabled(base + BCMGENET_RX_DMA_STATUS);
  if (ret < 0)
    {
      return ret;
    }

  return bcmgenet_clear_enable(base + BCMGENET_MAC_CMD,
                               BCMGENET_MAC_TX_ENABLE);
}

static int bcmgenet_dma_check_base(uintptr_t base)
{
  if (base == 0 || (base & 3u) != 0 ||
      base > UINTPTR_MAX - BCMGENET_TX_DMA_BURST)
    {
      return -EINVAL;
    }

  return 0;
}

static int bcmgenet_dma_inactive(uintptr_t base)
{
  if ((getreg32(base + BCMGENET_RX_DMA_CTRL) & BCMGENET_DMA_ENABLE) != 0 ||
      (getreg32(base + BCMGENET_TX_DMA_CTRL) & BCMGENET_DMA_ENABLE) != 0 ||
      (getreg32(base + BCMGENET_RX_DMA_STATUS) & BCMGENET_DMA_DISABLED) == 0 ||
      (getreg32(base + BCMGENET_TX_DMA_STATUS) & BCMGENET_DMA_DISABLED) == 0)
    {
      return -EBUSY;
    }

  return (getreg32(base + BCMGENET_MAC_CMD) & BCMGENET_MAC_SW_RESET) != 0 ?
         -EBUSY : 0;
}

int bcmgenet_dma_irq_configure(uintptr_t base, int enable)
{
  uint32_t mask;
  int ret = bcmgenet_dma_check_base(base);

  if (ret < 0 || (enable != 0 && enable != 1))
    {
      return -EINVAL;
    }

  putreg32(BCMGENET_IRQ_DMA_DONE, base + BCMGENET_INTRL2_0_MASK_SET);
  if (enable != 0)
    {
      putreg32(BCMGENET_IRQ_DMA_DONE, base + BCMGENET_INTRL2_0_MASK_CLEAR);
    }

  ARM64_DSB();
  mask = getreg32(base + BCMGENET_INTRL2_0_MASK_STATUS) &
         BCMGENET_IRQ_DMA_DONE;
  return mask == (enable != 0 ? 0u : BCMGENET_IRQ_DMA_DONE) ? 0 : -EIO;
}

int bcmgenet_dma_irq_acknowledge(uintptr_t base, uint32_t *pending)
{
  uint32_t status;
  uint32_t mask;
  int ret = bcmgenet_dma_check_base(base);

  if (ret < 0 || pending == NULL)
    {
      return -EINVAL;
    }

  status = getreg32(base + BCMGENET_INTRL2_0_STATUS);
  if (status == UINT32_MAX)
    {
      return -EIO;
    }

  mask = getreg32(base + BCMGENET_INTRL2_0_MASK_STATUS);
  status &= ~mask & BCMGENET_IRQ_DMA_DONE;
  putreg32(status, base + BCMGENET_INTRL2_0_CLEAR);
  ARM64_DSB();
  *pending = status;
  return 0;
}

static int bcmgenet_dma_stopped(uintptr_t base)
{
  if ((getreg32(base + BCMGENET_MAC_CMD) &
       (BCMGENET_MAC_RX_ENABLE | BCMGENET_MAC_TX_ENABLE)) != 0)
    {
      return -EBUSY;
    }

  return bcmgenet_dma_inactive(base);
}

static int bcmgenet_dma_wait_enabled(uintptr_t status_address)
{
  unsigned int elapsed;

  for (elapsed = 0; elapsed < BCMGENET_TIMEOUT_US;
       elapsed += BCMGENET_POLL_US)
    {
      uint32_t status = getreg32(status_address);

      if (status == UINT32_MAX)
        {
          return -EIO;
        }

      if ((status & BCMGENET_DMA_DISABLED) == 0)
        {
          return 0;
        }

      up_udelay(BCMGENET_POLL_US);
    }

  return -ETIMEDOUT;
}

int bcmgenet_dma_prepare_umac(uintptr_t base)
{
  uint32_t value;
  int ret;

  ret = bcmgenet_dma_check_base(base);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_dma_stopped(base);
  if (ret < 0)
    {
      return ret;
    }

  value = getreg32(base + BCMGENET_RBUF_FLUSH_CTRL);
  if (value == UINT32_MAX)
    {
      return -EIO;
    }

  putreg32(value | BCMGENET_RBUF_FLUSH_ENABLE,
           base + BCMGENET_RBUF_FLUSH_CTRL);
  up_udelay(10);
  putreg32(value & ~BCMGENET_RBUF_FLUSH_ENABLE,
           base + BCMGENET_RBUF_FLUSH_CTRL);
  up_udelay(10);

  putreg32(0, base + BCMGENET_MAC_CMD);
  putreg32(BCMGENET_MAC_SW_RESET | BCMGENET_MAC_LOCAL_LOOP,
           base + BCMGENET_MAC_CMD);
  up_udelay(2);
  putreg32(0, base + BCMGENET_MAC_CMD);

  putreg32(UINT32_MAX, base + BCMGENET_INTRL2_0_MASK_SET);
  putreg32(UINT32_MAX, base + BCMGENET_INTRL2_0_CLEAR);
  putreg32(UINT32_MAX, base + BCMGENET_INTRL2_1_MASK_SET);
  putreg32(UINT32_MAX, base + BCMGENET_INTRL2_1_CLEAR);

  putreg32(BCMGENET_MAC_MIB_RESET, base + BCMGENET_MAC_MIB_CTRL);
  putreg32(0, base + BCMGENET_MAC_MIB_CTRL);
  putreg32(BCMGENET_DMA_MAX_FRAME, base + BCMGENET_MAC_MAX_FRAME_LEN);

  value = getreg32(base + BCMGENET_RBUF_CTRL);
  if (value == UINT32_MAX)
    {
      return -EIO;
    }

  putreg32((value & ~BCMGENET_RBUF_64B_ENABLE) | BCMGENET_RBUF_ALIGN_2B,
           base + BCMGENET_RBUF_CTRL);
  putreg32(1, base + BCMGENET_RBUF_TBUF_SIZE);

  return (getreg32(base + BCMGENET_RBUF_CTRL) &
          (BCMGENET_RBUF_64B_ENABLE | BCMGENET_RBUF_ALIGN_2B)) ==
         BCMGENET_RBUF_ALIGN_2B ? 0 : -EIO;
}

int bcmgenet_dma_ring16_setup(struct bcmgenet_dma_ring16_s *ring,
                              uintptr_t base, uintptr_t rx_buffer,
                              unsigned long long rx_dma,
                              uintptr_t tx_buffer,
                              unsigned long long tx_dma)
{
  const unsigned long long total =
    (unsigned long long)BCMGENET_DMA_DESCS * BCMGENET_DMA_BUFFER_SIZE;
  unsigned int i;
  unsigned int rx_cons;
  unsigned int tx_cons;
  int ret;

  if (ring == NULL || rx_buffer == 0 || tx_buffer == 0)
    {
      return -EINVAL;
    }

  ret = bcmgenet_dma_check_base(base);
  if (ret < 0)
    {
      return ret;
    }

  if (((uintptr_t)rx_buffer & 63u) != 0 || ((uintptr_t)tx_buffer & 63u) != 0 ||
      (rx_dma & 63u) != 0 || (tx_dma & 63u) != 0 ||
      rx_dma > ~0ull - total ||
      rx_buffer > UINTPTR_MAX - (uintptr_t)total ||
      tx_buffer > UINTPTR_MAX - BCMGENET_DMA_BUFFER_SIZE ||
      tx_dma > ~0ull - BCMGENET_DMA_BUFFER_SIZE)
    {
      return -EINVAL;
    }

  ret = bcmgenet_dma_stopped(base);
  if (ret < 0)
    {
      return ret;
    }

  up_flush_dcache(rx_buffer, rx_buffer + (uintptr_t)total);

  for (i = 0; i < BCMGENET_DMA_DESCS; i++)
    {
      unsigned long long address =
        rx_dma + (unsigned long long)i * BCMGENET_DMA_BUFFER_SIZE;
      uintptr_t descriptor = base + BCMGENET_RX_DMA_DESC_BASE +
                             i * BCMGENET_DMA_DESC_SIZE;

      putreg32((uint32_t)address,
               descriptor + BCMGENET_DMA_DESC_ADDR_LO);
      putreg32((uint32_t)(address >> 32),
               descriptor + BCMGENET_DMA_DESC_ADDR_HI);
      putreg32((BCMGENET_DMA_BUFFER_SIZE << BCMGENET_DMA_BUF_LEN_SHIFT) |
               BCMGENET_DMA_OWN, descriptor + BCMGENET_DMA_DESC_STATUS);
    }

  ARM64_DSB();

  putreg32(BCMGENET_DMA_MAX_BURST, base + BCMGENET_RX_DMA_BURST);
  putreg32(0, base + BCMGENET_RX_DMA_RING16 +
                BCMGENET_DMA_START_ADDR);
  putreg32(0, base + BCMGENET_RX_DMA_RING16 +
                BCMGENET_DMA_START_ADDR_HI);
  putreg32(0, base + BCMGENET_RX_DMA_RING16 +
                BCMGENET_DMA_END_ADDR_HI);
  putreg32(BCMGENET_DMA_RING_WORDS, base + BCMGENET_RX_DMA_RING16 +
                BCMGENET_DMA_END_ADDR);
  putreg32(0, base + BCMGENET_RX_DMA_RING16 +
                BCMGENET_RX_DMA_WRITE_PTR);
  putreg32(0, base + BCMGENET_RX_DMA_RING16 +
                BCMGENET_RX_DMA_WRITE_PTR_HI);
  putreg32(0, base + BCMGENET_RX_DMA_RING16 +
                BCMGENET_RX_DMA_READ_PTR);
  putreg32(0, base + BCMGENET_RX_DMA_RING16 +
                BCMGENET_RX_DMA_READ_PTR_HI);

  rx_cons = getreg32(base + BCMGENET_RX_DMA_RING16 +
                     BCMGENET_RX_DMA_PROD_INDEX);
  if (rx_cons == UINT32_MAX)
    {
      return -EIO;
    }

  rx_cons &= 0xffffu;
  putreg32(rx_cons, base + BCMGENET_RX_DMA_RING16 +
                BCMGENET_RX_DMA_CONS_INDEX);
  putreg32((BCMGENET_DMA_DESCS << BCMGENET_DMA_RING_SIZE_SHIFT) |
           BCMGENET_DMA_BUFFER_SIZE,
           base + BCMGENET_RX_DMA_RING16 + BCMGENET_DMA_RING_BUF_SIZE);
  putreg32(BCMGENET_DMA_FC_THRESH,
           base + BCMGENET_RX_DMA_RING16 + BCMGENET_DMA_FLOW_PERIOD);
  putreg32(1, base + BCMGENET_RX_DMA_RING16 + BCMGENET_DMA_MBUF_DONE);
  putreg32(BCMGENET_DMA_RING16_CFG, base + BCMGENET_RX_DMA_RING_CFG);

  putreg32(BCMGENET_DMA_MAX_BURST, base + BCMGENET_TX_DMA_BURST);
  putreg32(0, base + BCMGENET_TX_DMA_RING16 +
                BCMGENET_DMA_START_ADDR);
  putreg32(0, base + BCMGENET_TX_DMA_RING16 +
                BCMGENET_DMA_START_ADDR_HI);
  putreg32(0, base + BCMGENET_TX_DMA_RING16 +
                BCMGENET_DMA_END_ADDR_HI);
  putreg32(BCMGENET_DMA_RING_WORDS, base + BCMGENET_TX_DMA_RING16 +
                BCMGENET_DMA_END_ADDR);
  putreg32(0, base + BCMGENET_TX_DMA_RING16 +
                BCMGENET_TX_DMA_READ_PTR);
  putreg32(0, base + BCMGENET_TX_DMA_RING16 +
                BCMGENET_TX_DMA_READ_PTR_HI);
  putreg32(0, base + BCMGENET_TX_DMA_RING16 +
                BCMGENET_TX_DMA_WRITE_PTR);
  putreg32(0, base + BCMGENET_TX_DMA_RING16 +
                BCMGENET_TX_DMA_WRITE_PTR_HI);

  tx_cons = getreg32(base + BCMGENET_TX_DMA_RING16 +
                     BCMGENET_TX_DMA_CONS_INDEX);
  if (tx_cons == UINT32_MAX)
    {
      return -EIO;
    }

  tx_cons &= 0xffffu;
  putreg32(tx_cons, base + BCMGENET_TX_DMA_RING16 +
                BCMGENET_TX_DMA_PROD_INDEX);
  putreg32(1, base + BCMGENET_TX_DMA_RING16 +
                BCMGENET_DMA_MBUF_DONE);
  putreg32(0, base + BCMGENET_TX_DMA_RING16 +
                BCMGENET_DMA_FLOW_PERIOD);
  putreg32((BCMGENET_DMA_DESCS << BCMGENET_DMA_RING_SIZE_SHIFT) |
           BCMGENET_DMA_BUFFER_SIZE,
           base + BCMGENET_TX_DMA_RING16 + BCMGENET_DMA_RING_BUF_SIZE);
  putreg32(BCMGENET_DMA_RING16_CFG, base + BCMGENET_TX_DMA_RING_CFG);

  ring->base = base;
  ring->rx_buffer = rx_buffer;
  ring->rx_dma = rx_dma;
  ring->tx_buffer = tx_buffer;
  ring->tx_dma = tx_dma;
  ring->rx_index = rx_cons & 0xffu;
  ring->tx_index = tx_cons & 0xffu;
  ring->rx_cons = rx_cons;
  ring->tx_prod = tx_cons;
  ring->started = 0;
  return 0;
}

int bcmgenet_dma_ring16_start(struct bcmgenet_dma_ring16_s *ring)
{
  uintptr_t base;
  int ret;

  if (ring == NULL || ring->started != 0)
    {
      return ring == NULL ? -EINVAL : -EBUSY;
    }

  base = ring->base;
  ret = bcmgenet_dma_check_base(base);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_dma_inactive(base);
  if (ret < 0)
    {
      return ret;
    }

  putreg32(BCMGENET_DMA_ENABLE | BCMGENET_DMA_RING16_ENABLE,
           base + BCMGENET_TX_DMA_CTRL);
  putreg32(BCMGENET_DMA_ENABLE | BCMGENET_DMA_RING16_ENABLE,
           base + BCMGENET_RX_DMA_CTRL);

  ret = bcmgenet_dma_wait_enabled(base + BCMGENET_TX_DMA_STATUS);
  if (ret < 0)
    {
      return ret;
    }

  ret = bcmgenet_dma_wait_enabled(base + BCMGENET_RX_DMA_STATUS);
  if (ret < 0)
    {
      return ret;
    }

  ring->started = 1;
  return 0;
}

int bcmgenet_dma_ring16_send(struct bcmgenet_dma_ring16_s *ring,
                             const unsigned char *frame,
                             unsigned int length, unsigned int timeout_us)
{
  unsigned long long dma = ring != NULL ? ring->tx_dma : 0;
  uintptr_t descriptor;
  uint32_t status;
  uint32_t old_cons;
  uint32_t next_prod;
  uint32_t len_stat;
  unsigned int i;
  unsigned int elapsed;

  if (ring == NULL || ring->started == 0 || frame == NULL ||
      length == 0 || length > BCMGENET_DMA_MAX_FRAME || timeout_us == 0)
    {
      return -EINVAL;
    }

  /* The single TX buffer belongs to hardware until the previous producer
   * has been consumed. Never overwrite it after a timed-out submission.
   */

  status = getreg32(ring->base + BCMGENET_TX_DMA_RING16 +
                    BCMGENET_TX_DMA_CONS_INDEX);
  if (status == UINT32_MAX)
    {
      return -EIO;
    }

  if ((status & 0xffffu) != ring->tx_prod)
    {
      return -EBUSY;
    }

  for (i = 0; i < length; i++)
    {
      ((volatile unsigned char *)ring->tx_buffer)[i] = frame[i];
    }

  up_clean_dcache(ring->tx_buffer,
                  ring->tx_buffer + BCMGENET_DMA_BUFFER_SIZE);

  descriptor = ring->base + BCMGENET_TX_DMA_DESC_BASE +
               ring->tx_index * BCMGENET_DMA_DESC_SIZE;
  len_stat = (length << BCMGENET_DMA_BUF_LEN_SHIFT) |
             (BCMGENET_DMA_TX_QTAG_MASK << BCMGENET_DMA_TX_QTAG_SHIFT) |
             BCMGENET_DMA_TX_APPEND_CRC | BCMGENET_DMA_SOP |
             BCMGENET_DMA_EOP;

  putreg32((uint32_t)dma, descriptor + BCMGENET_DMA_DESC_ADDR_LO);
  putreg32((uint32_t)(dma >> 32), descriptor + BCMGENET_DMA_DESC_ADDR_HI);
  putreg32(len_stat, descriptor + BCMGENET_DMA_DESC_STATUS);
  ARM64_DSB();

  old_cons = ring->tx_prod;
  next_prod = (old_cons + 1) & 0xffffu;
  ring->tx_prod = next_prod;
  ring->tx_index = (ring->tx_index + 1) & 0xffu;
  putreg32(next_prod, ring->base + BCMGENET_TX_DMA_RING16 +
                     BCMGENET_TX_DMA_PROD_INDEX);

  for (elapsed = 0; ; )
    {
      status = getreg32(ring->base + BCMGENET_TX_DMA_RING16 +
                        BCMGENET_TX_DMA_CONS_INDEX);
      if (status == UINT32_MAX)
        {
          ring->started = 0;
          return -EIO;
        }

      if ((status & 0xffffu) == next_prod)
        {
          return 0;
        }

      if ((status & 0xffffu) != old_cons)
        {
          ring->started = 0;
          return -EIO;
        }

      if (elapsed >= timeout_us)
        {
          ring->started = 0;
          return -ETIMEDOUT;
        }

      up_udelay(BCMGENET_POLL_US);
      elapsed += BCMGENET_POLL_US;
    }
}

int bcmgenet_dma_ring16_receive(struct bcmgenet_dma_ring16_s *ring,
                                const unsigned char **frame,
                                unsigned int *length,
                                unsigned int timeout_us)
{
  uintptr_t descriptor;
  uintptr_t buffer;
  uint32_t status;
  uint32_t flags;
  uint32_t len;
  unsigned int index;
  unsigned int elapsed;

  if (ring == NULL || ring->started == 0 || frame == NULL ||
      length == NULL || timeout_us == 0)
    {
      return -EINVAL;
    }

  for (elapsed = 0; ; )
    {
      status = getreg32(ring->base + BCMGENET_RX_DMA_RING16 +
                        BCMGENET_RX_DMA_PROD_INDEX);
      if (status == UINT32_MAX)
        {
          return -EIO;
        }

      if ((status & 0xffffu) != ring->rx_cons)
        {
          if (((status - ring->rx_cons) & 0xffffu) > BCMGENET_DMA_DESCS)
            {
              return -EOVERFLOW;
            }

          break;
        }

      if (elapsed >= timeout_us)
        {
          return -ETIMEDOUT;
        }

      up_udelay(BCMGENET_POLL_US);
      elapsed += BCMGENET_POLL_US;
    }

  ARM64_DMB();
  index = ring->rx_cons & 0xffu;
  descriptor = ring->base + BCMGENET_RX_DMA_DESC_BASE +
               index * BCMGENET_DMA_DESC_SIZE;
  status = getreg32(descriptor + BCMGENET_DMA_DESC_STATUS);
  if (status == UINT32_MAX)
    {
      return -EIO;
    }

  flags = status & 0xffffu;
  len = (status >> BCMGENET_DMA_BUF_LEN_SHIFT) &
        BCMGENET_DMA_BUF_LEN_MASK;
  if ((flags & BCMGENET_DMA_OWN) != 0)
    {
      return -EIO;
    }

  if ((flags & (BCMGENET_DMA_SOP | BCMGENET_DMA_EOP)) !=
        (BCMGENET_DMA_SOP | BCMGENET_DMA_EOP) ||
      (flags & BCMGENET_DMA_RX_ERROR_MASK) != 0 ||
      len < BCMGENET_DMA_RX_OFFSET || len > BCMGENET_DMA_BUFFER_SIZE)
    {
      return -EBADMSG;
    }

  buffer = ring->rx_buffer + index * BCMGENET_DMA_BUFFER_SIZE;
  up_invalidate_dcache(buffer, buffer + BCMGENET_DMA_BUFFER_SIZE);
  *frame = (const unsigned char *)buffer + BCMGENET_DMA_RX_OFFSET;
  *length = len - BCMGENET_DMA_RX_OFFSET;
  return 0;
}

int bcmgenet_dma_ring16_consume(struct bcmgenet_dma_ring16_s *ring)
{
  uintptr_t buffer;
  uint32_t producer;

  if (ring == NULL || ring->started == 0)
    {
      return -EINVAL;
    }

  producer = getreg32(ring->base + BCMGENET_RX_DMA_RING16 +
                      BCMGENET_RX_DMA_PROD_INDEX);
  if (producer == UINT32_MAX)
    {
      return -EIO;
    }

  if ((producer & 0xffffu) == ring->rx_cons)
    {
      return -EAGAIN;
    }

  if (((producer - ring->rx_cons) & 0xffffu) > BCMGENET_DMA_DESCS)
    {
      return -EOVERFLOW;
    }

  buffer = ring->rx_buffer +
           (ring->rx_cons & 0xffu) * BCMGENET_DMA_BUFFER_SIZE;
  up_flush_dcache(buffer, buffer + BCMGENET_DMA_BUFFER_SIZE);
  ARM64_DSB();
  ring->rx_cons = (ring->rx_cons + 1) & 0xffffu;
  ring->rx_index = ring->rx_cons & 0xffu;
  putreg32(ring->rx_cons, ring->base + BCMGENET_RX_DMA_RING16 +
                BCMGENET_RX_DMA_CONS_INDEX);
  return 0;
}
