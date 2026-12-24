/****************************************************************************
 * drivers/pci/pcie_brcmstb.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * BCM2711 PCIe root-complex register programming independently written
 * from the register descriptions and initialization sequence documented
 * in Linux v6.12 drivers/pci/controller/pcie-brcmstb.c (GPL-2.0+).
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"
#include "sinxos/string.h"

#include "pcie_brcmstb.h"

#define PCIE_RC_CFG_VENDOR_SPECIFIC_REG1          0x0188u
#define PCIE_RC_CFG_VENDOR_SPECIFIC_ENDIAN_MASK   0x0000000cu

#define PCIE_RC_CFG_PRIV1_ID_VAL3                 0x043cu
#define PCIE_RC_CFG_PRIV1_ID_VAL3_CLASS_MASK      0x00ffffffu
#define PCIE_RC_CFG_PRIV1_ID_VAL3_CLASS_BRIDGE    0x00060400u

#define PCIE_RC_CFG_PRIV1_LINK_CAPABILITY         0x04dcu
#define PCIE_RC_CFG_ASPM_SUPPORT_MASK             0x00000c00u
#define PCIE_RC_CFG_ASPM_SUPPORT_L0S_L1           0x00000c00u

#define PCIE_MISC_MISC_CTRL                       0x4008u
#define PCIE_MISC_CTRL_RCB_64B                    (1u << 7)
#define PCIE_MISC_CTRL_RCB_MPS                    (1u << 10)
#define PCIE_MISC_CTRL_SCB_ACCESS_EN              (1u << 12)
#define PCIE_MISC_CTRL_CFG_READ_UR_MODE           (1u << 13)
#define PCIE_MISC_CTRL_MAX_BURST_MASK             0x00300000u
#define PCIE_MISC_CTRL_SCB0_SIZE_MASK             0xf8000000u
#define PCIE_MISC_CTRL_SCB0_SIZE_SHIFT            27u
#define PCIE_MISC_CTRL_SCB1_SIZE_MASK             0x07c00000u
#define PCIE_MISC_CTRL_SCB2_SIZE_MASK             0x0000001fu

#define PCIE_MISC_CPU_TO_PCIE_WIN0_LO             0x400cu
#define PCIE_MISC_CPU_TO_PCIE_WIN0_HI             0x4010u
#define PCIE_MISC_RC_BAR1_CONFIG_LO               0x402cu
#define PCIE_MISC_RC_BAR1_CONFIG_HI               0x4030u
#define PCIE_MISC_RC_BAR2_CONFIG_LO               0x4034u
#define PCIE_MISC_RC_BAR2_CONFIG_HI               0x4038u
#define PCIE_MISC_RC_BAR3_CONFIG_LO               0x403cu
#define PCIE_MISC_RC_BAR3_CONFIG_HI               0x4040u
#define PCIE_MISC_RC_BAR_CONFIG_LO_SIZE_MASK      0x0000001fu

#define PCIE_MISC_MSI_BAR_CONFIG_LO               0x4044u
#define PCIE_MISC_MSI_BAR_CONFIG_HI               0x4048u
#define PCIE_MISC_MSI_DATA_CONFIG                 0x404cu
#define PCIE_MSI_DATA_CONFIG_VAL_32               0xffe06540u
#define PCIE_MSI_INTR2_BASE                       0x4500u
#define PCIE_MSI_INT_STATUS                       0x0000u
#define PCIE_MSI_INT_CLR                          0x0008u
#define PCIE_MSI_INT_MASK_SET                     0x0010u
#define PCIE_MSI_INT_MASK_CLR                     0x0014u
#define PCIE_MSI_VECTORS                          32u
#define PCIE_MSI_VECTOR_MASK                      0xffffffffu
#define PCIE_MSI_TARGET_LT_4G                     0x0fffffffcull
#define PCIE_MSI_TARGET_GT_4G                     0x0ffffffffcull
#define PCIE_MSI_ENABLE                           (1u << 0)

#define PCIE_MISC_PCIE_CTRL                       0x4064u
#define PCIE_MISC_PCIE_STATUS                     0x4068u
#define PCIE_MISC_STATUS_PORT_MODE                (1u << 7)
#define PCIE_MISC_STATUS_DL_ACTIVE                (1u << 5)
#define PCIE_MISC_STATUS_PHYLINK_UP               (1u << 4)
#define PCIE_MISC_STATUS_LINK_MASK                \
  (PCIE_MISC_STATUS_DL_ACTIVE | PCIE_MISC_STATUS_PHYLINK_UP)
#define PCIE_MISC_REVISION                        0x406cu

#define PCIE_MISC_CPU_TO_PCIE_WIN0_BASE_LIMIT     0x4070u
#define PCIE_MISC_WIN_BASE_MASK                   0x0000fff0u
#define PCIE_MISC_WIN_LIMIT_MASK                  0xfff00000u
#define PCIE_MISC_CPU_TO_PCIE_WIN0_BASE_HI        0x4080u
#define PCIE_MISC_CPU_TO_PCIE_WIN0_LIMIT_HI       0x4084u
#define PCIE_MISC_WIN_HIGH_MASK                   0x000000ffu

#define PCIE_RC_DL_MDIO_ADDR                      0x1100u
#define PCIE_RC_DL_MDIO_WR_DATA                   0x1104u
#define PCIE_RC_DL_MDIO_RD_DATA                   0x1108u
#define PCIE_MDIO_DATA_DONE                       (1u << 31)
#define PCIE_MDIO_DATA_MASK                       0x7fffffffu
#define PCIE_MDIO_PORT_SHIFT                      16u
#define PCIE_MDIO_PORT_MASK                       0x000f0000u
#define PCIE_MDIO_REG_MASK                        0x0000ffffu
#define PCIE_MDIO_CMD_SHIFT                       20u
#define PCIE_MDIO_CMD_MASK                        0xfff00000u
#define PCIE_MDIO_CMD_READ                        0x1u
#define PCIE_MDIO_CMD_WRITE                       0x0u
#define PCIE_SSC_REG_ADDR                         0x1100u
#define PCIE_SSC_ADDR_SELECT_REG                  0x1fu
#define PCIE_SSC_CNTL_REG                         0x2u
#define PCIE_SSC_STATUS_REG                       0x1u
#define PCIE_SSC_CNTL_OVERRIDE                    (0x8000u | 0x4000u)
#define PCIE_SSC_STATUS_MASK                      (0x0400u | 0x0800u)
#define PCIE_MDIO_TIMEOUT                         100u

#define PCIE_MISC_HARD_DEBUG                      0x4204u
#define PCIE_MISC_HARD_DEBUG_CLKREQ_DEBUG         (1u << 1)
#define PCIE_MISC_HARD_DEBUG_L1SS_ENABLE          (1u << 21)
#define PCIE_MISC_HARD_DEBUG_SERDES_IDDQ          (1u << 27)

#define PCIE_EXT_CFG_DATA                         0x8000u
#define PCIE_EXT_CFG_INDEX                        0x9000u
#define PCIE_RGR1_SW_INIT_1                       0x9210u
#define PCIE_RGR1_TIMEOUT                         0x9208u
#define PCIE_SW_INIT_PERST                        (1u << 0)
#define PCIE_SW_INIT_INIT                         (1u << 1)

#define PCIE_CFG_COMMAND_STATUS                   0x0004u
#define PCIE_CFG_COMMAND_MEMORY_ENABLE            (1u << 1)
#define PCIE_CFG_COMMAND_BUS_MASTER               (1u << 2)
#define PCIE_CFG_TYPE1_BUS_NUMBERS                0x0018u
#define PCIE_CFG_TYPE1_MEMORY_BASE_LIMIT           0x0020u
#define PCIE_CFG_TYPE1_PREFETCH_BASE_LIMIT         0x0024u
#define PCIE_CFG_PREFETCH_DISABLED                 0x0001fff1u
#define PCIE_CFG_REG_LIMIT                        0xffcu
#define PCIE_RBUS_TIMEOUT_US                      4000000u
#define PCIE_RBUS_TIMEOUT_TICKS                   (216u * PCIE_RBUS_TIMEOUT_US)

static uint32_t pcie_read(const struct pcie_brcmstb_s *pcie,
                          uintptr_t offset)
{
  return pcie->io.read32(pcie->io.arg, pcie->base + offset);
}

static void pcie_write(const struct pcie_brcmstb_s *pcie,
                       uintptr_t offset, uint32_t value)
{
  pcie->io.write32(pcie->io.arg, pcie->base + offset, value);
}

static void pcie_delay(const struct pcie_brcmstb_s *pcie,
                       unsigned int microseconds)
{
  pcie->io.delay_us(pcie->io.arg, microseconds);
}

static int pcie_round_up_pow2(uint64_t value, uint64_t *rounded)
{
  uint64_t result = 1;
  uint64_t limit = 0x800000000ull;

  if (value == 0 || value > limit)
    {
      return -ERANGE;
    }

  while (result < value)
    {
      if (result >= limit)
        {
          return -ERANGE;
        }

      result <<= 1;
    }

  *rounded = result;
  return 0;
}

static unsigned int pcie_log2(uint64_t value)
{
  unsigned int result = 0;

  while (value > 1)
    {
      value >>= 1;
      result++;
    }

  return result;
}

static int pcie_validate_ranges(uint64_t outbound_cpu,
                                uint64_t outbound_pci,
                                uint64_t outbound_size,
                                uint64_t inbound_cpu,
                                uint64_t inbound_pci,
                                uint64_t inbound_size)
{
  uint64_t rounded_size;
  int ret;

  if (outbound_cpu == 0 || outbound_size < 0x100000ull ||
      (outbound_cpu & 0xfffffull) != 0 ||
      (outbound_size & 0xfffffull) != 0 ||
      outbound_size - 1 > ~0ULL - outbound_cpu ||
      outbound_size - 1 > ~0ULL - outbound_pci)
    {
      return -EINVAL;
    }

  if (inbound_cpu != 0)
    {
      return -EINVAL;
    }

  ret = pcie_round_up_pow2(inbound_size, &rounded_size);
  if (ret < 0 || rounded_size < 0x10000ull ||
      (inbound_pci & (rounded_size - 1)) != 0 ||
      (inbound_pci < 0x100000000ull &&
       inbound_pci > 0x80000000ull))
    {
      return ret < 0 ? ret : -EINVAL;
    }

  return 0;
}

static int pcie_scb_size_value(uint64_t inbound_size, uint32_t *value)
{
  uint64_t rounded_size;
  unsigned int log2;
  int ret;

  ret = pcie_round_up_pow2(inbound_size, &rounded_size);
  if (ret < 0 || rounded_size < 0x10000ull)
    {
      return ret < 0 ? ret : -EINVAL;
    }

  log2 = pcie_log2(rounded_size);
  if (log2 < 16u || log2 > 35u)
    {
      return -EINVAL;
    }

  *value = log2 - 15u;
  return 0;
}

static int pcie_cfg_validate(const struct pcie_brcmstb_s *pcie,
                             unsigned int bus, unsigned int devfn,
                             unsigned int where)
{
  if (pcie == NULL || bus > 0xffu || devfn > 0xffu ||
      where > PCIE_CFG_REG_LIMIT || (where & 3u) != 0)
    {
      return -EINVAL;
    }

  if (bus == 0u && devfn != 0u)
    {
      return -EINVAL;
    }

  if ((bus != 0u || devfn != 0u) && !pcie->link_up)
    {
      return -ENODEV;
    }

  return 0;
}

int pcie_brcmstb_initialize(struct pcie_brcmstb_s *pcie,
                            uintptr_t base, size_t size,
                            const struct pcie_brcmstb_io_s *io,
                            uint64_t outbound_cpu, uint64_t outbound_pci,
                            uint64_t outbound_size,
                            uint64_t inbound_cpu, uint64_t inbound_pci,
                            uint64_t inbound_size)
{
  uint64_t cpu_mb;
  uint64_t limit_mb;
  uint32_t sw_init;
  uint32_t hard_debug;
  uint32_t value;
  uint32_t scb_size;
  unsigned int i;
  int ret;

  if (pcie == NULL || base == 0 || size < 0x9214u || io == NULL ||
      io->read32 == NULL || io->write32 == NULL || io->delay_us == NULL)
    {
      return -EINVAL;
    }

  ret = pcie_validate_ranges(outbound_cpu, outbound_pci, outbound_size,
                             inbound_cpu, inbound_pci, inbound_size);
  if (ret < 0)
    {
      return ret;
    }

  pcie->base = base;
  pcie->size = size;
  pcie->io = *io;
  pcie->outbound_cpu = outbound_cpu;
  pcie->outbound_pci = outbound_pci;
  pcie->outbound_size = outbound_size;
  pcie->inbound_pci = inbound_pci;
  pcie->inbound_cpu = inbound_cpu;
  pcie->inbound_size = inbound_size;
  pcie->revision = 0;
  pcie->status = 0;
  pcie->misc_ctrl = 0;
  pcie->sw_init = 0;
  pcie->hard_debug = 0;
  pcie->link_up = false;

  /* SW_INIT remains reachable while the bridge is held in reset. */

  sw_init = pcie_read(pcie, PCIE_RGR1_SW_INIT_1);
  sw_init |= PCIE_SW_INIT_PERST | PCIE_SW_INIT_INIT;
  pcie_write(pcie, PCIE_RGR1_SW_INIT_1, sw_init);
  pcie_delay(pcie, 200u);

  sw_init &= ~PCIE_SW_INIT_INIT;
  pcie_write(pcie, PCIE_RGR1_SW_INIT_1, sw_init);
  pcie->sw_init = sw_init;

  hard_debug = pcie_read(pcie, PCIE_MISC_HARD_DEBUG);
  hard_debug &= ~PCIE_MISC_HARD_DEBUG_SERDES_IDDQ;
  pcie_write(pcie, PCIE_MISC_HARD_DEBUG, hard_debug);
  pcie_delay(pcie, 200u);

  pcie->status = pcie_read(pcie, PCIE_MISC_PCIE_STATUS);
  if ((pcie->status & PCIE_MISC_STATUS_PORT_MODE) == 0)
    {
      return -EIO;
    }

  pcie->revision = pcie_read(pcie, PCIE_MISC_REVISION);

  ret = pcie_scb_size_value(inbound_size, &scb_size);
  if (ret < 0)
    {
      return ret;
    }

  value = pcie_read(pcie, PCIE_MISC_MISC_CTRL);
  value &= ~(PCIE_MISC_CTRL_MAX_BURST_MASK |
             PCIE_MISC_CTRL_SCB0_SIZE_MASK |
             PCIE_MISC_CTRL_SCB1_SIZE_MASK |
             PCIE_MISC_CTRL_SCB2_SIZE_MASK);
  value |= PCIE_MISC_CTRL_SCB_ACCESS_EN | PCIE_MISC_CTRL_CFG_READ_UR_MODE |
           PCIE_MISC_CTRL_RCB_MPS | PCIE_MISC_CTRL_RCB_64B |
           (scb_size << PCIE_MISC_CTRL_SCB0_SIZE_SHIFT);
  pcie_write(pcie, PCIE_MISC_MISC_CTRL, value);
  pcie->misc_ctrl = value;

  pcie_write(pcie, PCIE_MISC_RC_BAR1_CONFIG_LO, 0);
  pcie_write(pcie, PCIE_MISC_RC_BAR1_CONFIG_HI, 0);
  value = (uint32_t)(inbound_pci & ~0x1full) |
          (scb_size & PCIE_MISC_RC_BAR_CONFIG_LO_SIZE_MASK);
  pcie_write(pcie, PCIE_MISC_RC_BAR2_CONFIG_LO, value);
  pcie_write(pcie, PCIE_MISC_RC_BAR2_CONFIG_HI,
             (uint32_t)(inbound_pci >> 32));
  pcie_write(pcie, PCIE_MISC_RC_BAR3_CONFIG_LO, 0);
  pcie_write(pcie, PCIE_MISC_RC_BAR3_CONFIG_HI, 0);

  pcie_write(pcie, PCIE_MISC_CPU_TO_PCIE_WIN0_LO,
             (uint32_t)outbound_pci);
  pcie_write(pcie, PCIE_MISC_CPU_TO_PCIE_WIN0_HI,
             (uint32_t)(outbound_pci >> 32));

  cpu_mb = outbound_cpu >> 20;
  limit_mb = (outbound_cpu + outbound_size - 1) >> 20;

  value = pcie_read(pcie, PCIE_MISC_CPU_TO_PCIE_WIN0_BASE_LIMIT);
  value &= ~(PCIE_MISC_WIN_LIMIT_MASK | PCIE_MISC_WIN_BASE_MASK);
  value |= (uint32_t)((limit_mb & 0xfffull) << 20) |
           (uint32_t)((cpu_mb & 0xfffull) << 4);
  pcie_write(pcie, PCIE_MISC_CPU_TO_PCIE_WIN0_BASE_LIMIT, value);

  value = pcie_read(pcie, PCIE_MISC_CPU_TO_PCIE_WIN0_BASE_HI);
  value &= ~PCIE_MISC_WIN_HIGH_MASK;
  value |= (uint32_t)((cpu_mb >> 12) & 0xffull);
  pcie_write(pcie, PCIE_MISC_CPU_TO_PCIE_WIN0_BASE_HI, value);

  value = pcie_read(pcie, PCIE_MISC_CPU_TO_PCIE_WIN0_LIMIT_HI);
  value &= ~PCIE_MISC_WIN_HIGH_MASK;
  value |= (uint32_t)((limit_mb >> 12) & 0xffull);
  pcie_write(pcie, PCIE_MISC_CPU_TO_PCIE_WIN0_LIMIT_HI, value);

  value = pcie_read(pcie, PCIE_RC_CFG_PRIV1_ID_VAL3);
  value = (value & ~PCIE_RC_CFG_PRIV1_ID_VAL3_CLASS_MASK) |
          PCIE_RC_CFG_PRIV1_ID_VAL3_CLASS_BRIDGE;
  pcie_write(pcie, PCIE_RC_CFG_PRIV1_ID_VAL3, value);

  value = pcie_read(pcie, PCIE_RC_CFG_PRIV1_LINK_CAPABILITY);
  value = (value & ~PCIE_RC_CFG_ASPM_SUPPORT_MASK) |
          PCIE_RC_CFG_ASPM_SUPPORT_L0S_L1;
  pcie_write(pcie, PCIE_RC_CFG_PRIV1_LINK_CAPABILITY, value);

  value = pcie_read(pcie, PCIE_RC_CFG_VENDOR_SPECIFIC_REG1);
  value &= ~PCIE_RC_CFG_VENDOR_SPECIFIC_ENDIAN_MASK;
  pcie_write(pcie, PCIE_RC_CFG_VENDOR_SPECIFIC_REG1, value);

  hard_debug = pcie_read(pcie, PCIE_MISC_HARD_DEBUG);
  hard_debug &= ~(PCIE_MISC_HARD_DEBUG_CLKREQ_DEBUG |
                  PCIE_MISC_HARD_DEBUG_L1SS_ENABLE);
  hard_debug |= PCIE_MISC_HARD_DEBUG_L1SS_ENABLE;
  pcie_write(pcie, PCIE_MISC_HARD_DEBUG, hard_debug);
  pcie->hard_debug = hard_debug;
  pcie_write(pcie, PCIE_RGR1_TIMEOUT, PCIE_RBUS_TIMEOUT_TICKS);

  sw_init = pcie_read(pcie, PCIE_RGR1_SW_INIT_1);
  sw_init &= ~PCIE_SW_INIT_PERST;
  pcie_write(pcie, PCIE_RGR1_SW_INIT_1, sw_init);
  pcie->sw_init = sw_init;

  pcie_delay(pcie, 100000u);
  for (i = 0; i < 20u; i++)
    {
      pcie->status = pcie_read(pcie, PCIE_MISC_PCIE_STATUS);
      if ((pcie->status & PCIE_MISC_STATUS_LINK_MASK) ==
          PCIE_MISC_STATUS_LINK_MASK)
        {
          pcie->link_up = true;
          return 0;
        }

      pcie_delay(pcie, 5000u);
    }

  return -ETIMEDOUT;
}

