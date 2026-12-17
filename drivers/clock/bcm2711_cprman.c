/****************************************************************************
 * drivers/clock/bcm2711_cprman.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * BCM2711 CPRMAN register layout and rate equations cross-checked against
 * Linux v6.12 drivers/clk/bcm/clk-bcm2835.c (GPL-2.0+). This independent
 * implementation provides read-only clock observation for validated boards.
 ****************************************************************************/

#include "sinxos/errno.h"

#include "bcm2711_cprman.h"

#define CM_ENABLE         (1u << 4)
#define CM_SRC_MASK       0xfu

#define A2W_PLLA_CTRL     0x1100u
#define A2W_PLLC_CTRL     0x1120u
#define A2W_PLLD_CTRL     0x1140u
#define A2W_PLLH_CTRL     0x1160u
#define A2W_PLLA_FRAC     0x1200u
#define A2W_PLLC_FRAC     0x1220u
#define A2W_PLLD_FRAC     0x1240u
#define A2W_PLLH_FRAC     0x1260u
#define A2W_PLLA_CORE     0x1400u
#define A2W_PLLA_PER      0x1500u
#define A2W_PLLC_CORE2    0x1320u
#define A2W_PLLC_CORE1    0x1420u
#define A2W_PLLC_PER      0x1520u
#define A2W_PLLC_CORE0    0x1620u
#define A2W_PLLD_CORE     0x1440u
#define A2W_PLLD_PER      0x1540u
#define A2W_PLLH_AUX      0x1360u

#define A2W_PLL_CTRL_NDIV_MASK  0x000003ffu
#define A2W_PLL_CTRL_PDIV_MASK  0x00007000u
#define A2W_PLL_CTRL_PDIV_SHIFT 12u
#define A2W_PLL_FRAC_BITS       20u
#define A2W_PLL_FRAC_MASK       ((1u << A2W_PLL_FRAC_BITS) - 1u)
#define A2W_PLL_CHANNEL_DIV_MASK 0xffu

enum clock_parent_kind_e
{
  CLOCK_PARENT_OSC,
  CLOCK_PARENT_PER,
  CLOCK_PARENT_VPU
};

struct cprman_clock_desc_s
{
  uint32_t ctl_offset;
  uint32_t div_offset;
  unsigned int int_bits;
  unsigned int frac_bits;
  enum clock_parent_kind_e parent_kind;
};

static uint32_t cprman_read(const struct bcm2711_cprman_s *cprman,
                            uint32_t offset)
{
  return cprman->base[offset / sizeof(uint32_t)];
}

static uint64_t cprman_pll_rate(const struct bcm2711_cprman_s *cprman,
                                uint32_t ctrl_offset, uint32_t frac_offset)
{
  uint32_t ctrl = cprman_read(cprman, ctrl_offset);
  uint32_t frac = cprman_read(cprman, frac_offset) & A2W_PLL_FRAC_MASK;
  uint32_t ndiv = ctrl & A2W_PLL_CTRL_NDIV_MASK;
  uint32_t pdiv = (ctrl & A2W_PLL_CTRL_PDIV_MASK) >>
                  A2W_PLL_CTRL_PDIV_SHIFT;
  uint64_t numerator;

  if (pdiv == 0)
    {
      return 0;
    }

  numerator = (uint64_t)cprman->oscillator_hz *
              (((uint64_t)ndiv << A2W_PLL_FRAC_BITS) + frac);
  return numerator / pdiv >> A2W_PLL_FRAC_BITS;
}

static uint32_t cprman_pll_channel_rate(
  const struct bcm2711_cprman_s *cprman, uint32_t ctrl_offset,
  uint32_t frac_offset, uint32_t channel_offset)
{
  uint64_t rate = cprman_pll_rate(cprman, ctrl_offset, frac_offset);
  uint32_t divider = cprman_read(cprman, channel_offset) &
                     A2W_PLL_CHANNEL_DIV_MASK;

  if (divider == 0)
    {
      return 0;
    }

  rate /= divider;
  return rate > UINT32_MAX ? UINT32_MAX : (uint32_t)rate;
}

