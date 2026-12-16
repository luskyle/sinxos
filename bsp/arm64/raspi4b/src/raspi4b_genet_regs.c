/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_genet_regs.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include <arch/chip/chip.h>
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "raspi4b_genet.h"

#define GENET_REVISION_OFFSET  0x0000u
#define GENET_MAC_CMD_OFFSET   0x0808u
#define GENET_RX_DMA_OFFSET    0x3044u
#define GENET_TX_DMA_OFFSET    0x5044u
/* v3+ DMA status offsets, cross-checked against Linux v6.12 GENET. */
#define GENET_RX_STATUS_OFFSET 0x3048u
#define GENET_TX_STATUS_OFFSET 0x5048u

int raspi4b_genet_read_state(const struct raspi4b_genet_resources_s *resources,
                             struct raspi4b_genet_state_s *state)
{
  struct raspi4b_genet_state_s result;
  uintptr_t base;

  if (resources == NULL || state == NULL ||
      resources->address != RASPI4B_GENET_MMIO_BASE ||
      resources->size != RASPI4B_GENET_MMIO_SIZE)
    {
      return -EINVAL;
    }

  base = (uintptr_t)resources->address;
  result.revision = getreg32(base + GENET_REVISION_OFFSET);
  result.mac_command = getreg32(base + GENET_MAC_CMD_OFFSET);
  result.rx_dma_control = getreg32(base + GENET_RX_DMA_OFFSET);
  result.tx_dma_control = getreg32(base + GENET_TX_DMA_OFFSET);
  result.rx_dma_status = getreg32(base + GENET_RX_STATUS_OFFSET);
  result.tx_dma_status = getreg32(base + GENET_TX_STATUS_OFFSET);
  *state = result;
  return 0;
}