bool pcie_brcmstb_link_up(const struct pcie_brcmstb_s *pcie)
{
  return pcie != NULL && pcie->link_up;
}

static uint32_t pcie_mdio_packet(unsigned int reg, unsigned int command)
{
  return (reg & PCIE_MDIO_REG_MASK) |
         ((command << PCIE_MDIO_CMD_SHIFT) & PCIE_MDIO_CMD_MASK);
}

static int pcie_mdio_write(const struct pcie_brcmstb_s *pcie,
                           unsigned int reg, uint32_t value)
{
  uint32_t data;
  unsigned int i;

  pcie_write(pcie, PCIE_RC_DL_MDIO_ADDR,
             pcie_mdio_packet(reg, PCIE_MDIO_CMD_WRITE));
  (void)pcie_read(pcie, PCIE_RC_DL_MDIO_ADDR);
  pcie_write(pcie, PCIE_RC_DL_MDIO_WR_DATA,
             PCIE_MDIO_DATA_DONE | value);
  for (i = 0; i < PCIE_MDIO_TIMEOUT; i++)
    {
      data = pcie_read(pcie, PCIE_RC_DL_MDIO_WR_DATA);
      if ((data & PCIE_MDIO_DATA_DONE) == 0)
        {
          return 0;
        }

      pcie_delay(pcie, 10u);
    }

  return -ETIMEDOUT;
}

