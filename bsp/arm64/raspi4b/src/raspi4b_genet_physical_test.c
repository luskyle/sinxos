/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet_physical_test.c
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
  unsigned int frames;
  uintptr_t base;
  int link_saved = 0;
  int mac_saved = 0;
  int rgmii_saved = 0;
  int traffic_saved = 0;
  int dma_touched = 0;
  int cleanup_error = 0;
  int ret;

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
  result->stage = 8;
  ret = bcmgenet_dma_ring16_send(&ring, request, sizeof(request),
                                 GENET_PHYSICAL_TIMEOUT_US);
  if (ret < 0)
    {
      goto out;
    }

  result->tx_length = sizeof(request);
  result->stage = 9;
  for (frames = 0; frames < GENET_PHYSICAL_RX_FRAMES; frames++)
    {
      ret = bcmgenet_dma_ring16_receive(&ring, &received,
                                        &received_length,
                                        GENET_PHYSICAL_TIMEOUT_US);
      if (ret < 0)
        {
          goto out;
        }

      result->rx_frames++;
      if (raspi4b_genet_arp_reply(received, received_length,
                                  address, result->peer_mac))
        {
          result->matched = 1;
          result->rx_length = received_length;
          ret = 0;
          break;
        }

      ret = bcmgenet_dma_ring16_consume(&ring);
      if (ret < 0)
        {
          goto out;
        }
    }

  if (!result->matched)
    {
      ret = -ETIMEDOUT;
      goto out;
    }

  {
    int consume_ret = bcmgenet_dma_ring16_consume(&ring);

    if (consume_ret < 0 && ret == 0)
      {
        ret = consume_ret;
      }
  }

out:
  result->stage = ret == 0 ? 0 : result->stage;
  if (dma_touched && bcmgenet_dma_stop(base) < 0)
    {
      cleanup_error = 1;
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

  kmm_free(tx_buffer);
  kmm_free(rx_buffers);
  return cleanup_error ? -EUCLEAN : ret;
}