static uint32_t cprman_parent_rate(const struct bcm2711_cprman_s *cprman,
                                   enum clock_parent_kind_e kind,
                                   unsigned int source)
{
  if (source == 1u)
    {
      return cprman->oscillator_hz;
    }

  if (kind == CLOCK_PARENT_OSC)
    {
      return 0;
    }

  if (kind == CLOCK_PARENT_PER)
    {
      switch (source)
        {
        case 4:
          return cprman_pll_channel_rate(cprman, A2W_PLLA_CTRL,
                                         A2W_PLLA_FRAC, A2W_PLLA_PER);
        case 5:
          return cprman_pll_channel_rate(cprman, A2W_PLLC_CTRL,
                                         A2W_PLLC_FRAC, A2W_PLLC_PER);
        case 6:
          return cprman_pll_channel_rate(cprman, A2W_PLLD_CTRL,
                                         A2W_PLLD_FRAC, A2W_PLLD_PER);
        case 7:
          return cprman_pll_channel_rate(cprman, A2W_PLLH_CTRL,
                                         A2W_PLLH_FRAC, A2W_PLLH_AUX);
        default:
          return 0;
        }
    }

  switch (source)
    {
    case 4:
      return cprman_pll_channel_rate(cprman, A2W_PLLA_CTRL,
                                     A2W_PLLA_FRAC, A2W_PLLA_CORE);
    case 5:
      return cprman_pll_channel_rate(cprman, A2W_PLLC_CTRL,
                                     A2W_PLLC_FRAC, A2W_PLLC_CORE0);
    case 6:
      return cprman_pll_channel_rate(cprman, A2W_PLLD_CTRL,
                                     A2W_PLLD_FRAC, A2W_PLLD_CORE);
    case 7:
      return cprman_pll_channel_rate(cprman, A2W_PLLH_CTRL,
                                     A2W_PLLH_FRAC, A2W_PLLH_AUX);
    case 8:
      return cprman_pll_channel_rate(cprman, A2W_PLLC_CTRL,
                                     A2W_PLLC_FRAC, A2W_PLLC_CORE1);
    case 9:
      return cprman_pll_channel_rate(cprman, A2W_PLLC_CTRL,
                                     A2W_PLLC_FRAC, A2W_PLLC_CORE2);
    default:
      return 0;
    }
}

static const struct cprman_clock_desc_s *cprman_desc(unsigned int clock_id)
{
  static const struct cprman_clock_desc_s desc[] =
    {
      [BCM2711_CPRMAN_CLOCK_TIMER] =
        { 0x0e8u, 0x0ecu, 6, 12, CLOCK_PARENT_OSC },
      [BCM2711_CPRMAN_CLOCK_UART] =
        { 0x0f0u, 0x0f4u, 10, 12, CLOCK_PARENT_PER },
      [BCM2711_CPRMAN_CLOCK_VPU] =
        { 0x008u, 0x00cu, 12, 8, CLOCK_PARENT_VPU },
      [BCM2711_CPRMAN_CLOCK_V3D] =
        { 0x038u, 0x03cu, 4, 8, CLOCK_PARENT_VPU },
      [BCM2711_CPRMAN_CLOCK_ISP] =
        { 0x030u, 0x034u, 4, 8, CLOCK_PARENT_VPU },
      [BCM2711_CPRMAN_CLOCK_H264] =
        { 0x028u, 0x02cu, 4, 8, CLOCK_PARENT_VPU },
      [BCM2711_CPRMAN_CLOCK_VEC] =
        { 0x0f8u, 0x0fcu, 4, 0, CLOCK_PARENT_PER },
      [BCM2711_CPRMAN_CLOCK_HSM] =
        { 0x088u, 0x08cu, 4, 8, CLOCK_PARENT_PER },
      [BCM2711_CPRMAN_CLOCK_SDRAM] =
        { 0x1a8u, 0x1acu, 6, 0, CLOCK_PARENT_VPU },
      [BCM2711_CPRMAN_CLOCK_TSENS] =
        { 0x0e0u, 0x0e4u, 5, 0, CLOCK_PARENT_OSC },
      [BCM2711_CPRMAN_CLOCK_EMMC] =
        { 0x1c0u, 0x1c4u, 4, 8, CLOCK_PARENT_PER },
      [BCM2711_CPRMAN_CLOCK_PWM] =
        { 0x0a0u, 0x0a4u, 12, 12, CLOCK_PARENT_PER },
      [BCM2711_CPRMAN_CLOCK_GP0] =
        { 0x070u, 0x074u, 12, 12, CLOCK_PARENT_PER },
      [BCM2711_CPRMAN_CLOCK_GP1] =
        { 0x078u, 0x07cu, 12, 12, CLOCK_PARENT_PER },
      [BCM2711_CPRMAN_CLOCK_GP2] =
        { 0x080u, 0x084u, 12, 12, CLOCK_PARENT_PER },
      [BCM2711_CPRMAN_CLOCK_SMI] =
        { 0x0b0u, 0x0b4u, 4, 8, CLOCK_PARENT_PER },
      [BCM2711_CPRMAN_CLOCK_DPI] =
        { 0x068u, 0x06cu, 4, 8, CLOCK_PARENT_PER },
      [BCM2711_CPRMAN_CLOCK_CAM0] =
        { 0x040u, 0x044u, 4, 8, CLOCK_PARENT_PER },
      [BCM2711_CPRMAN_CLOCK_CAM1] =
        { 0x048u, 0x04cu, 4, 8, CLOCK_PARENT_PER },
      [BCM2711_CPRMAN_CLOCK_EMMC2] =
        { 0x1d0u, 0x1d4u, 4, 8, CLOCK_PARENT_PER }
    };

  if (clock_id >= sizeof(desc) / sizeof(desc[0]) ||
      desc[clock_id].ctl_offset == 0)
    {
      return NULL;
    }

  return &desc[clock_id];
}