static int pcie_mdio_read(const struct pcie_brcmstb_s *pcie,
                          unsigned int reg, uint32_t *value)
{
  uint32_t data;
  unsigned int i;

  pcie_write(pcie, PCIE_RC_DL_MDIO_ADDR,
             pcie_mdio_packet(reg, PCIE_MDIO_CMD_READ));
  (void)pcie_read(pcie, PCIE_RC_DL_MDIO_ADDR);
  for (i = 0; i < PCIE_MDIO_TIMEOUT; i++)
    {
      data = pcie_read(pcie, PCIE_RC_DL_MDIO_RD_DATA);
      if ((data & PCIE_MDIO_DATA_DONE) != 0)
        {
          *value = data & PCIE_MDIO_DATA_MASK;
          return 0;
        }

      pcie_delay(pcie, 10u);
    }

  return -ETIMEDOUT;
}

int pcie_brcmstb_enable_ssc(const struct pcie_brcmstb_s *pcie)
{
  uint32_t value;
  int ret;

  if (pcie == NULL || pcie->base == 0)
    {
      return -EINVAL;
    }

  ret = pcie_mdio_write(pcie, PCIE_SSC_ADDR_SELECT_REG,
                        PCIE_SSC_REG_ADDR);
  if (ret < 0)
    {
      return ret;
    }

  ret = pcie_mdio_read(pcie, PCIE_SSC_CNTL_REG, &value);
  if (ret < 0)
    {
      return ret;
    }

  ret = pcie_mdio_write(pcie, PCIE_SSC_CNTL_REG,
                        value | PCIE_SSC_CNTL_OVERRIDE);
  if (ret < 0)
    {
      return ret;
    }

  pcie_delay(pcie, 1000u);
  ret = pcie_mdio_read(pcie, PCIE_SSC_STATUS_REG, &value);
  if (ret < 0)
    {
      return ret;
    }

  return (value & PCIE_SSC_STATUS_MASK) == PCIE_SSC_STATUS_MASK ?
         0 : -EIO;
}

