/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet_dma_loopback_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/errno.h"
#include "sinxos/libs/kmalloc.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "drivers/net/bcmgenet/bcmgenet_dma.h"
#include "drivers/net/bcmgenet/bcmgenet_mac.h"
#include "drivers/net/bcmgenet/bcmgenet_regs.h"
#include "raspi4b_genet.h"

#define GENET_LOOPBACK_FRAME_LEN 60u
#define GENET_LOOPBACK_TIMEOUT_US 50000u
#define GENET_LOOPBACK_RX_BYTES \
  (BCMGENET_DMA_DESCS * BCMGENET_DMA_BUFFER_SIZE)

static void raspi4b_genet_loopback_frame(unsigned char frame[60],
                                         const unsigned char address[6])
{
  static const unsigned char source[6] =
  {
    0x02, 0x53, 0x49, 0x4e, 0x58, 0x4f
  };
  unsigned int i;

  for (i = 0; i < GENET_LOOPBACK_FRAME_LEN; i++)
    {
      frame[i] = (unsigned char)(i * 37u + 0x5au);
    }

  memcpy(frame, address, 6);
  memcpy(frame + 6, source, sizeof(source));
  frame[12] = 0x88;
  frame[13] = 0xb5;
}

int raspi4b_genet_loopback_selftest(
  const void *fdt, unsigned int fdt_size,
  const struct raspi4b_genet_resources_s *resources,
  struct raspi4b_genet_loopback_result_s *result)
{
  struct bcmgenet_dma_ring16_s ring;
  struct bcmgenet_mac_snapshot_s mac_snapshot;
  struct bcmgenet_mac_snapshot_s working_mac;
  struct bcmgenet_mac_link_snapshot_s original_link;
  struct bcmgenet_mac_link_snapshot_s working_link;
  struct bcmgenet_mac_loopback_snapshot_s loopback_snapshot;
  struct bcmgenet_rgmii_snapshot_s rgmii_snapshot;
  struct raspi4b_genet_link_s link;
  unsigned char frame[GENET_LOOPBACK_FRAME_LEN];
  unsigned char address[6];
  void *rx_buffers = NULL;
  void *tx_buffer = NULL;
  const unsigned char *received = NULL;
  unsigned long long rx_dma = 0;
  unsigned long long tx_dma = 0;
  unsigned int received_length = 0;
  uintptr_t base;
  int link_saved = 0;
  int mac_saved = 0;
  int rgmii_saved = 0;
  int loopback_saved = 0;
  int dma_touched = 0;
  int dma_stopped = 0;
  int cleanup_error = 0;
  int ret;

  if (fdt == NULL || resources == NULL || result == NULL ||
      resources->address != RASPI4B_GENET_MMIO_BASE ||
      resources->size != RASPI4B_GENET_MMIO_SIZE)
    {
      return -EINVAL;
    }

  result->tx_length = 0;
  result->rx_length = 0;
  result->speed_mbps = 0;
  result->full_duplex = 0;

  rx_buffers = kmm_memalign(64, GENET_LOOPBACK_RX_BYTES);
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
    GENET_LOOPBACK_RX_BYTES, &rx_dma);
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

  ret = raspi4b_genet_negotiated_link(resources, &link);
  if (ret < 0)
    {
      goto out;
    }

  result->speed_mbps = link.speed_mbps;
  result->full_duplex = link.full_duplex;

  ret = raspi4b_genet_mac_address(fdt, fdt_size, address);
  if (ret < 0)
    {
      goto out;
    }

  base = (uintptr_t)resources->address;

  /* Save the original command before prepare_umac clears it. */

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
  ret = bcmgenet_dma_prepare_umac(base);
  if (ret < 0)
    {
      goto out;
    }

  ret = bcmgenet_mac_link_set(base, link.speed_mbps, link.full_duplex,
                              &working_link);
  if (ret < 0)
    {
      goto out;
    }

  /* UMAC reset clears the receive address filter; program it again. */

  ret = bcmgenet_mac_set(base, address, &working_mac);
  if (ret < 0)
    {
      goto out;
    }

  ret = bcmgenet_dma_ring16_setup(
    &ring, base, (uintptr_t)rx_buffers, rx_dma,
    (uintptr_t)tx_buffer, tx_dma);
  if (ret < 0)
    {
      goto out;
    }

  dma_touched = 1;
  ret = bcmgenet_mac_loopback_start(base, &loopback_snapshot);
  if (ret < 0)
    {
      goto out;
    }

  loopback_saved = 1;
  ret = bcmgenet_dma_ring16_start(&ring);
  if (ret < 0)
    {
      goto out;
    }

  raspi4b_genet_loopback_frame(frame, address);
  ret = bcmgenet_dma_ring16_send(&ring, frame, sizeof(frame),
                                 GENET_LOOPBACK_TIMEOUT_US);
  if (ret < 0)
    {
      goto out;
    }

  result->tx_length = sizeof(frame);
  ret = bcmgenet_dma_ring16_receive(&ring, &received, &received_length,
                                    GENET_LOOPBACK_TIMEOUT_US);
  if (ret < 0)
    {
      goto out;
    }

  result->rx_length = received_length;
  if (received_length != sizeof(frame) ||
      memcmp(received, frame, sizeof(frame)) != 0)
    {
      ret = -EIO;
    }
  else
    {
      ret = 0;
    }

  {
    int consume_ret = bcmgenet_dma_ring16_consume(&ring);

    if (consume_ret < 0 && ret == 0)
      {
        ret = consume_ret;
      }
  }

out:
  if (dma_touched)
    {
      if (bcmgenet_dma_stop(base) < 0)
        {
          cleanup_error = 1;
        }
      else
        {
          dma_stopped = 1;
        }
    }

  if (loopback_saved && bcmgenet_mac_loopback_stop(base,
                                                   &loopback_snapshot) < 0)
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

  if (!dma_touched || dma_stopped)
    {
      kmm_free(tx_buffer);
      kmm_free(rx_buffers);
    }
  return cleanup_error ? -EUCLEAN : ret;
}
