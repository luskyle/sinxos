/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet_physical_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos-conf.h"

#include <arch/chip/chip.h>
#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "drivers/net/bcmgenet/bcmgenet_dma.h"
#include "drivers/net/bcmgenet/bcmgenet_mac.h"
#include "drivers/net/bcmgenet/bcmgenet_regs.h"
#include "raspi4b_genet.h"

#ifdef CONFIG_RASPI4B_GENET_IRQ_SELFTEST
#  include "sinxos/arch/irq.h"
#  include "sinxos/fcntl.h"
#  include "sinxos/fs/fs.h"
#  include "sinxos/libs/timers/watchdog.h"
#  define GENET_PHYSICAL_ROUNDS 513u

struct genet_irq_test_s
{
  uintptr_t base;
  volatile unsigned int rx;
  volatile unsigned int tx;
  volatile unsigned int errors;
};

static int raspi4b_genet_test_irq(int irq, void *context, void *arg)
{
  struct genet_irq_test_s *state = arg;
  uint32_t pending;
  int ret;

  (void)irq;
  (void)context;
  ret = bcmgenet_dma_irq_acknowledge(state->base, &pending);
  if (ret < 0)
    {
      state->errors++;
      (void)bcmgenet_dma_irq_configure(state->base, 0);
      return 0;
    }

  if ((pending & BCMGENET_IRQ_RXDMA_DONE) != 0)
    {
      state->rx++;
    }

  if ((pending & BCMGENET_IRQ_TXDMA_DONE) != 0)
    {
      state->tx++;
    }

  return 0;
}
#else
#  define GENET_PHYSICAL_ROUNDS 1u
#endif

#define GENET_PHYSICAL_FRAME_LEN 60u
#define GENET_PHYSICAL_TIMEOUT_US 200000u
#define GENET_PHYSICAL_RX_FRAMES 16u
#define GENET_PHYSICAL_RX_BYTES \
  (BCMGENET_DMA_DESCS * BCMGENET_DMA_BUFFER_SIZE)

static const unsigned char g_genet_local_ip[4] =
{
  192, 168, 1, 3
};

static const unsigned char g_genet_peer_ip[4] =
{
  192, 168, 1, 2
};

static void raspi4b_genet_arp_request(unsigned char frame[60],
                                      const unsigned char address[6])
{
  memset(frame, 0, GENET_PHYSICAL_FRAME_LEN);
  memset(frame, 0xff, 6);
  memcpy(frame + 6, address, 6);
  frame[12] = 0x08;
  frame[13] = 0x06;
  frame[14] = 0x00;
  frame[15] = 0x01;
  frame[16] = 0x08;
  frame[17] = 0x00;
  frame[18] = 6;
  frame[19] = 4;
  frame[20] = 0x00;
  frame[21] = 0x01;
  memcpy(frame + 22, address, 6);
  memcpy(frame + 28, g_genet_local_ip, 4);
  memcpy(frame + 38, g_genet_peer_ip, 4);
}

static int raspi4b_genet_arp_reply(const unsigned char *frame,
                                   unsigned int length,
                                   const unsigned char address[6],
                                   unsigned char peer[6])
{
  if (length < 42 || memcmp(frame, address, 6) != 0 ||
      frame[12] != 0x08 || frame[13] != 0x06 ||
      frame[14] != 0x00 || frame[15] != 0x01 ||
      frame[16] != 0x08 || frame[17] != 0x00 ||
      frame[18] != 6 || frame[19] != 4 ||
      frame[20] != 0x00 || frame[21] != 0x02 ||
      (frame[22] & 1u) != 0 ||
      memcmp(frame + 6, frame + 22, 6) != 0 ||
      memcmp(frame + 28, g_genet_peer_ip, 4) != 0 ||
      memcmp(frame + 32, address, 6) != 0 ||
      memcmp(frame + 38, g_genet_local_ip, 4) != 0)
    {
      return 0;
    }

  memcpy(peer, frame + 22, 6);
  return 1;
}