uint32_t pcie_brcmstb_read32(const struct pcie_brcmstb_s *pcie,
                             uintptr_t offset)
{
  if (pcie == NULL || offset > pcie->size || pcie->size - offset < 4u)
    {
      return UINT32_MAX;
    }

  return pcie_read(pcie, offset);
}

int pcie_brcmstb_write32(const struct pcie_brcmstb_s *pcie,
                         uintptr_t offset, uint32_t value)
{
  if (pcie == NULL || offset > pcie->size || pcie->size - offset < 4u)
    {
      return -EINVAL;
    }

  pcie_write(pcie, offset, value);
  return 0;
}

int pcie_brcmstb_read_cfg32(const struct pcie_brcmstb_s *pcie,
                            unsigned int bus, unsigned int devfn,
                            unsigned int where, uint32_t *value)
{
  int ret;

  if (value == NULL)
    {
      return -EINVAL;
    }

  ret = pcie_cfg_validate(pcie, bus, devfn, where);
  if (ret < 0)
    {
      return ret;
    }

  if (bus == 0u && devfn == 0u)
    {
      *value = pcie_read(pcie, where);
      return 0;
    }

  pcie_write(pcie, PCIE_EXT_CFG_INDEX,
             (bus << 20) | (devfn << 12));
  *value = pcie_read(pcie, PCIE_EXT_CFG_DATA + (where & 0xfffu));
  return 0;
}