int bcm2711_cprman_initialize(struct bcm2711_cprman_s *cprman,
                              volatile uint32_t *base, size_t size,
                              uint32_t oscillator_hz)
{
  if (cprman == NULL || base == NULL ||
      ((uintptr_t)base & (sizeof(uint32_t) - 1u)) != 0 ||
      size < BCM2711_CPRMAN_MIN_SIZE || oscillator_hz == 0)
    {
      return -EINVAL;
    }

  cprman->base = base;
  cprman->size = size;
  cprman->oscillator_hz = oscillator_hz;
  return 0;
}

int bcm2711_cprman_get_clock(const struct bcm2711_cprman_s *cprman,
                             unsigned int clock_id,
                             struct bcm2711_cprman_clock_info_s *info)
{
  const struct cprman_clock_desc_s *desc;
  struct bcm2711_cprman_clock_info_s result;
  uint64_t numerator;
  uint32_t divider;
  unsigned int shift;

  if (cprman == NULL || cprman->base == NULL ||
      cprman->size < BCM2711_CPRMAN_MIN_SIZE ||
      cprman->oscillator_hz == 0 || info == NULL)
    {
      return -EINVAL;
    }

  desc = cprman_desc(clock_id);
  if (desc == NULL)
    {
      return -ENODEV;
    }

  if (desc->ctl_offset + sizeof(uint32_t) > cprman->size ||
      desc->div_offset + sizeof(uint32_t) > cprman->size)
    {
      return -EINVAL;
    }

  result.ctl = cprman_read(cprman, desc->ctl_offset);
  result.div = cprman_read(cprman, desc->div_offset);
  result.enabled = (result.ctl & CM_ENABLE) != 0;
  result.source = result.ctl & CM_SRC_MASK;
  result.parent_hz = cprman_parent_rate(cprman, desc->parent_kind,
                                        result.source);
  result.rate_hz = 0;

  if (result.parent_hz != 0)
    {
      if (desc->int_bits == 0 && desc->frac_bits == 0)
        {
          result.rate_hz = result.parent_hz;
        }
      else
        {
          shift = 12u - desc->frac_bits;
          divider = (result.div >> shift) &
                    ((1u << (desc->int_bits + desc->frac_bits)) - 1u);
          if (divider != 0)
            {
              numerator = (uint64_t)result.parent_hz << desc->frac_bits;
              result.rate_hz = numerator / divider;
            }
        }
    }

  *info = result;
  return 0;
}


int bcm2711_cprman_enable_clock(struct bcm2711_cprman_s *cprman,
                                unsigned int clock_id,
                                uint32_t max_rate_hz)
{
  const struct cprman_clock_desc_s *desc;
  uint32_t ctl;
  uint32_t div;
  uint32_t source;
  uint32_t parent_hz;
  uint32_t min_divider;
  uint32_t max_divider;
  uint64_t divider;
  unsigned int shift;

  if (cprman == NULL || cprman->base == NULL ||
      cprman->size < BCM2711_CPRMAN_MIN_SIZE ||
      cprman->oscillator_hz == 0 || max_rate_hz == 0)
    {
      return -EINVAL;
    }

  desc = cprman_desc(clock_id);
  if (desc == NULL)
    {
      return -ENODEV;
    }

  if (desc->ctl_offset + sizeof(uint32_t) > cprman->size ||
      desc->div_offset + sizeof(uint32_t) > cprman->size)
    {
      return -EINVAL;
    }

  ctl = cprman_read(cprman, desc->ctl_offset);
  if ((ctl & CM_ENABLE) != 0)
    {
      return 0;
    }

  source = ctl & CM_SRC_MASK;
  parent_hz = cprman_parent_rate(cprman, desc->parent_kind, source);
  if (parent_hz == 0)
    {
      if (desc->parent_kind == CLOCK_PARENT_OSC)
        {
          source = 1;
        }
      else if (desc->parent_kind == CLOCK_PARENT_PER)
        {
          source = 6;
        }
      else
        {
          source = 4;
        }

      parent_hz = cprman_parent_rate(cprman, desc->parent_kind, source);
      if (parent_hz == 0 && source != 1)
        {
          source = 1;
          parent_hz = cprman->oscillator_hz;
        }
    }

  if (parent_hz == 0)
    {
      return -ENOTSUP;
    }

  if (desc->int_bits + desc->frac_bits < 32)
    {
      max_divider = (1u << (desc->int_bits + desc->frac_bits)) - 1u;
    }
  else
    {
      max_divider = UINT32_MAX;
    }

  min_divider = 1u << desc->frac_bits;
  divider = ((uint64_t)parent_hz << desc->frac_bits) + max_rate_hz - 1u;
  divider /= max_rate_hz;
  if (divider < min_divider)
    {
      divider = min_divider;
    }

  if (divider > max_divider)
    {
      divider = max_divider;
    }

  shift = 12u - desc->frac_bits;
  div = (uint32_t)divider << shift;
  cprman->base[desc->div_offset / sizeof(uint32_t)] = div;
  cprman->base[desc->ctl_offset / sizeof(uint32_t)] =
    (ctl & ~(CM_SRC_MASK | CM_ENABLE)) | source | CM_ENABLE;
  return 0;
}
