/****************************************************************************
 * drivers/gpu/bcm2711_dsi.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_dsi.h"

#define DSI_FIELD_MASK(high, low) \
  (((UINT32_C(1) << ((high) - (low) + 1u)) - 1u) << (low))
#define DSI_FIELD(value, mask) (((uint32_t)(value) << (mask)))
#define DSI_FIELD_SHIFT(high, low) (low)

#define CTRL_CAL_BYTE          (UINT32_C(1) << 9)
#define CTRL_SOFT_RESET_CFG    (UINT32_C(1) << 10)
#define CTRL_HSDT_EOT_DISABLE  (UINT32_C(1) << 11)
#define CTRL_RX_LPDT_EOT_DISABLE (UINT32_C(1) << 13)
#define CTRL_PORT_ENABLE       UINT32_C(1)

#define CTRL_RESET_FIFOS_0 UINT32_C(0xf8)
#define CTRL_RESET_FIFOS_1 UINT32_C(0xf0)

#define PHYC_DLANE0_ENABLE (UINT32_C(1) << 0)
#define PHYC_DLANE1_ENABLE (UINT32_C(1) << 4)
#define PHYC_DLANE2_ENABLE (UINT32_C(1) << 8)
#define PHYC_DLANE3_ENABLE (UINT32_C(1) << 12)
#define PHYC_DLANE_ENABLES \
  (PHYC_DLANE0_ENABLE | PHYC_DLANE1_ENABLE | \
   PHYC_DLANE2_ENABLE | PHYC_DLANE3_ENABLE)
#define PHYC_CLANE_ENABLE_0 (UINT32_C(1) << 8)
#define PHYC_CLANE_ENABLE_1 (UINT32_C(1) << 16)
#define PHYC_CLANE_ENABLES (PHYC_CLANE_ENABLE_0 | PHYC_CLANE_ENABLE_1)
#define PHYC_CONTINUOUS_0 (UINT32_C(1) << 10)
#define PHYC_CONTINUOUS_1 (UINT32_C(1) << 18)
#define PHYC_LPDT_0_MASK DSI_FIELD_MASK(17, 12)
#define PHYC_LPDT_1_MASK DSI_FIELD_MASK(25, 20)

#define AFEC_CALIBRATION_U32 UINT32_C(0x77)
#define AFEC0_RESET_0 (UINT32_C(1) << 11)
#define AFEC0_RESET_1 (UINT32_C(1) << 13)
#define AFEC0_PD_DLANE1_0 (UINT32_C(1) << 8)
#define AFEC0_PD_DLANE1_1 (UINT32_C(1) << 10)
#define AFEC0_PD_DLANE2_1 (UINT32_C(1) << 9)
#define AFEC0_PD_DLANE3_1 (UINT32_C(1) << 8)
#define AFEC0_IDR_DLANE3_1 (UINT32_C(6) << 29)
#define AFEC0_IDR_DLANE2_1 (UINT32_C(6) << 26)
#define AFEC0_IDR_DLANE1_1 (UINT32_C(6) << 23)
#define AFEC0_IDR_DLANE0_1 (UINT32_C(6) << 20)
#define AFEC0_IDR_CLANE_1  (UINT32_C(6) << 17)
#define AFEC0_LATCH_ULPS_0 (UINT32_C(1) << 24)
#define AFEC0_LATCH_ULPS_1 (UINT32_C(1) << 14)

#define AFEC1_IDR_DLANE1_0 (UINT32_C(6) << 8)
#define AFEC1_IDR_DLANE0_0 (UINT32_C(6) << 4)
#define AFEC1_IDR_CLANE_0  (UINT32_C(6) << 0)

#define DISP0_ENABLE       UINT32_C(1)
#define DISP0_ST_END       (UINT32_C(1) << 4)
#define DISP0_LP_STOP_FRAME (UINT32_C(2) << 11)
#define DISP0_DIVIDER_MASK DSI_FIELD_MASK(21, 13)
#define DISP0_FORMAT_MASK  DSI_FIELD_MASK(3, 2)
#define DISP0_FORMAT_SHIFT 2
#define DISP1_FORMAT_32BIT_LE (UINT32_C(2) << 1)
#define DISP1_ENABLE UINT32_C(1)

#define CLT0_CZERO_MASK DSI_FIELD_MASK(26, 18)
#define CLT0_CPRE_MASK  DSI_FIELD_MASK(17, 9)
#define CLT0_CPREP_MASK DSI_FIELD_MASK(8, 0)
#define CLT0_CZERO_SHIFT 18
#define CLT0_CPRE_SHIFT 9
#define CLT0_CPREP_SHIFT 0
#define CLT1_CTRAIL_MASK DSI_FIELD_MASK(17, 9)
#define CLT1_CPOST_MASK DSI_FIELD_MASK(8, 0)
#define CLT1_CTRAIL_SHIFT 9
#define CLT1_CPOST_SHIFT 0
#define CLT2_WUP_MASK DSI_FIELD_MASK(23, 0)
#define CLT2_WUP_SHIFT 0
#define DLT3_EXIT_MASK DSI_FIELD_MASK(26, 18)
#define DLT3_ZERO_MASK DSI_FIELD_MASK(17, 9)
#define DLT3_PRE_MASK DSI_FIELD_MASK(8, 0)
#define DLT3_EXIT_SHIFT 18
#define DLT3_ZERO_SHIFT 9
#define DLT3_PRE_SHIFT 0
#define DLT4_TRAIL_MASK DSI_FIELD_MASK(17, 9)
#define DLT4_LPX_MASK DSI_FIELD_MASK(8, 0)
#define DLT4_TRAIL_SHIFT 9
#define DLT4_LPX_SHIFT 0
#define DLT5_INIT_MASK DSI_FIELD_MASK(23, 0)
#define DLT5_INIT_SHIFT 0
#define DLT6_TA_GET_MASK DSI_FIELD_MASK(31, 24)
#define DLT6_TA_SURE_MASK DSI_FIELD_MASK(23, 16)
#define DLT6_TA_GO_MASK DSI_FIELD_MASK(15, 8)
#define DLT6_LP_LPX_MASK DSI_FIELD_MASK(7, 0)
#define DLT6_TA_GET_SHIFT 24
#define DLT6_TA_SURE_SHIFT 16
#define DLT6_TA_GO_SHIFT 8
#define DLT6_LP_LPX_SHIFT 0
#define DLT7_LP_WUP_MASK DSI_FIELD_MASK(23, 0)
#define DLT7_LP_WUP_SHIFT 0

struct dsi_registers_s
{
  uint32_t disp0;
  uint32_t disp1;
  uint32_t stat;
  uint32_t hstx_to;
  uint32_t lprx_to;
  uint32_t ta_to;
  uint32_t pr_to;
  uint32_t phyc;
  uint32_t clt0;
  uint32_t clt1;
  uint32_t clt2;
  uint32_t dlt3;
  uint32_t dlt4;
  uint32_t dlt5;
  uint32_t dlt6;
  uint32_t dlt7;
  uint32_t afec0;
  uint32_t afec1;
  uint32_t id;
};

static const struct dsi_registers_s g_dsi_registers[2] =
{
  { 0x18, 0x1c, 0x2c, 0x30, 0x34, 0x38, 0x3c, 0x40,
    0x44, 0x48, 0x4c, 0x50, 0x54, 0x58, 0x5c, 0x60,
    0x64, 0x68, 0x74 },
  { 0x28, 0x2c, 0x38, 0x3c, 0x40, 0x44, 0x48, 0x4c,
    0x50, 0x54, 0x58, 0x5c, 0x60, 0x64, 0x68, 0x6c,
    0x70, 0x74, 0x8c }
};

struct dsi_timing_s
{
  uint32_t clt0;
  uint32_t clt1;
  uint32_t clt2;
  uint32_t dlt3;
  uint32_t dlt4;
  uint32_t dlt5;
  uint32_t dlt6;
  uint32_t dlt7;
};

static bool dsi_linked(const struct bcm2711_dsi_s *dsi)
{
  return dsi != NULL && dsi->identity == dsi && dsi->ready &&
         (dsi->config.variant == BCM2711_DSI0 ||
          dsi->config.variant == BCM2711_DSI1) &&
         dsi->ops.read32 != NULL && dsi->ops.write32 != NULL &&
         dsi->ops.barrier != NULL && dsi->ops.delay_us != NULL;
}

static const struct dsi_registers_s *dsi_registers(
  const struct bcm2711_dsi_s *dsi)
{
  return &g_dsi_registers[dsi->config.variant == BCM2711_DSI1 ? 1u : 0u];
}

static int dsi_fault(struct bcm2711_dsi_s *dsi, int error)
{
  dsi->fault = true;
  dsi->last_error = error;
  return error;
}

static int dsi_read(struct bcm2711_dsi_s *dsi, uint32_t offset,
                    uint32_t *value)
{
  int ret;

  if (value == NULL)
    {
      return -EINVAL;
    }
  ret = dsi->ops.read32(dsi->ops.context, dsi->base, offset, value);
  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0 && *value == UINT32_MAX)
    {
      ret = -EIO;
    }
  return ret;
}

static int dsi_read_verify(struct bcm2711_dsi_s *dsi, uint32_t offset,
                           uint32_t expected)
{
  uint32_t value;
  int ret = dsi_read(dsi, offset, &value);

  return ret < 0 ? ret : value == expected ? 0 : -EUCLEAN;
}

static int dsi_write_verify(struct bcm2711_dsi_s *dsi, uint32_t offset,
                            uint32_t value)
{
  int ret = dsi->ops.write32(dsi->ops.context, dsi->base, offset, value);

  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      dsi->ops.barrier(dsi->ops.context);
      ret = dsi_read_verify(dsi, offset, value);
    }
  return ret;
}

static int dsi_write_self_clearing(struct bcm2711_dsi_s *dsi,
                                   uint32_t offset, uint32_t value)
{
  uint32_t observed;
  int ret = dsi->ops.write32(dsi->ops.context, dsi->base, offset, value);

  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      dsi->ops.barrier(dsi->ops.context);
      ret = dsi_read(dsi, offset, &observed);
    }
  return ret;
}

static int dsi_set_bits(struct bcm2711_dsi_s *dsi, uint32_t offset,
                        uint32_t set, uint32_t clear)
{
  uint32_t value;
  int ret = dsi_read(dsi, offset, &value);

  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, offset, (value | set) & ~clear);
    }
  return ret;
}

static int dsi_hs_timing(uint64_t ui_ns, uint64_t ns, uint64_t ui,
                         uint32_t mask, uint32_t shift, uint32_t *value)
{
  uint64_t field = ui + (ns + ui_ns - 1u) / ui_ns;
  uint64_t maximum = mask >> shift;

  if (ui_ns == 0 || field > UINT32_MAX - 7u)
    {
      return -ERANGE;
    }
  field = (field + 7u) & ~UINT64_C(7);
  if (field > maximum || field > UINT32_MAX >> shift)
    {
      return -ERANGE;
    }
  *value = (uint32_t)field << shift;
  return 0;
}

static int dsi_timing(uint32_t hs_clock_hz, struct dsi_timing_s *timing)
{
  uint64_t ui_ns;
  uint32_t value;
  int ret;

  if (hs_clock_hz == 0)
    {
      return -EINVAL;
    }
  ui_ns = (UINT64_C(500000000) + hs_clock_hz - 1u) / hs_clock_hz;
  if (ui_ns == 0)
    {
      ui_ns = 1u;
    }

  timing->clt0 = 0;
  ret = dsi_hs_timing(ui_ns, 262u, 0u, CLT0_CZERO_MASK,
                      CLT0_CZERO_SHIFT, &value);
  if (ret == 0)
    {
      timing->clt0 |= value;
      ret = dsi_hs_timing(ui_ns, 0u, 8u, CLT0_CPRE_MASK,
                          CLT0_CPRE_SHIFT, &value);
    }
  if (ret == 0)
    {
      timing->clt0 |= value;
      ret = dsi_hs_timing(ui_ns, 38u, 0u, CLT0_CPREP_MASK,
                          CLT0_CPREP_SHIFT, &value);
    }
  if (ret == 0)
    {
      timing->clt0 |= value;
      timing->clt1 = 0;
      ret = dsi_hs_timing(ui_ns, 60u, 0u, CLT1_CTRAIL_MASK,
                          CLT1_CTRAIL_SHIFT, &value);
    }
  if (ret == 0)
    {
      timing->clt1 |= value;
      ret = dsi_hs_timing(ui_ns, 60u, 52u, CLT1_CPOST_MASK,
                          CLT1_CPOST_SHIFT, &value);
    }
  if (ret == 0)
    {
      timing->clt1 |= value;
      ret = dsi_hs_timing(ui_ns, 1000000u, 0u, CLT2_WUP_MASK,
                          CLT2_WUP_SHIFT, &timing->clt2);
    }
  if (ret == 0)
    {
      timing->dlt3 = 0;
      ret = dsi_hs_timing(ui_ns, 100u, 0u, DLT3_EXIT_MASK,
                          DLT3_EXIT_SHIFT, &value);
    }
  if (ret == 0)
    {
      timing->dlt3 |= value;
      ret = dsi_hs_timing(ui_ns, 105u, 6u, DLT3_ZERO_MASK,
                          DLT3_ZERO_SHIFT, &value);
    }
  if (ret == 0)
    {
      timing->dlt3 |= value;
      ret = dsi_hs_timing(ui_ns, 40u, 4u, DLT3_PRE_MASK,
                          DLT3_PRE_SHIFT, &value);
    }
  if (ret == 0)
    {
      timing->dlt3 |= value;
      timing->dlt4 = 0;
      ret = dsi_hs_timing(ui_ns, 60u, 0u, DLT4_LPX_MASK,
                          DLT4_LPX_SHIFT, &value);
    }
  if (ret == 0)
    {
      uint32_t trail;

      timing->dlt4 |= value;
      ret = dsi_hs_timing(ui_ns, 0u, 8u,
                          DSI_FIELD_MASK(17, 9), 9u, &trail);
      if (ret == 0)
        {
          ret = dsi_hs_timing(ui_ns, 60u, 4u,
                              DSI_FIELD_MASK(17, 9), 9u, &value);
        }
      if (ret == 0)
        {
          timing->dlt4 |= trail > value ? trail : value;
          ret = dsi_hs_timing(ui_ns, 5000000u, 0u, DLT5_INIT_MASK,
                              DLT5_INIT_SHIFT, &timing->dlt5);
        }
    }
  if (ret == 0)
    {
      timing->dlt6 = DSI_FIELD(30u, DLT6_TA_GET_SHIFT) |
                     DSI_FIELD(6u, DLT6_TA_SURE_SHIFT) |
                     DSI_FIELD(24u, DLT6_TA_GO_SHIFT) |
                     DSI_FIELD(6u, DLT6_LP_LPX_SHIFT);
      timing->dlt7 = DSI_FIELD(100000u, DLT7_LP_WUP_SHIFT);
    }
  return ret;
}

int bcm2711_dsi_initialize(
  struct bcm2711_dsi_s *dsi, const struct bcm2711_dsi_ops_s *ops,
  uintptr_t base, const struct bcm2711_dsi_config_s *config)
{
  unsigned int numerator;

  if (dsi == NULL || dsi->identity != NULL || ops == NULL ||
      ops->read32 == NULL || ops->write32 == NULL || ops->barrier == NULL ||
      ops->delay_us == NULL || base == 0 || (base & 3u) != 0 ||
      config == NULL ||
      (config->variant != BCM2711_DSI0 &&
       config->variant != BCM2711_DSI1) ||
      config->lanes == 0 || config->lanes > BCM2711_DSI_MAX_LANES ||
      config->format < BCM2711_DSI_FORMAT_RGB565 ||
      config->format > BCM2711_DSI_FORMAT_RGB888)
    {
      return -EINVAL;
    }
  switch (config->format)
    {
      case BCM2711_DSI_FORMAT_RGB565:
        numerator = 16u;
        break;
      case BCM2711_DSI_FORMAT_RGB666_PACKED:
        numerator = 18u;
        break;
      case BCM2711_DSI_FORMAT_RGB666:
      case BCM2711_DSI_FORMAT_RGB888:
        numerator = 24u;
        break;
      default:
        return -EINVAL;
    }
  if (numerator % config->lanes != 0u)
    {
      return -EINVAL;
    }

  memset(dsi, 0, sizeof(*dsi));
  dsi->ops = *ops;
  dsi->config = *config;
  dsi->base = base;
  dsi->divider = numerator / config->lanes;
  dsi->identity = dsi;
  dsi->ready = true;
  return 0;
}

int bcm2711_dsi_identify(struct bcm2711_dsi_s *dsi)
{
  uint32_t identity;
  int ret;

  if (!dsi_linked(dsi) || dsi->fault)
    {
      return dsi_linked(dsi) ? -EUCLEAN : -EINVAL;
    }
  ret = dsi_read(dsi, dsi_registers(dsi)->id, &identity);
  if (ret < 0)
    {
      return dsi_fault(dsi, ret);
    }
  if (identity != BCM2711_DSI_ID_VALUE)
    {
      return dsi_fault(dsi, -ENODEV);
    }
  dsi->identity_value = identity;
  dsi->identified = true;
  return 0;
}

static int dsi_program(struct bcm2711_dsi_s *dsi,
                       const struct dsi_timing_s *timing)
{
  const struct dsi_registers_s *reg = dsi_registers(dsi);
  uint32_t afec0;
  uint32_t afec1;
  uint32_t phyc;
  uint32_t disp0;
  uint32_t stat;
  uint32_t reset_fifo = dsi->config.variant == BCM2711_DSI1 ?
                       CTRL_RESET_FIFOS_1 : CTRL_RESET_FIFOS_0;
  uint32_t clane = dsi->config.variant == BCM2711_DSI1 ?
                   PHYC_CLANE_ENABLE_1 : PHYC_CLANE_ENABLE_0;
  uint32_t continuous = dsi->config.variant == BCM2711_DSI1 ?
                        PHYC_CONTINUOUS_1 : PHYC_CONTINUOUS_0;
  uint32_t lpd_shift = dsi->config.variant == BCM2711_DSI1 ? 20u : 12u;
  uint32_t reset_bit = dsi->config.variant == BCM2711_DSI1 ?
                       AFEC0_RESET_1 : AFEC0_RESET_0;
  int ret;

  dsi->active = true;
  ret = dsi_write_self_clearing(dsi, 0x00u,
                                CTRL_SOFT_RESET_CFG | reset_fifo);
  if (ret == 0)
    {
      ret = dsi_write_verify(
        dsi, 0x00u, CTRL_HSDT_EOT_DISABLE | CTRL_RX_LPDT_EOT_DISABLE);
    }
  if (ret == 0)
    {
      ret = dsi_read(dsi, reg->stat, &stat);
      if (ret == 0)
        {
          ret = dsi_write_self_clearing(dsi, reg->stat, stat);
        }
    }

  if (dsi->config.variant == BCM2711_DSI0)
    {
      afec0 = AFEC_CALIBRATION_U32;
      if (dsi->config.lanes < 2u)
        {
          afec0 |= AFEC0_PD_DLANE1_0;
        }
      afec1 = AFEC1_IDR_DLANE1_0 | AFEC1_IDR_DLANE0_0 |
              AFEC1_IDR_CLANE_0;
    }
  else
    {
      afec0 = AFEC_CALIBRATION_U32 | AFEC0_IDR_CLANE_1 |
              AFEC0_IDR_DLANE0_1 | AFEC0_IDR_DLANE1_1 |
              AFEC0_IDR_DLANE2_1 | AFEC0_IDR_DLANE3_1;
      if (dsi->config.lanes < 4u)
        {
          afec0 |= AFEC0_PD_DLANE3_1;
        }
      if (dsi->config.lanes < 3u)
        {
          afec0 |= AFEC0_PD_DLANE2_1;
        }
      if (dsi->config.lanes < 2u)
        {
          afec0 |= AFEC0_PD_DLANE1_1;
        }
      afec1 = 0;
    }
  afec0 |= reset_bit;

  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->afec0, afec0);
    }
  if (ret == 0)
    {
      ret = dsi->ops.delay_us(dsi->ops.context, 1000u);
      if (ret > 0)
        {
          ret = -EIO;
        }
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->afec1, afec1);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->clt0, timing->clt0);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->clt1, timing->clt1);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->clt2, timing->clt2);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->dlt3, timing->dlt3);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->dlt4, timing->dlt4);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->dlt5, timing->dlt5);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->dlt6, timing->dlt6);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->dlt7, timing->dlt7);
    }

  phyc = PHYC_DLANE0_ENABLE;
  if (dsi->config.lanes >= 2u)
    {
      phyc |= PHYC_DLANE1_ENABLE;
    }
  if (dsi->config.lanes >= 3u)
    {
      phyc |= PHYC_DLANE2_ENABLE;
    }
  if (dsi->config.lanes >= 4u)
    {
      phyc |= PHYC_DLANE3_ENABLE;
    }
  phyc |= clane | ((uint32_t)5u << lpd_shift);
  if (!dsi->config.clock_noncontinuous)
    {
      phyc |= continuous;
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->phyc, phyc);
    }
  if (ret == 0)
    {
      ret = dsi_set_bits(dsi, 0x00u, CTRL_CAL_BYTE, 0u);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->hstx_to, 0u);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->lprx_to, 0x00ffffffu);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->ta_to, 100000u);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->pr_to, 100000u);
    }
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->disp1,
                             DISP1_FORMAT_32BIT_LE | DISP1_ENABLE);
    }
  if (ret == 0)
    {
      ret = dsi_set_bits(dsi, 0x00u, CTRL_PORT_ENABLE, 0u);
    }
  if (ret == 0)
    {
      ret = dsi_set_bits(dsi, reg->afec0, 0u, reset_bit);
    }
  if (ret == 0)
    {
      ret = dsi_read(dsi, reg->afec0, &stat);
      if (ret == 0 &&
          (stat & (dsi->config.variant == BCM2711_DSI1 ?
                   AFEC0_LATCH_ULPS_1 : AFEC0_LATCH_ULPS_0)) != 0u)
        {
          ret = -EUCLEAN;
        }
    }

  disp0 = ((dsi->divider & 0x1ffu) << 13) | DISP0_LP_STOP_FRAME |
          DISP0_ST_END |
          (((uint32_t)dsi->config.format << DISP0_FORMAT_SHIFT) &
           DISP0_FORMAT_MASK) |
          DISP0_ENABLE;
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->disp0, disp0);
    }
  if (ret < 0)
    {
      return dsi_fault(dsi, ret);
    }
  return 0;
}

int bcm2711_dsi_start(struct bcm2711_dsi_s *dsi, uint32_t hs_clock_hz)
{
  struct dsi_timing_s timing;
  int ret;

  if (!dsi_linked(dsi) || !dsi->identified)
    {
      return -ENODEV;
    }
  if (dsi->fault)
    {
      return -EUCLEAN;
    }
  if (dsi->active)
    {
      return -EBUSY;
    }
  ret = dsi_timing(hs_clock_hz, &timing);
  if (ret < 0)
    {
      return ret;
    }
  dsi->hs_clock_hz = hs_clock_hz;
  return dsi_program(dsi, &timing);
}

int bcm2711_dsi_stop(struct bcm2711_dsi_s *dsi)
{
  const struct dsi_registers_s *reg;
  uint32_t value;
  int ret;

  if (!dsi_linked(dsi) || !dsi->active)
    {
      return -ENODEV;
    }
  if (dsi->fault)
    {
      return -EUCLEAN;
    }
  reg = dsi_registers(dsi);
  ret = dsi_read(dsi, reg->disp0, &value);
  if (ret == 0)
    {
      ret = dsi_write_verify(dsi, reg->disp0, value & ~DISP0_ENABLE);
    }
  if (ret == 0)
    {
      ret = dsi_set_bits(dsi, 0x00u, 0u, CTRL_PORT_ENABLE);
    }
  if (ret == 0)
    {
      ret = dsi_set_bits(dsi, reg->phyc, 0u,
                         PHYC_DLANE_ENABLES |
                         (dsi->config.variant == BCM2711_DSI1 ?
                          PHYC_CLANE_ENABLE_1 : PHYC_CLANE_ENABLE_0));
    }
  if (ret < 0)
    {
      return dsi_fault(dsi, ret);
    }
  dsi->active = false;
  dsi->hs_clock_hz = 0;
  return 0;
}

int bcm2711_dsi_recover_close(struct bcm2711_dsi_s *dsi)
{
  const struct dsi_registers_s *reg;
  uint32_t value;
  int ret = 0;

  if (!dsi_linked(dsi))
    {
      return -ENODEV;
    }
  if (!dsi->fault)
    {
      return dsi->active ? bcm2711_dsi_stop(dsi) : 0;
    }
  reg = dsi_registers(dsi);
  if (dsi->active)
    {
      ret = dsi_read(dsi, reg->disp0, &value);
      if (ret == 0)
        {
          ret = dsi_write_verify(dsi, reg->disp0,
                                 value & ~DISP0_ENABLE);
        }
      if (ret == 0)
        {
          ret = dsi_set_bits(dsi, 0x00u, 0u, CTRL_PORT_ENABLE);
        }
      if (ret == 0)
        {
          ret = dsi_set_bits(dsi, reg->phyc, 0u,
                             PHYC_DLANE_ENABLES |
                             (dsi->config.variant == BCM2711_DSI1 ?
                              PHYC_CLANE_ENABLE_1 : PHYC_CLANE_ENABLE_0));
        }
    }
  if (ret < 0)
    {
      return dsi_fault(dsi, ret);
    }
  dsi->active = false;
  dsi->hs_clock_hz = 0;
  dsi->fault = false;
  dsi->last_error = 0;
  return 0;
}

int bcm2711_dsi_uninitialize(struct bcm2711_dsi_s *dsi)
{
  if (!dsi_linked(dsi))
    {
      return -ENODEV;
    }
  if (dsi->fault)
    {
      return -EUCLEAN;
    }
  if (dsi->active)
    {
      return -EBUSY;
    }
  memset(dsi, 0, sizeof(*dsi));
  return 0;
}

int bcm2711_dsi_get_status(const struct bcm2711_dsi_s *dsi,
                           struct bcm2711_dsi_status_s *status)
{
  if (!dsi_linked(dsi) || status == NULL ||
      (const void *)dsi == (const void *)status)
    {
      return -EINVAL;
    }
  memset(status, 0, sizeof(*status));
  status->identity = dsi->identity_value;
  status->hs_clock_hz = dsi->hs_clock_hz;
  status->divider = dsi->divider;
  status->last_error = dsi->last_error;
  status->identified = dsi->identified;
  status->active = dsi->active;
  status->fault = dsi->fault;
  status->ready = dsi->ready;
  return 0;
}