int pcie_brcmstb_read_cfg16(const struct pcie_brcmstb_s *pcie,
                            unsigned int bus, unsigned int devfn,
                            unsigned int where, uint16_t *value)
{
  uint32_t raw;
  int ret;
  if (value == NULL || (where & 1u) != 0 || where > 0xfeu)
    { return -EINVAL; }
  ret = pcie_brcmstb_read_cfg32(pcie, bus, devfn, where & ~3u, &raw);
  if (ret != 0) { return ret; }
  *value = (uint16_t)(raw >> ((where & 2u) ? 16u : 0u));
  return 0;
}

static int pcie_brcmstb_msi_read32(void *context, unsigned int offset,
                                   uint32_t *value)
{
  struct pcie_brcmstb_msi_s *msi = context;
  if (msi == NULL || msi->identity != msi ||
      msi->pcie == NULL || value == NULL || (offset & 3u) != 0 ||
      offset > 0xfcu)
    {
      return -EINVAL;
    }
  return pcie_brcmstb_read_cfg32(msi->pcie, msi->bus, msi->devfn,
                                 offset, value);
}

static int pcie_brcmstb_msi_write32(void *context, unsigned int offset,
                                    uint32_t value)
{
  struct pcie_brcmstb_msi_s *msi = context;
  if (msi == NULL || msi->identity != msi ||
      msi->pcie == NULL || (offset & 3u) != 0 || offset > 0xfcu)
    {
      return -EINVAL;
    }
  return pcie_brcmstb_write_cfg32(msi->pcie, msi->bus, msi->devfn,
                                  offset, value);
}

