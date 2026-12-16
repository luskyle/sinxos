/****************************************************************************
 * drivers/net/bcmgenet/bcmgenet_regs.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#define BCMGENET_MAC_CMD           0x0808u
#define BCMGENET_MAC_ADDR_FIRST    0x080cu
#define BCMGENET_MAC_ADDR_LAST     0x0810u
#define BCMGENET_RX_DMA_CTRL       0x3044u
#define BCMGENET_RX_DMA_STATUS     0x3048u
#define BCMGENET_TX_DMA_CTRL       0x5044u
#define BCMGENET_TX_DMA_STATUS     0x5048u
#define BCMGENET_MAC_TX_ENABLE     (1u << 0)
#define BCMGENET_MAC_RX_ENABLE     (1u << 1)
#define BCMGENET_DMA_ENABLE        (1u << 0)
#define BCMGENET_DMA_DISABLED      (1u << 0)
