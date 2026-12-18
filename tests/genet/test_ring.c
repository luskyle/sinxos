/****************************************************************************
 * tests/genet/test_ring.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/libs/cache.h"
#include "drivers/net/bcmgenet/bcmgenet_dma.h"
#include "drivers/net/bcmgenet/bcmgenet_regs.h"

#define BASE 0xfd580000u
#define RX_DMA 0x0000000212345000ULL
#define TX_DMA 0x0000000323456000ULL

static uint32_t registers[0x5050u / 4];
static unsigned int udelays;
static unsigned int clean_count;
static unsigned int invalidate_count;
static unsigned int flush_count;
static uintptr_t last_cache_start;
static uintptr_t last_cache_end;
static uint32_t tx_prod_written;
static int tx_complete;
static int tx_read_error;
static int stall_enable;
static int read_error_offset;
static unsigned int mac_cmd_writes;
static uint32_t mac_cmd_log[4];

static unsigned char rx_memory[BCMGENET_DMA_DESCS * BCMGENET_DMA_BUFFER_SIZE]
  __attribute__((aligned(64)));
static unsigned char tx_memory[BCMGENET_DMA_BUFFER_SIZE]
  __attribute__((aligned(64)));

uint32_t getreg32(unsigned long address)
{
  unsigned int offset;

  assert(address >= BASE && address - BASE < sizeof(registers));
  assert((address & 3u) == 0);
  offset = (unsigned int)(address - BASE);
  if ((int)offset == read_error_offset ||
      (address == BASE + BCMGENET_TX_DMA_RING16 +
                       BCMGENET_TX_DMA_CONS_INDEX && tx_read_error))
    {
      return UINT32_MAX;
    }

  return registers[offset / 4];
}

void putreg32(uint32_t value, unsigned long address)
{
  unsigned int offset;

  assert(address >= BASE && address - BASE < sizeof(registers));
  assert((address & 3u) == 0);
  offset = (unsigned int)(address - BASE);
  if (offset == BCMGENET_MAC_CMD && mac_cmd_writes < 4)
    {
      mac_cmd_log[mac_cmd_writes++] = value;
    }

  registers[offset / 4] = value;
  if (offset == BCMGENET_INTRL2_0_MASK_SET)
    {
      registers[BCMGENET_INTRL2_0_MASK_STATUS / 4] |= value;
    }
  else if (offset == BCMGENET_INTRL2_0_MASK_CLEAR)
    {
      registers[BCMGENET_INTRL2_0_MASK_STATUS / 4] &= ~value;
    }
  else if (offset == BCMGENET_INTRL2_0_CLEAR)
    {
      registers[BCMGENET_INTRL2_0_STATUS / 4] &= ~value;
    }

  if (offset == BCMGENET_RX_DMA_CTRL)
    {
      registers[BCMGENET_RX_DMA_STATUS / 4] =
        (value & BCMGENET_DMA_ENABLE) != 0 && !stall_enable ? 0 : 1;
    }
  else if (offset == BCMGENET_TX_DMA_CTRL)
    {
      registers[BCMGENET_TX_DMA_STATUS / 4] =
        (value & BCMGENET_DMA_ENABLE) != 0 && !stall_enable ? 0 : 1;
    }
  else if (offset == BCMGENET_TX_DMA_RING16 +
                     BCMGENET_TX_DMA_PROD_INDEX)
    {
      tx_prod_written = value;
      if (tx_complete)
        {
          registers[(BCMGENET_TX_DMA_RING16 +
                     BCMGENET_TX_DMA_CONS_INDEX) / 4] = value;
        }
    }
}

void up_udelay(unsigned int microseconds)
{
  assert(microseconds == 10 || microseconds == 2);
  udelays++;
}

void up_mdelay(unsigned int milliseconds)
{
  (void)milliseconds;
}

void up_clean_dcache(uintptr_t start, uintptr_t end)
{
  clean_count++;
  last_cache_start = start;
  last_cache_end = end;
}

void up_invalidate_dcache(uintptr_t start, uintptr_t end)
{
  invalidate_count++;
  last_cache_start = start;
  last_cache_end = end;
}

void up_flush_dcache(uintptr_t start, uintptr_t end)
{
  flush_count++;
  last_cache_start = start;
  last_cache_end = end;
}

static void reset_mock(void)
{
  memset(registers, 0, sizeof(registers));
  memset(rx_memory, 0x5a, sizeof(rx_memory));
  memset(tx_memory, 0x5a, sizeof(tx_memory));
  registers[BCMGENET_MAC_CMD / 4] = 0x8;
  registers[BCMGENET_MAC_MAX_FRAME_LEN / 4] = 0x4b0;
  registers[BCMGENET_RBUF_CTRL / 4] = BCMGENET_RBUF_64B_ENABLE;
  registers[BCMGENET_RX_DMA_STATUS / 4] = BCMGENET_DMA_DISABLED;
  registers[BCMGENET_TX_DMA_STATUS / 4] = BCMGENET_DMA_DISABLED;
  registers[BCMGENET_INTRL2_0_MASK_STATUS / 4] = UINT32_MAX;
  registers[(BCMGENET_RX_DMA_RING16 +
             BCMGENET_RX_DMA_PROD_INDEX) / 4] = 0x00000005;
  registers[(BCMGENET_TX_DMA_RING16 +
             BCMGENET_TX_DMA_CONS_INDEX) / 4] = 0x00000003;
  udelays = clean_count = invalidate_count = flush_count = 0;
  last_cache_start = last_cache_end = 0;
  tx_prod_written = 0;
  tx_complete = 1;
  tx_read_error = 0;
  stall_enable = 0;
  read_error_offset = -1;
  mac_cmd_writes = 0;
  memset(mac_cmd_log, 0, sizeof(mac_cmd_log));
}

static void test_prepare_umac(void)
{
  reset_mock();
  assert(bcmgenet_dma_prepare_umac(0) == -EINVAL);
  assert(bcmgenet_dma_prepare_umac(BASE + 1) == -EINVAL);
  assert(bcmgenet_dma_prepare_umac(UINTPTR_MAX - 3) == -EINVAL);

  reset_mock();
  registers[BCMGENET_MAC_CMD / 4] |= BCMGENET_MAC_TX_ENABLE;
  assert(bcmgenet_dma_prepare_umac(BASE) == -EBUSY);
  registers[BCMGENET_MAC_CMD / 4] = 0x8;

  registers[BCMGENET_RX_DMA_CTRL / 4] = BCMGENET_DMA_ENABLE;
  assert(bcmgenet_dma_prepare_umac(BASE) == -EBUSY);
  registers[BCMGENET_RX_DMA_CTRL / 4] = 0;
  registers[BCMGENET_RX_DMA_STATUS / 4] = 0;
  assert(bcmgenet_dma_prepare_umac(BASE) == -EBUSY);
  registers[BCMGENET_RX_DMA_STATUS / 4] = BCMGENET_DMA_DISABLED;
  registers[BCMGENET_MAC_CMD / 4] |= BCMGENET_MAC_SW_RESET;
  assert(bcmgenet_dma_prepare_umac(BASE) == -EBUSY);

  reset_mock();
  assert(bcmgenet_dma_prepare_umac(BASE) == 0);
  assert(mac_cmd_writes == 3);
  assert(mac_cmd_log[0] == 0);
  assert(mac_cmd_log[1] ==
         (BCMGENET_MAC_SW_RESET | BCMGENET_MAC_LOCAL_LOOP));
  assert(mac_cmd_log[2] == 0);
  assert(registers[BCMGENET_MAC_CMD / 4] == 0);
  assert(registers[BCMGENET_MAC_MIB_CTRL / 4] == 0);
  assert(registers[BCMGENET_MAC_MAX_FRAME_LEN / 4] ==
         BCMGENET_DMA_MAX_FRAME);
  assert((registers[BCMGENET_RBUF_CTRL / 4] &
          (BCMGENET_RBUF_64B_ENABLE | BCMGENET_RBUF_ALIGN_2B)) ==
         BCMGENET_RBUF_ALIGN_2B);
  assert(registers[BCMGENET_RBUF_TBUF_SIZE / 4] == 1);
  assert(registers[BCMGENET_INTRL2_0_MASK_SET / 4] == UINT32_MAX);
  assert(registers[BCMGENET_INTRL2_0_CLEAR / 4] == UINT32_MAX);
  assert(registers[BCMGENET_INTRL2_1_MASK_SET / 4] == UINT32_MAX);
  assert(registers[BCMGENET_INTRL2_1_CLEAR / 4] == UINT32_MAX);
  assert(udelays == 3);

  reset_mock();
  registers[BCMGENET_RBUF_FLUSH_CTRL / 4] = UINT32_MAX;
  assert(bcmgenet_dma_prepare_umac(BASE) == -EIO);
  reset_mock();
  registers[BCMGENET_RBUF_CTRL / 4] = UINT32_MAX;
  assert(bcmgenet_dma_prepare_umac(BASE) == -EIO);
  reset_mock();
  registers[BCMGENET_RBUF_CTRL / 4] = 0xffffffffu;
  read_error_offset = BCMGENET_RBUF_CTRL;
  assert(bcmgenet_dma_prepare_umac(BASE) == -EIO);
}

static void check_setup_success(const struct bcmgenet_dma_ring16_s *ring)
{
  unsigned int i;

  assert(flush_count == 1);
  assert(last_cache_start == (uintptr_t)rx_memory);
  assert(last_cache_end == (uintptr_t)rx_memory + sizeof(rx_memory));
  assert(registers[BCMGENET_RX_DMA_BURST / 4] == BCMGENET_DMA_MAX_BURST);
  assert(registers[BCMGENET_TX_DMA_BURST / 4] == BCMGENET_DMA_MAX_BURST);
  assert(registers[(BCMGENET_RX_DMA_RING16 +
                    BCMGENET_DMA_START_ADDR) / 4] == 0);
  assert(registers[(BCMGENET_RX_DMA_RING16 +
                    BCMGENET_DMA_END_ADDR) / 4] == BCMGENET_DMA_RING_WORDS);
  assert(registers[(BCMGENET_TX_DMA_RING16 +
                    BCMGENET_DMA_END_ADDR) / 4] == BCMGENET_DMA_RING_WORDS);
  assert(registers[(BCMGENET_RX_DMA_RING16 +
                    BCMGENET_DMA_RING_BUF_SIZE) / 4] ==
         ((BCMGENET_DMA_DESCS << BCMGENET_DMA_RING_SIZE_SHIFT) |
          BCMGENET_DMA_BUFFER_SIZE));
  assert(registers[(BCMGENET_TX_DMA_RING16 +
                    BCMGENET_DMA_RING_BUF_SIZE) / 4] ==
         ((BCMGENET_DMA_DESCS << BCMGENET_DMA_RING_SIZE_SHIFT) |
          BCMGENET_DMA_BUFFER_SIZE));
  assert(registers[(BCMGENET_RX_DMA_RING16 +
                    BCMGENET_DMA_FLOW_PERIOD) / 4] ==
         BCMGENET_DMA_FC_THRESH);
  assert(registers[(BCMGENET_TX_DMA_RING16 +
                    BCMGENET_DMA_FLOW_PERIOD) / 4] == 0);
  assert(registers[(BCMGENET_TX_DMA_RING16 +
                    BCMGENET_DMA_MBUF_DONE) / 4] == 1);
  assert(registers[(BCMGENET_RX_DMA_RING16 +
                    BCMGENET_DMA_MBUF_DONE) / 4] == 1);
  assert(registers[BCMGENET_RX_DMA_RING_CFG / 4] ==
         BCMGENET_DMA_RING16_CFG);
  assert(registers[BCMGENET_TX_DMA_RING_CFG / 4] ==
         BCMGENET_DMA_RING16_CFG);
  assert(registers[(BCMGENET_RX_DMA_RING16 +
                    BCMGENET_RX_DMA_CONS_INDEX) / 4] == 5);
  assert(registers[(BCMGENET_TX_DMA_RING16 +
                    BCMGENET_TX_DMA_PROD_INDEX) / 4] == 3);
  assert(ring->rx_cons == 5 && ring->rx_index == 5);
  assert(ring->tx_prod == 3 && ring->tx_index == 3);
  assert(ring->started == 0);

  for (i = 0; i < BCMGENET_DMA_DESCS; i++)
    {
      uintptr_t desc = BASE + BCMGENET_RX_DMA_DESC_BASE +
                       i * BCMGENET_DMA_DESC_SIZE;
      unsigned long long addr = RX_DMA +
                                (unsigned long long)i *
                                BCMGENET_DMA_BUFFER_SIZE;
      assert(registers[(desc - BASE) / 4] ==
             ((BCMGENET_DMA_BUFFER_SIZE << BCMGENET_DMA_BUF_LEN_SHIFT) |
              BCMGENET_DMA_OWN));
      assert(registers[(desc - BASE + BCMGENET_DMA_DESC_ADDR_LO) / 4] ==
             (uint32_t)addr);
      assert(registers[(desc - BASE + BCMGENET_DMA_DESC_ADDR_HI) / 4] ==
             (uint32_t)(addr >> 32));
    }
}

static void test_ring_setup(void)
{
  struct bcmgenet_dma_ring16_s ring = { 0 };

  reset_mock();
  assert(bcmgenet_dma_ring16_setup(NULL, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == -EINVAL);
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, 0, RX_DMA,
                                    (uintptr_t)tx_memory,
                                    TX_DMA) == -EINVAL);
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory + 1,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == -EINVAL);
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA + 1, (uintptr_t)tx_memory,
                                    TX_DMA) == -EINVAL);
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    ~0ULL - 63, (uintptr_t)tx_memory,
                                    TX_DMA) == -EINVAL);
  assert(bcmgenet_dma_ring16_setup(&ring, BASE + 1,
                                    (uintptr_t)rx_memory, RX_DMA,
                                    (uintptr_t)tx_memory,
                                    TX_DMA) == -EINVAL);
  registers[BCMGENET_MAC_CMD / 4] |= BCMGENET_MAC_RX_ENABLE;
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == -EBUSY);
  registers[BCMGENET_MAC_CMD / 4] = 0x8;
  registers[BCMGENET_TX_DMA_STATUS / 4] = 0;
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == -EBUSY);

  reset_mock();
  registers[(BCMGENET_RX_DMA_RING16 +
             BCMGENET_RX_DMA_PROD_INDEX) / 4] = UINT32_MAX;
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == -EIO);
  reset_mock();
  registers[(BCMGENET_TX_DMA_RING16 +
             BCMGENET_TX_DMA_CONS_INDEX) / 4] = UINT32_MAX;
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == -EIO);

  reset_mock();
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == 0);
  check_setup_success(&ring);
  assert(ring.base == BASE && ring.rx_dma == RX_DMA &&
         ring.tx_dma == TX_DMA);
}

static void test_ring_start(void)
{
  struct bcmgenet_dma_ring16_s ring = { 0 };

  reset_mock();
  assert(bcmgenet_dma_ring16_start(NULL) == -EINVAL);
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == 0);
  ring.started = 1;
  assert(bcmgenet_dma_ring16_start(&ring) == -EBUSY);
  ring.started = 0;
  registers[BCMGENET_RX_DMA_CTRL / 4] = BCMGENET_DMA_ENABLE;
  assert(bcmgenet_dma_ring16_start(&ring) == -EBUSY);

  reset_mock();
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == 0);
  assert(bcmgenet_dma_ring16_start(&ring) == 0);
  assert(registers[BCMGENET_RX_DMA_CTRL / 4] ==
         (BCMGENET_DMA_ENABLE | BCMGENET_DMA_RING16_ENABLE));
  assert(registers[BCMGENET_TX_DMA_CTRL / 4] ==
         (BCMGENET_DMA_ENABLE | BCMGENET_DMA_RING16_ENABLE));
  assert(ring.started == 1);

  reset_mock();
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == 0);
  stall_enable = 1;
  assert(bcmgenet_dma_ring16_start(&ring) == -ETIMEDOUT);
  assert(ring.started == 0);
  assert(udelays == 500);
}

static void test_ring_send(void)
{
  struct bcmgenet_dma_ring16_s ring = { 0 };
  unsigned char frame[60];
  uintptr_t desc;
  uint32_t expected;
  unsigned int i;

  for (i = 0; i < sizeof(frame); i++)
    {
      frame[i] = (unsigned char)(i ^ 0xa5u);
    }

  reset_mock();
  assert(bcmgenet_dma_ring16_send(NULL, frame, sizeof(frame), 1000) ==
         -EINVAL);
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == 0);
  assert(bcmgenet_dma_ring16_send(&ring, frame, sizeof(frame), 1000) ==
         -EINVAL);

  reset_mock();
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == 0);
  assert(bcmgenet_dma_ring16_start(&ring) == 0);
  clean_count = 0;
  assert(bcmgenet_dma_ring16_send(&ring, NULL, sizeof(frame), 1000) ==
         -EINVAL);
  assert(bcmgenet_dma_ring16_send(&ring, frame, 0, 1000) == -EINVAL);
  assert(bcmgenet_dma_ring16_send(&ring, frame,
                                    BCMGENET_DMA_MAX_FRAME + 1,
                                    1000) == -EINVAL);
  assert(bcmgenet_dma_ring16_send(&ring, frame, sizeof(frame), 0) ==
         -EINVAL);
  assert(clean_count == 0);

  assert(bcmgenet_dma_ring16_send(&ring, frame, sizeof(frame), 1000) == 0);
  assert(clean_count == 1);
  assert(last_cache_start == (uintptr_t)tx_memory);
  assert(last_cache_end == (uintptr_t)tx_memory + sizeof(tx_memory));
  assert(memcmp(tx_memory, frame, sizeof(frame)) == 0);
  desc = BASE + BCMGENET_TX_DMA_DESC_BASE +
         3 * BCMGENET_DMA_DESC_SIZE;
  assert(ring.tx_index == 4 && ring.tx_prod == 4 && tx_prod_written == 4);
  assert(registers[(desc - BASE + BCMGENET_DMA_DESC_ADDR_LO) / 4] ==
         (uint32_t)TX_DMA);
  assert(registers[(desc - BASE + BCMGENET_DMA_DESC_ADDR_HI) / 4] ==
         (uint32_t)(TX_DMA >> 32));
  expected = (sizeof(frame) << BCMGENET_DMA_BUF_LEN_SHIFT) |
             (BCMGENET_DMA_TX_QTAG_MASK << BCMGENET_DMA_TX_QTAG_SHIFT) |
             BCMGENET_DMA_TX_APPEND_CRC | BCMGENET_DMA_SOP |
             BCMGENET_DMA_EOP;
  assert(registers[(desc - BASE) / 4] == expected);

  reset_mock();
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == 0);
  assert(bcmgenet_dma_ring16_start(&ring) == 0);
  tx_complete = 0;
  udelays = 0;
  assert(bcmgenet_dma_ring16_send(&ring, frame, sizeof(frame), 100) ==
         -ETIMEDOUT);
  assert(udelays == 10);
  assert(ring.started == 0);
  clean_count = 0;
  frame[0] ^= 0xffu;
  assert(bcmgenet_dma_ring16_send(&ring, frame, sizeof(frame), 100) ==
         -EINVAL);
  assert(tx_memory[0] != frame[0] && clean_count == 0);

  reset_mock();
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == 0);
  assert(bcmgenet_dma_ring16_start(&ring) == 0);
  tx_read_error = 1;
  assert(bcmgenet_dma_ring16_send(&ring, frame, sizeof(frame), 1000) ==
         -EIO);
}

static void fill_rx(unsigned int index, uint32_t status,
                    const unsigned char *payload, unsigned int length)
{
  uintptr_t desc = BASE + BCMGENET_RX_DMA_DESC_BASE +
                   index * BCMGENET_DMA_DESC_SIZE;
  unsigned char *buffer = rx_memory + index * BCMGENET_DMA_BUFFER_SIZE;

  registers[(desc - BASE) / 4] = status;
  memset(buffer, 0x33, BCMGENET_DMA_BUFFER_SIZE);
  if (payload != NULL && length > 0)
    {
      memcpy(buffer + BCMGENET_DMA_RX_OFFSET, payload, length);
    }
}

static void test_ring_receive(void)
{
  struct bcmgenet_dma_ring16_s ring = { 0 };
  unsigned char payload[60];
  const unsigned char *frame = (const unsigned char *)0x1234;
  unsigned int length = 99;
  unsigned int i;

  for (i = 0; i < sizeof(payload); i++)
    {
      payload[i] = (unsigned char)(0x5a ^ i);
    }

  reset_mock();
  assert(bcmgenet_dma_ring16_receive(NULL, &frame, &length, 1000) ==
         -EINVAL);
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == 0);
  assert(bcmgenet_dma_ring16_receive(&ring, &frame, &length, 1000) ==
         -EINVAL);
  assert(bcmgenet_dma_ring16_start(&ring) == 0);
  assert(bcmgenet_dma_ring16_receive(&ring, NULL, &length, 1000) ==
         -EINVAL);
  assert(bcmgenet_dma_ring16_receive(&ring, &frame, NULL, 1000) ==
         -EINVAL);
  assert(bcmgenet_dma_ring16_receive(&ring, &frame, &length, 0) ==
         -EINVAL);

  assert(bcmgenet_dma_ring16_receive(&ring, &frame, &length, 100) ==
         -ETIMEDOUT);
  assert(frame == (const unsigned char *)0x1234 && length == 99);
  assert(udelays == 10);

  registers[(BCMGENET_RX_DMA_RING16 +
             BCMGENET_RX_DMA_PROD_INDEX) / 4] = 0xffffffffu;
  assert(bcmgenet_dma_ring16_receive(&ring, &frame, &length, 1000) ==
         -EIO);

  reset_mock();
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                    RX_DMA, (uintptr_t)tx_memory,
                                    TX_DMA) == 0);
  assert(bcmgenet_dma_ring16_start(&ring) == 0);
  registers[(BCMGENET_RX_DMA_RING16 +
             BCMGENET_RX_DMA_PROD_INDEX) / 4] = 6;
  fill_rx(5, ((BCMGENET_DMA_RX_OFFSET + sizeof(payload)) <<
              BCMGENET_DMA_BUF_LEN_SHIFT) | BCMGENET_DMA_SOP |
            BCMGENET_DMA_EOP, payload, sizeof(payload));
  invalidate_count = 0;
  assert(bcmgenet_dma_ring16_receive(&ring, &frame, &length, 1000) == 0);
  assert(invalidate_count == 1);
  assert(last_cache_start ==
         (uintptr_t)(rx_memory + 5 * BCMGENET_DMA_BUFFER_SIZE));
  assert(last_cache_end == last_cache_start + BCMGENET_DMA_BUFFER_SIZE);
  assert(frame == rx_memory + 5 * BCMGENET_DMA_BUFFER_SIZE +
                   BCMGENET_DMA_RX_OFFSET);
  assert(length == sizeof(payload));
  assert(memcmp(frame, payload, sizeof(payload)) == 0);
  frame = (const unsigned char *)0x1234;
  length = 99;

  fill_rx(5, ((BCMGENET_DMA_RX_OFFSET + sizeof(payload)) <<
              BCMGENET_DMA_BUF_LEN_SHIFT) | BCMGENET_DMA_OWN |
            BCMGENET_DMA_SOP | BCMGENET_DMA_EOP, payload, sizeof(payload));
  assert(bcmgenet_dma_ring16_receive(&ring, &frame, &length, 1000) == -EIO);
  fill_rx(5, ((BCMGENET_DMA_RX_OFFSET + sizeof(payload)) <<
              BCMGENET_DMA_BUF_LEN_SHIFT) |
            BCMGENET_DMA_SOP, payload, sizeof(payload));
  assert(bcmgenet_dma_ring16_receive(&ring, &frame, &length, 1000) ==
         -EBADMSG);
  fill_rx(5, ((BCMGENET_DMA_RX_OFFSET + sizeof(payload)) <<
              BCMGENET_DMA_BUF_LEN_SHIFT) | 0x2u |
            BCMGENET_DMA_SOP | BCMGENET_DMA_EOP, payload, sizeof(payload));
  assert(bcmgenet_dma_ring16_receive(&ring, &frame, &length, 1000) ==
         -EBADMSG);
  fill_rx(5, (BCMGENET_DMA_RX_OFFSET - 1) << BCMGENET_DMA_BUF_LEN_SHIFT,
          payload, sizeof(payload));
  assert(bcmgenet_dma_ring16_receive(&ring, &frame, &length, 1000) ==
         -EBADMSG);
  fill_rx(5, (BCMGENET_DMA_BUFFER_SIZE + 1) << BCMGENET_DMA_BUF_LEN_SHIFT,
          payload, sizeof(payload));
  assert(bcmgenet_dma_ring16_receive(&ring, &frame, &length, 1000) ==
         -EBADMSG);
  registers[(BCMGENET_RX_DMA_DESC_BASE +
             5 * BCMGENET_DMA_DESC_SIZE) / 4] = UINT32_MAX;
  assert(bcmgenet_dma_ring16_receive(&ring, &frame, &length, 1000) == -EIO);
  assert(frame == (const unsigned char *)0x1234 && length == 99);

  fill_rx(5, ((BCMGENET_DMA_RX_OFFSET + sizeof(payload)) <<
              BCMGENET_DMA_BUF_LEN_SHIFT) |
            BCMGENET_DMA_SOP | BCMGENET_DMA_EOP, payload, sizeof(payload));
  assert(bcmgenet_dma_ring16_consume(NULL) == -EINVAL);
  assert(bcmgenet_dma_ring16_consume(&ring) == 0);
  assert(ring.rx_cons == 6);
  assert(ring.rx_index == 6);
  assert(bcmgenet_dma_ring16_consume(&ring) == -EAGAIN);
  assert(registers[(BCMGENET_RX_DMA_RING16 +
                    BCMGENET_RX_DMA_CONS_INDEX) / 4] == 6);
  ring.started = 0;
  assert(bcmgenet_dma_ring16_consume(&ring) == -EINVAL);
}

static void test_ring_wraps(void)
{
  struct bcmgenet_dma_ring16_s ring = { 0 };
  unsigned char payload[60];
  const unsigned char *received;
  unsigned int length;
  unsigned int attempt;

  reset_mock();
  registers[(BCMGENET_RX_DMA_RING16 +
             BCMGENET_RX_DMA_PROD_INDEX) / 4] = 0xfffeu;
  registers[(BCMGENET_TX_DMA_RING16 +
             BCMGENET_TX_DMA_CONS_INDEX) / 4] = 0xfffeu;
  assert(bcmgenet_dma_ring16_setup(&ring, BASE, (uintptr_t)rx_memory,
                                  RX_DMA, (uintptr_t)tx_memory, TX_DMA) == 0);
  assert(bcmgenet_dma_ring16_start(&ring) == 0);
  for (attempt = 0; attempt < 1025u; attempt++)
    {
      memset(payload, (unsigned char)attempt, sizeof(payload));
      assert(bcmgenet_dma_ring16_send(&ring, payload, sizeof(payload),
                                      100) == 0);
      registers[(BCMGENET_RX_DMA_RING16 +
                 BCMGENET_RX_DMA_PROD_INDEX) / 4] =
        (ring.rx_cons + 1u) & 0xffffu;
      fill_rx(ring.rx_cons & 0xffu,
                ((sizeof(payload) + BCMGENET_DMA_RX_OFFSET) <<
                   BCMGENET_DMA_BUF_LEN_SHIFT) |
                 BCMGENET_DMA_SOP | BCMGENET_DMA_EOP,
                 payload, sizeof(payload));
      assert(bcmgenet_dma_ring16_receive(&ring, &received, &length,
                                         100) == 0);
      assert(length == sizeof(payload));
      assert(memcmp(received, payload, sizeof(payload)) == 0);
      assert(bcmgenet_dma_ring16_consume(&ring) == 0);
    }

  assert(ring.rx_cons == 1023u && ring.tx_prod == 1023u);
  assert(ring.rx_index == 255u && ring.tx_index == 255u);
  registers[(BCMGENET_RX_DMA_RING16 +
             BCMGENET_RX_DMA_PROD_INDEX) / 4] = ring.rx_cons + 257u;
  assert(bcmgenet_dma_ring16_receive(&ring, &received, &length, 100) ==
         -EOVERFLOW);
  assert(bcmgenet_dma_ring16_consume(&ring) == -EOVERFLOW);
  registers[(BCMGENET_TX_DMA_RING16 +
             BCMGENET_TX_DMA_CONS_INDEX) / 4] = ring.tx_prod - 1u;
  clean_count = 0;
  assert(bcmgenet_dma_ring16_send(&ring, payload, sizeof(payload), 100) ==
         -EBUSY);
  assert(clean_count == 0);
}

static void test_completion_irq(void)
{
  uint32_t pending = 0x1234u;

  reset_mock();
  assert(bcmgenet_dma_irq_configure(0, 1) == -EINVAL);
  assert(bcmgenet_dma_irq_configure(BASE, 2) == -EINVAL);
  assert(bcmgenet_dma_irq_acknowledge(BASE, NULL) == -EINVAL);
  assert(bcmgenet_dma_irq_acknowledge(0, &pending) == -EINVAL);
  registers[BCMGENET_INTRL2_0_STATUS / 4] = BCMGENET_IRQ_DMA_DONE | 0x80u;
  assert(bcmgenet_dma_irq_acknowledge(BASE, &pending) == 0);
  assert(pending == 0);
  assert(bcmgenet_dma_irq_configure(BASE, 1) == 0);
  assert(registers[BCMGENET_INTRL2_0_MASK_STATUS / 4] ==
         (UINT32_MAX & ~BCMGENET_IRQ_DMA_DONE));
  assert(registers[BCMGENET_INTRL2_0_STATUS / 4] ==
         (BCMGENET_IRQ_DMA_DONE | 0x80u));
  assert(bcmgenet_dma_irq_acknowledge(BASE, &pending) == 0);
  assert(pending == BCMGENET_IRQ_DMA_DONE);
  assert(registers[BCMGENET_INTRL2_0_STATUS / 4] == 0x80u);
  assert(bcmgenet_dma_irq_configure(BASE, 0) == 0);
  assert(registers[BCMGENET_INTRL2_0_MASK_STATUS / 4] == UINT32_MAX);
  registers[BCMGENET_INTRL2_0_STATUS / 4] = UINT32_MAX;
  pending = 0x1234u;
  assert(bcmgenet_dma_irq_acknowledge(BASE, &pending) == -EIO);
  assert(pending == 0x1234u);
  read_error_offset = BCMGENET_INTRL2_0_MASK_STATUS;
  assert(bcmgenet_dma_irq_configure(BASE, 1) == -EIO);
}

int main(void)
{
  test_prepare_umac();
  test_ring_setup();
  test_ring_start();
  test_ring_send();
  test_ring_receive();
  test_ring_wraps();
  test_completion_irq();
  puts("GENET DMA ring tests passed.");
  return 0;
}