static int pcie_brcmstb_msi_write16(void *context, unsigned int offset,
                                    uint16_t value)
{
  struct pcie_brcmstb_msi_s *msi = context;
  if (msi == NULL || msi->identity != msi ||
      msi->pcie == NULL || (offset & 1u) != 0 || offset > 0xfeu)
    {
      return -EINVAL;
    }
  return pcie_brcmstb_write_cfg16(msi->pcie, msi->bus, msi->devfn,
                                  offset, value);
}

static void pcie_brcmstb_msi_barrier(void *context)
{
  struct pcie_brcmstb_msi_s *msi = context;
  if (msi != NULL && msi->identity == msi && msi->pcie != NULL &&
      msi->pcie->io.read32 != NULL)
    {
      (void)msi->pcie->io.read32(msi->pcie->io.arg,
                                 msi->pcie->base + PCIE_RGR1_SW_INIT_1);
    }
}

int pcie_brcmstb_msi_endpoint_initialize(
  struct pcie_brcmstb_msi_s *msi,
  const struct pcie_brcmstb_s *pcie,
  unsigned int bus, unsigned int devfn, unsigned int offset)
{
  struct pcie_msi_endpoint_io_s io;
  int ret;

  if (msi == NULL || msi->identity != NULL || msi->endpoint.identity != NULL ||
      pcie == NULL || !pcie->msi_ready || !pcie->msi_receiver_enabled ||
      pcie->io.read32 == NULL || pcie->io.write32 == NULL ||
      bus > 0xffu || devfn > 0xffu)
    {
      return -EINVAL;
    }

  msi->identity = msi;
  msi->pcie = pcie;
  msi->bus = bus;
  msi->devfn = devfn;
  io.read32 = pcie_brcmstb_msi_read32;
  io.write32 = pcie_brcmstb_msi_write32;
  io.write16 = pcie_brcmstb_msi_write16;
  io.barrier = pcie_brcmstb_msi_barrier;
  io.context = msi;
  ret = pcie_msi_endpoint_initialize(&msi->endpoint, offset, &io);
  if (ret != 0)
    {
      memset(msi, 0, sizeof(*msi));
      return ret;
    }
  return 0;
}