int raspi4b_genet_physical_selftest(
  const void *fdt, unsigned int fdt_size,
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_physical_result_s *result)
{
  struct bcmgenet_dma_ring16_s ring;
  struct bcmgenet_mac_snapshot_s mac_snapshot;
  struct bcmgenet_mac_snapshot_s working_mac;
  struct bcmgenet_mac_link_snapshot_s original_link;
  struct bcmgenet_mac_link_snapshot_s working_link;
  struct bcmgenet_mac_traffic_snapshot_s traffic_snapshot;
  struct bcmgenet_rgmii_snapshot_s rgmii_snapshot;
  struct raspi4b_genet_link_s link;
  unsigned char request[GENET_PHYSICAL_FRAME_LEN];
  unsigned char address[6];
  void *rx_buffers = NULL;
  void *tx_buffer = NULL;
  const unsigned char *received = NULL;
  unsigned long long rx_dma = 0;
  unsigned long long tx_dma = 0;
  unsigned int received_length = 0;
  unsigned int round;
  unsigned int frames;
  unsigned int tx_initial = 0;
  unsigned int rx_initial = 0;
  uintptr_t base;
  int link_saved = 0;
  int mac_saved = 0;
  int rgmii_saved = 0;
  int traffic_saved = 0;
  int dma_touched = 0;
  int ring_setup = 0;
  int cleanup_error = 0;
  int ret;
#ifdef CONFIG_RASPI4B_GENET_IRQ_SELFTEST
  struct file watchdog = { 0 };
  struct watchdog_status_s watchdog_status;
  struct genet_irq_test_s irq_state = { 0 };
  int irq_attached = 0;
  int watchdog_open = 0;
  int watchdog_started = 0;
#endif

  if (fdt == NULL || resources == NULL || result == NULL ||
      resources->address != RASPI4B_GENET_MMIO_BASE ||
      resources->size != RASPI4B_GENET_MMIO_SIZE)
    {
      return -EINVAL;
    }

  memset(result, 0, sizeof(*result));
  result->stage = 1;

  rx_buffers = kmm_memalign(64, GENET_PHYSICAL_RX_BYTES);
  if (rx_buffers == NULL)
    {
      return -ENOMEM;
    }

  tx_buffer = kmm_memalign(64, BCMGENET_DMA_BUFFER_SIZE);
  if (tx_buffer == NULL)
    {
      kmm_free(rx_buffers);
      return -ENOMEM;
    }

  ret = raspi4b_genet_dma_translate(
    fdt, fdt_size, (unsigned long long)(uintptr_t)rx_buffers,
    GENET_PHYSICAL_RX_BYTES, &rx_dma);
  if (ret < 0)
    {
      goto out;
    }

  ret = raspi4b_genet_dma_translate(
    fdt, fdt_size, (unsigned long long)(uintptr_t)tx_buffer,
    BCMGENET_DMA_BUFFER_SIZE, &tx_dma);
  if (ret < 0)
    {
      goto out;
    }

  result->stage = 2;
  ret = raspi4b_genet_negotiated_link(resources, &link);
  if (ret < 0)
    {
      goto out;
    }

  result->speed_mbps = link.speed_mbps;
  result->full_duplex = link.full_duplex;
  result->stage = 3;
  ret = raspi4b_genet_mac_address(fdt, fdt_size, address);
  if (ret < 0)
    {
      goto out;
    }

  base = (uintptr_t)resources->address;
#ifdef CONFIG_RASPI4B_GENET_IRQ_SELFTEST
  if (resources->irq[0] != 189u || resources->irq_flags[0] != 4u)
    {
      ret = -EINVAL;
      goto out;
    }

  ret = file_open(&watchdog, "/dev/watchdog0", O_RDWR);
  if (ret < 0)
    {
      goto out;
    }

  watchdog_open = 1;
  ret = file_ioctl(&watchdog, WDIOC_GETSTATUS,
                    (unsigned long)(uintptr_t)&watchdog_status);
  if (ret < 0 || (watchdog_status.flags & WDFLAGS_ACTIVE) != 0)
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

  watchdog_started = 1;
#endif
  result->stage = 4;
  ret = bcmgenet_mac_link_set(base, link.speed_mbps, link.full_duplex,
                              &original_link);
  if (ret < 0)
    {
      goto out;
    }

  link_saved = 1;
  ret = bcmgenet_mac_set(base, address, &mac_snapshot);
  if (ret < 0)
    {
      goto out;
    }

  mac_saved = 1;
  ret = bcmgenet_rgmii_rxid_set(base, &rgmii_snapshot);
  if (ret < 0)
    {
      goto out;
    }

  rgmii_saved = 1;
  result->stage = 5;
  ret = bcmgenet_dma_prepare_umac(base);
  if (ret < 0)
    {
      goto out;
    }

  dma_touched = 1;
  ret = bcmgenet_mac_link_set(base, link.speed_mbps, link.full_duplex,
                              &working_link);
  if (ret < 0)
    {
      goto out;
    }

  ret = bcmgenet_mac_set(base, address, &working_mac);
  if (ret < 0)
    {
      goto out;
    }

  result->stage = 6;
  ret = bcmgenet_dma_ring16_setup(
    &ring, base, (uintptr_t)rx_buffers, rx_dma,
    (uintptr_t)tx_buffer, tx_dma);
  if (ret < 0)
    {
      goto out;
    }

  tx_initial = ring.tx_index;
  rx_initial = ring.rx_index;
  ring_setup = 1;
#ifdef CONFIG_RASPI4B_GENET_IRQ_SELFTEST
  irq_state.base = base;
  up_disable_irq(resources->irq[0]);
  ret = irq_attach(resources->irq[0], raspi4b_genet_test_irq, &irq_state);
  if (ret < 0)
    {
      goto out;
    }

  irq_attached = 1;
  ret = bcmgenet_dma_irq_configure(base, 1);
  if (ret < 0)
    {
      goto out;
    }

  up_enable_irq(resources->irq[0]);
#endif

  result->stage = 7;
  ret = bcmgenet_mac_traffic_start(base, &traffic_snapshot);
  if (ret < 0)
    {
      goto out;
    }

  traffic_saved = 1;
  ret = bcmgenet_dma_ring16_start(&ring);
  if (ret < 0)
    {
      goto out;
    }

  raspi4b_genet_arp_request(request, address);
  for (round = 0; round < GENET_PHYSICAL_ROUNDS; round++)
    {
#ifdef CONFIG_RASPI4B_GENET_IRQ_SELFTEST
      ret = file_ioctl(&watchdog, WDIOC_KEEPALIVE, 0);
      if (ret < 0)
        {
          goto out;
        }
#endif
      result->stage = 8;
      ret = bcmgenet_dma_ring16_send(&ring, request, sizeof(request),
                                     GENET_PHYSICAL_TIMEOUT_US);
      if (ret < 0)
        {
          goto out;
        }

      result->tx_length = sizeof(request);
      result->tx_frames++;
      result->stage = 9;
      for (frames = 0; frames < GENET_PHYSICAL_RX_FRAMES; frames++)
        {
          int matched;

          ret = bcmgenet_dma_ring16_receive(&ring, &received,
                                            &received_length,
                                            GENET_PHYSICAL_TIMEOUT_US);
          if (ret < 0)
            {
              goto out;
            }

          result->rx_frames++;
          matched = raspi4b_genet_arp_reply(received, received_length,
                                           address, result->peer_mac);
          if (matched)
            {
              result->matched++;
              result->rx_length = received_length;
            }

          ret = bcmgenet_dma_ring16_consume(&ring);
          if (ret < 0)
            {
              goto out;
            }

          if (matched)
            {
              break;
            }
        }

      if (frames == GENET_PHYSICAL_RX_FRAMES)
        {
          ret = -ETIMEDOUT;
          goto out;
        }
    }

#ifdef CONFIG_RASPI4B_GENET_IRQ_SELFTEST
  result->stage = 10;
  up_mdelay(1);
  if (irq_state.rx == 0 || irq_state.tx == 0 || irq_state.errors != 0)
    {
      ret = -EIO;
    }
#endif

out:
  if (ring_setup)
    {
      result->dma_debug[0] = (tx_initial << 16) | rx_initial;
      result->dma_debug[1] = getreg32(base + BCMGENET_RX_DMA_RING16 +
                                     BCMGENET_RX_DMA_PROD_INDEX);
      result->dma_debug[2] = ring.rx_cons;
      result->dma_debug[3] = getreg32(base + BCMGENET_TX_DMA_RING16 +
                                     BCMGENET_TX_DMA_CONS_INDEX);
      result->dma_debug[4] = ring.tx_prod;
      result->dma_debug[5] = getreg32(base + BCMGENET_RX_DMA_DESC_BASE +
                                     (ring.rx_cons & 0xffu) *
                                       BCMGENET_DMA_DESC_SIZE);
      result->dma_debug[6] = getreg32(base + BCMGENET_RX_DMA_RING16 +
                                     BCMGENET_RX_DMA_WRITE_PTR);
      result->dma_debug[7] = getreg32(base + BCMGENET_TX_DMA_RING16 +
                                     BCMGENET_TX_DMA_READ_PTR);
    }

  result->tx_wraps = (tx_initial + result->tx_frames) / BCMGENET_DMA_DESCS;
  result->rx_wraps = (rx_initial + result->rx_frames) / BCMGENET_DMA_DESCS;
#ifdef CONFIG_RASPI4B_GENET_IRQ_SELFTEST
  if (irq_attached)
    {
      if (bcmgenet_dma_irq_configure(base, 0) < 0)
        {
          cleanup_error = 1;
        }

      up_disable_irq(resources->irq[0]);
      if (irq_detach(resources->irq[0]) < 0)
        {
          cleanup_error = 1;
        }

      result->irq_rx = irq_state.rx;
      result->irq_tx = irq_state.tx;
      result->irq_errors = irq_state.errors;
    }
#endif
  result->stage = ret == 0 ? 0 : result->stage;
  if (dma_touched)
    {
      if (bcmgenet_dma_stop(base) < 0)
        {
          cleanup_error = 1;
        }
      else
        {
          result->dma_stopped = 1;
        }
    }

  if (traffic_saved && bcmgenet_mac_traffic_stop(base, &traffic_snapshot) < 0)
    {
      cleanup_error = 1;
    }

  if (rgmii_saved && bcmgenet_rgmii_restore(base, &rgmii_snapshot) < 0)
    {
      cleanup_error = 1;
    }

  if (mac_saved && bcmgenet_mac_restore(base, &mac_snapshot) < 0)
    {
      cleanup_error = 1;
    }

  if (link_saved && bcmgenet_mac_link_restore(base, &original_link) < 0)
    {
      cleanup_error = 1;
    }

  /* Do not release potentially live DMA memory on a failed stop. */

  if (!dma_touched || result->dma_stopped)
    {
      kmm_free(tx_buffer);
      kmm_free(rx_buffers);
    }

#ifdef CONFIG_RASPI4B_GENET_IRQ_SELFTEST
  if (watchdog_started && (!dma_touched || result->dma_stopped) &&
      file_ioctl(&watchdog, WDIOC_STOP, 0) < 0)
    {
      cleanup_error = 1;
    }

  if (watchdog_open && file_close(&watchdog) < 0)
    {
      cleanup_error = 1;
    }
#endif
  return cleanup_error ? -EUCLEAN : ret;
}
