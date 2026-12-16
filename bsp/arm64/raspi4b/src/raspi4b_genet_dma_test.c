/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet_dma_test.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stdint.h"

#include "drivers/net/bcmgenet/bcmgenet_dma.h"
#include "drivers/net/bcmgenet/bcmgenet_regs.h"
#include "raspi4b_genet.h"

int raspi4b_genet_dma_stop_selftest(
  const struct raspi4b_genet_resources_s *resources)
{
  struct raspi4b_genet_state_s state;
  int ret = raspi4b_genet_read_state(resources, &state);

  if (ret < 0)
    {
      return ret;
    }

  if ((state.mac_command &
       (BCMGENET_MAC_RX_ENABLE | BCMGENET_MAC_TX_ENABLE)) != 0 ||
      (state.rx_dma_control & BCMGENET_DMA_ENABLE) != 0 ||
      (state.tx_dma_control & BCMGENET_DMA_ENABLE) != 0 ||
      (state.rx_dma_status & BCMGENET_DMA_DISABLED) == 0 ||
      (state.tx_dma_status & BCMGENET_DMA_DISABLED) == 0)
    {
      return -EBUSY;
    }

  return bcmgenet_dma_stop((uintptr_t)resources->address);
}