int pcie_brcmstb_write_cfg32(const struct pcie_brcmstb_s *pcie,
                             unsigned int bus, unsigned int devfn,
                             unsigned int where, uint32_t value)
{
  int ret;

  ret = pcie_cfg_validate(pcie, bus, devfn, where);
  if (ret < 0)
    {
      return ret;
    }

  if (bus == 0u && devfn == 0u)
    {
      pcie_write(pcie, where, value);
      return 0;
    }

  pcie_write(pcie, PCIE_EXT_CFG_INDEX,
             (bus << 20) | (devfn << 12));
  pcie_write(pcie, PCIE_EXT_CFG_DATA + (where & 0xfffu), value);
  return 0;
}

int pcie_brcmstb_write_cfg16(const struct pcie_brcmstb_s *pcie,
                             unsigned int bus, unsigned int devfn,
                             unsigned int where, uint16_t value)
{
  uint32_t raw;
  int ret;

  if ((where & 1u) != 0 || where > 0xfeu)
    {
      return -EINVAL;
    }
  ret = pcie_brcmstb_read_cfg32(pcie, bus, devfn, where & ~3u, &raw);
  if (ret != 0)
    {
      return ret;
    }
  raw &= (where & 2u) ? 0x0000ffffu : 0xffff0000u;
  raw |= (where & 2u) ? (uint32_t)value << 16 : value;
  return pcie_brcmstb_write_cfg32(pcie, bus, devfn, where & ~3u, raw);
}

static uint64_t pcie_msi_target(const struct pcie_brcmstb_s *pcie)
{
  uint64_t rounded_size;

  /* Match the Linux v6.12 inbound-window-2 rule: prefer a target below
   * 4 GiB when that window is entirely above 4 GiB, or entirely below it.
   * An inbound window spanning 4 GiB cannot use the low target. */
  if (pcie_round_up_pow2(pcie->inbound_size, &rounded_size) != 0)
    {
      return PCIE_MSI_TARGET_GT_4G;
    }

  if (pcie->inbound_pci >= 0x100000000ull ||
      rounded_size < 0x100000000ull - pcie->inbound_pci)
    {
      return PCIE_MSI_TARGET_LT_4G;
    }

  return PCIE_MSI_TARGET_GT_4G;
}

static int pcie_msi_read_result(const struct pcie_brcmstb_s *pcie,
                                uintptr_t offset, uint32_t expected)
{
  return pcie_read(pcie, offset) == expected ? 0 : -EIO;
}

int pcie_brcmstb_msi_initialize(struct pcie_brcmstb_s *pcie)
{
  uint32_t target_lo;
  uint32_t target_hi;
  int ret;
  int cleanup;

  if (pcie == NULL || pcie->base == 0 || pcie->revision < 0x0303u)
    {
      return -ENOTSUP;
    }

  pcie->msi_ready = false;
  pcie->msi_receiver_enabled = false;

  pcie_write(pcie, PCIE_MISC_MSI_BAR_CONFIG_LO, 0);
  pcie_write(pcie, PCIE_MISC_MSI_BAR_CONFIG_HI, 0);
  pcie_write(pcie, PCIE_MISC_MSI_DATA_CONFIG, 0);
  pcie_write(pcie, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_MASK_SET,
             PCIE_MSI_VECTOR_MASK);
  pcie_write(pcie, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_CLR,
             PCIE_MSI_VECTOR_MASK);

  ret = pcie_msi_read_result(pcie, PCIE_MSI_INTR2_BASE +
                             PCIE_MSI_INT_STATUS, 0);

  if (ret != 0)
    {
      return ret;
    }

  uint64_t target = pcie_msi_target(pcie);
  target_lo = (uint32_t)target | PCIE_MSI_ENABLE;
  target_hi = (uint32_t)(target >> 32);
  pcie_write(pcie, PCIE_MISC_MSI_BAR_CONFIG_LO, target_lo);
  pcie_write(pcie, PCIE_MISC_MSI_BAR_CONFIG_HI, target_hi);
  pcie_write(pcie, PCIE_MISC_MSI_DATA_CONFIG, PCIE_MSI_DATA_CONFIG_VAL_32);

  ret = pcie_msi_read_result(pcie, PCIE_MISC_MSI_BAR_CONFIG_LO, target_lo);
  if (ret == 0)
    {
      ret = pcie_msi_read_result(pcie, PCIE_MISC_MSI_BAR_CONFIG_HI,
                                 target_hi);
    }

  if (ret == 0)
    {
      ret = pcie_msi_read_result(pcie, PCIE_MISC_MSI_DATA_CONFIG,
                                 PCIE_MSI_DATA_CONFIG_VAL_32);
    }

  if (ret != 0)
    {
      pcie_write(pcie, PCIE_MISC_MSI_BAR_CONFIG_LO, 0);
      pcie_write(pcie, PCIE_MISC_MSI_BAR_CONFIG_HI, 0);
      pcie_write(pcie, PCIE_MISC_MSI_DATA_CONFIG, 0);
      pcie_write(pcie, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_MASK_SET,
                 PCIE_MSI_VECTOR_MASK);
      pcie_write(pcie, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_CLR,
                 PCIE_MSI_VECTOR_MASK);
      cleanup =
        pcie_msi_read_result(pcie, PCIE_MISC_MSI_BAR_CONFIG_LO, 0);
      cleanup |= pcie_msi_read_result(pcie, PCIE_MISC_MSI_BAR_CONFIG_HI, 0);
      cleanup |= pcie_msi_read_result(pcie, PCIE_MISC_MSI_DATA_CONFIG, 0);
      cleanup |= pcie_msi_read_result(
        pcie, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_STATUS, 0);
      return cleanup == 0 ? ret : -EUCLEAN;
    }

  pcie->msi_target_lo = target_lo;
  pcie->msi_target_hi = target_hi;
  pcie->msi_data = PCIE_MSI_DATA_CONFIG_VAL_32;
  pcie->msi_ready = true;
  pcie->msi_receiver_enabled = true;
  return 0;
}

int pcie_brcmstb_msi_mask(struct pcie_brcmstb_s *pcie,
                          uint32_t vector_mask, uint32_t *observed)
{
  if (pcie == NULL || !pcie->msi_ready || observed == NULL)
    {
      return -EINVAL;
    }
  if (vector_mask == 0)
    {
      return -EINVAL;
    }

  /* Mask first so a new arrival cannot reappear between the clear and
   * the status observation. Windows 15:0 are read-only mask state; the
   * observable proof is that no selected pending bit remains. */
  pcie_write(pcie, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_MASK_SET,
             vector_mask);
  pcie_write(pcie, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_CLR, vector_mask);
  *observed = pcie_read(pcie, PCIE_MSI_INTR2_BASE + PCIE_MSI_INT_STATUS) &
              vector_mask;
  if (*observed != 0)
    {
      pcie->msi_ready = false;
      pcie->msi_receiver_enabled = false;
      return -EIO;
    }

  return 0;
}


int pcie_brcmstb_configure_bridge(const struct pcie_brcmstb_s *pcie,
                                  unsigned int secondary,
                                  unsigned int subordinate)
{
  uint64_t end;
  uint32_t command;
  uint32_t bus_numbers;
  uint32_t memory_window;
  uint32_t base_field;
  uint32_t limit_field;

  if (pcie == NULL || pcie->base == 0 || secondary == 0 ||
      secondary > 0xffu || subordinate > 0xffu ||
      subordinate < secondary)
    {
      return -EINVAL;
    }

  if (!pcie->link_up)
    {
      return -ENODEV;
    }

  if (pcie->outbound_pci > 0xffffffffull ||
      pcie->outbound_size - 1 > 0xffffffffull - pcie->outbound_pci)
    {
      return -ENOTSUP;
    }

  end = pcie->outbound_pci + pcie->outbound_size - 1;
  bus_numbers = (subordinate << 16) | (secondary << 8);
  base_field = (uint32_t)((pcie->outbound_pci >> 20) & 0xfffull) << 4;
  limit_field = (uint32_t)(end & 0xfff00000ull);
  memory_window = base_field | limit_field;

  command = pcie_read(pcie, PCIE_CFG_COMMAND_STATUS);
  command |= PCIE_CFG_COMMAND_MEMORY_ENABLE | PCIE_CFG_COMMAND_BUS_MASTER;
  pcie_write(pcie, PCIE_CFG_COMMAND_STATUS, command);

  pcie_write(pcie, PCIE_CFG_TYPE1_BUS_NUMBERS, bus_numbers);
  pcie_write(pcie, PCIE_CFG_TYPE1_MEMORY_BASE_LIMIT, memory_window);
  pcie_write(pcie, PCIE_CFG_TYPE1_PREFETCH_BASE_LIMIT,
             PCIE_CFG_PREFETCH_DISABLED);
  return 0;
}
