/****************************************************************************
 * drivers/clock/bcm2711_cprman.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * BCM2711 CPRMAN register layout and rate equations cross-checked against
 * Linux v6.12 drivers/clk/bcm/clk-bcm2835.c (GPL-2.0+). This independent
 * implementation provides clock observation and bounded gate transactions.
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_cprman.h"

#define CM_ENABLE         (1u << 4)
#define CM_KILL           (1u << 5)
#define CM_GATE           (1u << 6)
#define CM_BUSY           (1u << 7)
#define CM_STATUS         (CM_BUSY | (1u << 8))
#define CM_FRAC           (1u << 9)
#define CM_MASH           (3u << 9)
#define CM_SRC_MASK       0xfu
#define CM_PASSWORD       0x5a000000u
#define CM_VALUE          0x00ffffffu
#define CM_POLL_LIMIT     10000u
#define CM_PLLD           0x10cu
#define CM_PLLD_LOAD_DSI0 (1u << 0)
#define CM_PLLD_HOLD_DSI0 (1u << 1)
#define CM_PLLD_LOAD_DSI1 (1u << 2)
#define CM_PLLD_HOLD_DSI1 (1u << 3)
#define CM_DSI0ECTL       0x058u
#define CM_DSI0EDIV       0x05cu
#define CM_DSI0PCTL       0x060u
#define CM_DSI0PDIV       0x064u
#define CM_DSI1ECTL       0x158u
#define CM_DSI1EDIV       0x15cu
#define CM_DSI1PCTL       0x160u
#define CM_DSI1PDIV       0x164u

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
#define A2W_PLLD_DSI0     0x1340u
#define A2W_PLLD_DSI1     0x1640u
#define A2W_PLLH_AUX      0x1360u

#define A2W_PLL_CTRL_NDIV_MASK  0x000003ffu
#define A2W_PLL_CTRL_PDIV_MASK  0x00007000u
#define A2W_PLL_CTRL_PDIV_SHIFT 12u
#define A2W_PLL_FRAC_BITS       20u
#define A2W_PLL_FRAC_MASK       ((1u << A2W_PLL_FRAC_BITS) - 1u)
#define A2W_PLL_CHANNEL_DIV_MASK 0xffu
#define A2W_PLL_CHANNEL_DISABLE  (1u << 8)
#define A2W_PLL_CTRL_PRST_DISABLE (1u << 17)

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

static int gate_read_direct(void *context, unsigned int offset,
                             uint32_t *value)
{
  *value = cprman_read(context, offset);
  return 0;
}

static int gate_write_direct(void *context, unsigned int offset,
                              uint32_t value)
{
  struct bcm2711_cprman_s *cprman = context;
  cprman->base[offset / sizeof(uint32_t)] = value;
  return 0;
}

static void gate_barrier_direct(void *context)
{
  (void)context;
  ARM64_DSB();
}

static void gate_relax_direct(void *context)
{
  (void)context;
  up_udelay(1);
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
      /* The eight-bit PLL channel divider encodes its maximum at zero.
       * This is distinct from a zero CM fixed-point divider below.
       */
      divider = A2W_PLL_CHANNEL_DIV_MASK + 1u;
    }

  rate /= divider;
  /* Do not understate an unrepresentable source when planning a ceiling. */
  return rate > UINT32_MAX ? 0 : (uint32_t)rate;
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
      [BCM2711_CPRMAN_CLOCK_PCM] =
        { 0x098u, 0x09cu, 12, 12, CLOCK_PARENT_PER },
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

  if (cprman->identity != NULL)
    {
      return cprman->identity != cprman || cprman->fault ||
             cprman->base != base || cprman->size != size ||
             cprman->oscillator_hz != oscillator_hz ? -EBUSY : 0;
    }

  cprman->base = base;
  cprman->size = size;
  cprman->oscillator_hz = oscillator_hz;
  cprman->identity = cprman;
  cprman->fault = false;
  cprman->gate_ops.read = gate_read_direct;
  cprman->gate_ops.write = gate_write_direct;
  cprman->gate_ops.barrier = gate_barrier_direct;
  cprman->gate_ops.relax = gate_relax_direct;
  cprman->gate_ops.context = cprman;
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

  if (cprman == NULL || cprman->identity != cprman || cprman->base == NULL ||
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
  /* VPU/core drives the peripheral bus and has no ENABLE bit. Its
   * source/rate must still be checked; "enabled" grants no stable-rate
   * contract with the firmware.
   */
  result.enabled = clock_id == BCM2711_CPRMAN_CLOCK_VPU ||
                   (result.ctl & CM_ENABLE) != 0;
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

int bcm2711_cprman_pcm_parent_hz(const struct bcm2711_cprman_s *cprman,
                                 unsigned int source, uint32_t *parent_hz)
{
  if (cprman == NULL || cprman->identity != cprman || cprman->base == NULL ||
      cprman->size < BCM2711_CPRMAN_MIN_SIZE || cprman->oscillator_hz == 0 ||
      parent_hz == NULL || (source != 1u && source != 6u))
    {
      return -EINVAL;
    }
  uint32_t rate = cprman_parent_rate(cprman, CLOCK_PARENT_PER, source);
  if (rate == 0)
    {
      return -ENODATA;
    }
  *parent_hz = rate;
  return 0;
}

int bcm2711_cprman_gate_ops(struct bcm2711_cprman_s *cprman,
                            const struct bcm2711_cprman_gate_ops_s *ops)
{
  if (cprman == NULL || cprman->identity != cprman || ops == NULL ||
      ops->read == NULL || ops->write == NULL || ops->barrier == NULL ||
      ops->relax == NULL)
    {
      return -EINVAL;
    }
  if (cprman->fault || cprman->leased || cprman->reservation != NULL)
    {
      return -EBUSY;
    }
  cprman->gate_ops = *ops;
  return 0;
}

static bool gate_mash(unsigned int id)
{
  return id == BCM2711_CPRMAN_CLOCK_GP0 ||
         id == BCM2711_CPRMAN_CLOCK_GP1 || id == BCM2711_CPRMAN_CLOCK_PWM;
}

static uint32_t gate_ctl_mask(unsigned int id)
{
  return CM_SRC_MASK | CM_ENABLE | CM_GATE |
         (gate_mash(id) ? CM_MASH : CM_FRAC);
}

static uint32_t gate_div_mask(const struct cprman_clock_desc_s *desc)
{
  return ((1u << (desc->int_bits + desc->frac_bits)) - 1u) <<
         (12u - desc->frac_bits);
}

static int gate_read(struct bcm2711_cprman_s *cprman,
                       unsigned int offset, uint32_t *value)
{
  int ret = cprman->gate_ops.read(cprman->gate_ops.context, offset, value);
  if (ret == 0)
    {
      *value &= CM_VALUE;
    }
  return ret;
}

static int gate_write(struct bcm2711_cprman_s *cprman,
                        unsigned int offset, uint32_t value, uint32_t ignore)
{
  uint32_t actual;
  int ret = cprman->gate_ops.write(cprman->gate_ops.context, offset,
                                  CM_PASSWORD | (value & CM_VALUE & ~ignore));
  cprman->gate_ops.barrier(cprman->gate_ops.context);
  if (ret == 0)
    {
      ret = gate_read(cprman, offset, &actual);
      if (ret == 0 && ((actual ^ value) & ~ignore) != 0)
        {
          ret = -EIO;
        }
    }
  return ret;
}

static int gate_wait(struct bcm2711_cprman_s *cprman,
                       const struct cprman_clock_desc_s *desc,
                       uint32_t expected, bool running)
{
  unsigned int i;
  for (i = 0; i < CM_POLL_LIMIT; i++)
    {
      uint32_t ctl;
      int ret = gate_read(cprman, desc->ctl_offset, &ctl);
      if (ret < 0)
        {
          return ret;
        }
      if (((ctl ^ expected) & ~CM_STATUS) != 0)
        {
          return -EIO;
        }
      if (((ctl & CM_BUSY) != 0) == running)
        {
          return 0;
        }
      cprman->gate_ops.relax(cprman->gate_ops.context);
    }
  return -ETIMEDOUT;
}

static int gate_verify_pair(struct bcm2711_cprman_s *cprman,
                              const struct cprman_clock_desc_s *desc,
                              uint32_t expected_ctl, uint32_t expected_div)
{
  uint32_t ctl;
  uint32_t div;
  int ret = gate_read(cprman, desc->ctl_offset, &ctl);
  if (ret == 0)
    {
      ret = gate_read(cprman, desc->div_offset, &div);
    }
  if (ret == 0 && (((ctl ^ expected_ctl) & ~CM_STATUS) != 0 ||
                  div != expected_div))
    {
      ret = -EUCLEAN;
    }
  return ret;
}

int bcm2711_cprman_recover(struct bcm2711_cprman_s *cprman)
{
  const struct cprman_clock_desc_s *desc;
  uint32_t ctl;
  uint32_t div;
  int ret;
  if (cprman == NULL || cprman->identity != cprman)
    {
      return -EINVAL;
    }
  if (!cprman->fault && !cprman->leased)
    {
      return 0;
    }
  desc = cprman_desc(cprman->fault_clock);
  if (desc == NULL || cprman->fault_clock == BCM2711_CPRMAN_CLOCK_VPU)
    {
      return -EUCLEAN;
    }
  ret = gate_read(cprman, desc->ctl_offset, &ctl);
  if (ret == 0)
    {
      ret = gate_read(cprman, desc->div_offset, &div);
    }
  if (ret == 0 &&
      (((ctl ^ cprman->saved_ctl) &
         ~(gate_ctl_mask(cprman->fault_clock) | CM_STATUS)) != 0 ||
       ((div ^ cprman->saved_div) & ~gate_div_mask(desc)) != 0))
    {
      /* Do not overwrite another owner's or an undocumented field. */
      ret = -EUCLEAN;
    }
  if (ret == 0 && (ctl & CM_ENABLE) != 0)
    {
      ctl &= ~CM_ENABLE;
      ret = gate_write(cprman, desc->ctl_offset, ctl, CM_STATUS);
    }
  if (ret == 0)
    {
      ret = gate_wait(cprman, desc, ctl, false);
    }
  if (ret == 0)
    {
      ret = gate_verify_pair(cprman, desc, ctl, div);
    }
  /* Never change source/divider while the clock is still BUSY. */
  if (ret == 0)
    {
      ret = gate_write(cprman, desc->div_offset, cprman->saved_div, 0);
    }
  if (ret == 0)
    {
      ret = gate_verify_pair(cprman, desc, ctl, cprman->saved_div);
    }
  if (ret == 0)
    {
      ret = gate_write(cprman, desc->ctl_offset, cprman->saved_ctl, CM_STATUS);
    }
  if (ret == 0)
    {
      ret = gate_wait(cprman, desc, cprman->saved_ctl, false);
    }
  if (ret == 0)
    {
      cprman->fault = false;
      cprman->leased = false;
    }
  else
    {
      cprman->fault = true;
    }
  return ret;
}

int bcm2711_cprman_enable_clock(struct bcm2711_cprman_s *cprman,
                                unsigned int clock_id,
                                uint32_t max_rate_hz)
{
  const struct cprman_clock_desc_s *desc;
  uint32_t ctl;
  uint32_t div;
  uint32_t original_div;
  uint32_t target;
  uint32_t source;
  uint32_t parent_hz;
  uint32_t min_divider;
  uint32_t max_divider;
  uint64_t divider;
  unsigned int shift;
  int ret;

  if (cprman == NULL || cprman->identity != cprman || cprman->base == NULL ||
      cprman->size < BCM2711_CPRMAN_MIN_SIZE ||
      cprman->oscillator_hz == 0 || max_rate_hz == 0)
    {
      return -EINVAL;
    }

  /* Never send generic gate/source/divider writes to the critical VPU
   * clock. Observing this clock does not authorize changing it.
   */
  if (clock_id == BCM2711_CPRMAN_CLOCK_VPU)
    {
      return -EPERM;
    }
  if (clock_id == BCM2711_CPRMAN_CLOCK_PCM)
    {
      /* PCM needs the exact-rate transaction below, not the generic enable
       * path that plans only a maximum and never changes an enabled clock.
       */
      return -ENOTSUP;
    }
  if (cprman->leased || cprman->reservation != NULL)
    {
      return -EBUSY;
    }
  if (cprman->fault)
    {
      return -EIO;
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

  ret = gate_read(cprman, desc->ctl_offset, &ctl);
  if (ret < 0)
    {
      return ret;
    }
  if ((ctl & CM_ENABLE) != 0)
    {
      struct bcm2711_cprman_clock_info_s info;
      ret = bcm2711_cprman_get_clock(cprman, clock_id, &info);
      if (ret < 0)
        {
          return ret;
        }
      if ((ctl & (CM_KILL | CM_BUSY)) != CM_BUSY || info.rate_hz == 0)
        {
          return -EIO;
        }
      return info.rate_hz > max_rate_hz ? -ERANGE : 0;
    }
  if ((ctl & (CM_BUSY | CM_KILL)) != 0)
    {
      return -EBUSY;
    }
  ret = gate_read(cprman, desc->div_offset, &original_div);
  if (ret < 0)
    {
      return ret;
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
  if (gate_mash(clock_id))
    {
      min_divider *= 2u;
      max_divider &= ~((1u << desc->frac_bits) - 1u);
    }
  divider = ((uint64_t)parent_hz << desc->frac_bits) + max_rate_hz - 1u;
  divider /= max_rate_hz;
  if (divider < min_divider)
    {
      divider = min_divider;
    }

  if (divider > max_divider)
    {
      return -ERANGE;
    }

  shift = 12u - desc->frac_bits;
  div = (original_div & ~gate_div_mask(desc)) | (uint32_t)divider << shift;
  target = (ctl & ~gate_ctl_mask(clock_id)) | source | CM_GATE;
  if ((divider & ((1u << desc->frac_bits) - 1u)) != 0)
    {
      target |= CM_FRAC; /* Fractional enable, or MASH order one. */
    }
  /* Detect CTL/DIV changes between planning and the first write. */
  {
    uint32_t again_ctl;
    uint32_t again_div;
    ret = gate_read(cprman, desc->ctl_offset, &again_ctl);
    if (ret == 0)
      {
        ret = gate_read(cprman, desc->div_offset, &again_div);
      }
    if (ret == 0 && (again_ctl != ctl || again_div != original_div))
      {
        ret = -EAGAIN;
      }
  }
  if (ret < 0)
    {
      return ret;
    }
  cprman->saved_ctl = ctl;
  cprman->saved_div = original_div;
  cprman->fault_clock = clock_id;
  cprman->fault = true; /* Publish recovery state before any write. */
  ret = gate_write(cprman, desc->ctl_offset, target, CM_STATUS);
  if (ret == 0)
    {
      ret = gate_wait(cprman, desc, target, false);
    }
  if (ret == 0)
    {
      ret = gate_verify_pair(cprman, desc, target, original_div);
    }
  if (ret == 0)
    {
      ret = gate_write(cprman, desc->div_offset, div, 0);
    }
  if (ret == 0)
    {
      ret = gate_verify_pair(cprman, desc, target, div);
    }
  if (ret == 0)
    {
      ret = gate_write(cprman, desc->ctl_offset, target | CM_ENABLE, CM_STATUS);
    }
  if (ret == 0)
    {
      ret = gate_wait(cprman, desc, target | CM_ENABLE, true);
    }
  if (ret == 0)
    {
      ret = gate_verify_pair(cprman, desc, target | CM_ENABLE, div);
    }
  if (ret == 0 &&
      cprman_parent_rate(cprman, desc->parent_kind, source) != parent_hz)
    {
      ret = -EAGAIN;
    }
  if (ret == 0)
    {
      cprman->fault = false;
    }
  else
    {
      /* Preserve the original operation error; fault tells the board
       * whether restoration failed and resources must stay resident.
       */
      (void)bcm2711_cprman_recover(cprman);
    }
  return ret;
}

static int cprman_acquire_fixed_clock_view(struct bcm2711_cprman_s *cprman,
                                           unsigned int clock_id,
                                           uint32_t max_rate_hz,
                                           uint32_t *actual_hz)
{
  const struct cprman_clock_desc_s *desc;
  uint32_t ctl;
  uint32_t div;
  uint32_t original_div;
  uint32_t target;
  uint32_t min_divider;
  uint32_t max_divider;
  uint64_t divider;
  unsigned int shift;
  int ret;

  if (cprman == NULL || cprman->identity != cprman ||
      actual_hz == NULL || max_rate_hz == 0 ||
      clock_id == BCM2711_CPRMAN_CLOCK_VPU ||
      clock_id == BCM2711_CPRMAN_CLOCK_PCM)
    {
      return -EINVAL;
    }
  if (cprman->fault)
    {
      return -EIO;
    }
  if (cprman->leased)
    {
      return -EBUSY;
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
  ret = gate_read(cprman, desc->ctl_offset, &ctl);
  if (ret == 0)
    {
      ret = gate_read(cprman, desc->div_offset, &original_div);
    }
  if (ret < 0)
    {
      return ret;
    }
  if ((ctl & CM_ENABLE) != 0 || (ctl & (CM_BUSY | CM_KILL)) != 0)
    {
      return -EBUSY;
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
  if (gate_mash(clock_id))
    {
      min_divider *= 2u;
      max_divider &= ~((1u << desc->frac_bits) - 1u);
    }
  divider = ((uint64_t)cprman->oscillator_hz << desc->frac_bits) +
            max_rate_hz - 1u;
  divider /= max_rate_hz;
  if (divider < min_divider)
    {
      divider = min_divider;
    }
  if (divider > max_divider)
    {
      return -ERANGE;
    }
  shift = 12u - desc->frac_bits;
  div = (original_div & ~gate_div_mask(desc)) | (uint32_t)divider << shift;
  target = (ctl & ~gate_ctl_mask(clock_id)) | 1u | CM_GATE;
  if ((divider & ((1u << desc->frac_bits) - 1u)) != 0)
    {
      target |= CM_FRAC;
    }

  uint32_t again_ctl;
  uint32_t again_div;
  ret = gate_read(cprman, desc->ctl_offset, &again_ctl);
  if (ret == 0)
    {
      ret = gate_read(cprman, desc->div_offset, &again_div);
    }
  if (ret == 0 && (again_ctl != ctl || again_div != original_div))
    {
      ret = -EAGAIN;
    }
  if (ret < 0)
    {
      return ret;
    }

  cprman->saved_ctl = ctl;
  cprman->saved_div = original_div;
  cprman->fault_clock = clock_id;
  cprman->leased = true;
  cprman->fault = true;
  ret = gate_write(cprman, desc->ctl_offset, target, CM_STATUS);
  if (ret == 0)
    {
      ret = gate_wait(cprman, desc, target, false);
    }
  if (ret == 0)
    {
      ret = gate_verify_pair(cprman, desc, target, original_div);
    }
  if (ret == 0)
    {
      ret = gate_write(cprman, desc->div_offset, div, 0);
    }
  if (ret == 0)
    {
      ret = gate_verify_pair(cprman, desc, target, div);
    }
  if (ret == 0)
    {
      ret = gate_write(cprman, desc->ctl_offset, target | CM_ENABLE,
                       CM_STATUS);
    }
  if (ret == 0)
    {
      ret = gate_wait(cprman, desc, target | CM_ENABLE, true);
    }
  if (ret == 0)
    {
      ret = gate_verify_pair(cprman, desc, target | CM_ENABLE, div);
    }
  if (ret < 0)
    {
      (void)bcm2711_cprman_recover(cprman);
      return ret;
    }
  cprman->fault = false;
  *actual_hz = (uint32_t)(((uint64_t)cprman->oscillator_hz <<
                           desc->frac_bits) / divider);
  return 0;
}

int bcm2711_cprman_acquire_fixed_clock(struct bcm2711_cprman_s *cprman,
                                       unsigned int clock_id,
                                       uint32_t max_rate_hz,
                                       uint32_t *actual_hz)
{
  if (cprman == NULL || cprman->identity != cprman)
    {
      return -EINVAL;
    }
  if (cprman->fault)
    {
      return -EIO;
    }
  if (cprman->leased || cprman->reservation != NULL)
    {
      return -EBUSY;
    }
  return cprman_acquire_fixed_clock_view(cprman, clock_id, max_rate_hz,
                                         actual_hz);
}

int bcm2711_cprman_release_clock(struct bcm2711_cprman_s *cprman)
{
  if (cprman == NULL || cprman->identity != cprman || !cprman->leased)
    {
      return -EINVAL;
    }
  return bcm2711_cprman_recover(cprman);
}

static bool clock_group_valid(
  const struct bcm2711_cprman_clock_group_s *group)
{
  return group != NULL && group->identity == group &&
         group->controller != NULL &&
         group->controller->identity == group->controller &&
         group->count >= 1u && group->count <= BCM2711_CPRMAN_GROUP_MAX;
}

static void clock_group_prepare_view(
  struct bcm2711_cprman_clock_group_entry_s *entry,
  struct bcm2711_cprman_s *controller)
{
  struct bcm2711_cprman_s view = { 0 };

  view.base = controller->base;
  view.size = controller->size;
  view.oscillator_hz = controller->oscillator_hz;
  view.gate_ops = controller->gate_ops;
  view.identity = &entry->lease;
  entry->lease = view;
  entry->actual_hz = 0;
}

static int clock_group_release(
  struct bcm2711_cprman_clock_group_s *group)
{
  int ret = 0;

  for (unsigned int index = group->count; index > 0; index--)
    {
      struct bcm2711_cprman_clock_group_entry_s *entry =
        &group->entries[index - 1u];

      if (entry->lease.leased)
        {
          ret = bcm2711_cprman_release_clock(&entry->lease);
          if (ret < 0)
            {
              group->fault = true;
              return ret;
            }
        }
      memset(&entry->lease, 0, sizeof(entry->lease));
      entry->actual_hz = 0;
    }

  group->controller->reservation = NULL;
  group->fault = false;
  return 0;
}

int bcm2711_cprman_initialize_clock_group(
  struct bcm2711_cprman_clock_group_s *group,
  struct bcm2711_cprman_s *cprman,
  const struct bcm2711_cprman_clock_group_config_s *config,
  unsigned int count)
{
  struct bcm2711_cprman_clock_group_s local;

  if (group == NULL || cprman == NULL || cprman->identity != cprman ||
      cprman->fault || cprman->leased || cprman->reservation != NULL ||
      config == NULL || count == 0u || count > BCM2711_CPRMAN_GROUP_MAX)
    {
      return -EINVAL;
    }
  if (group->identity != NULL)
    {
      return -EBUSY;
    }
  memset(&local, 0, sizeof(local));
  for (unsigned int index = 0; index < count; index++)
    {
      const struct cprman_clock_desc_s *desc;

      if (config[index].clock_id == BCM2711_CPRMAN_CLOCK_VPU ||
          config[index].clock_id == BCM2711_CPRMAN_CLOCK_PCM ||
          config[index].maximum_hz == 0)
        {
          return -EINVAL;
        }
      desc = cprman_desc(config[index].clock_id);
      if (desc == NULL)
        {
          return -ENODEV;
        }
      if (desc->ctl_offset + sizeof(uint32_t) > cprman->size ||
          desc->div_offset + sizeof(uint32_t) > cprman->size)
        {
          return -EINVAL;
        }
      for (unsigned int prior = 0; prior < index; prior++)
        {
          if (local.entries[prior].clock_id == config[index].clock_id)
            {
              return -EINVAL;
            }
        }
      local.entries[index].clock_id = config[index].clock_id;
      local.entries[index].maximum_hz = config[index].maximum_hz;
    }
  local.controller = cprman;
  local.count = count;
  local.identity = group;
  *group = local;
  return 0;
}

int bcm2711_cprman_acquire_clock_group(
  struct bcm2711_cprman_clock_group_s *group,
  uint32_t actual_hz[BCM2711_CPRMAN_GROUP_MAX])
{
  int failure;
  int ret;

  if (!clock_group_valid(group) || actual_hz == NULL)
    {
      return -EINVAL;
    }
  if (group->controller->fault || group->controller->leased)
    {
      return -EBUSY;
    }
  if (group->controller->reservation != NULL)
    {
      return group->controller->reservation == group && group->fault ?
             -EUCLEAN : -EBUSY;
    }

  group->controller->reservation = group;
  for (unsigned int index = 0; index < group->count; index++)
    {
      struct bcm2711_cprman_clock_group_entry_s *entry =
        &group->entries[index];

      clock_group_prepare_view(entry, group->controller);
      failure = cprman_acquire_fixed_clock_view(
        &entry->lease, entry->clock_id, entry->maximum_hz,
        &entry->actual_hz);
      if (failure < 0)
        {
          ret = clock_group_release(group);
          return ret < 0 ? ret : failure;
        }
    }

  for (unsigned int index = 0; index < group->count; index++)
    {
      actual_hz[index] = group->entries[index].actual_hz;
    }
  return 0;
}

int bcm2711_cprman_release_clock_group(
  struct bcm2711_cprman_clock_group_s *group)
{
  if (!clock_group_valid(group) || group->controller->reservation != group)
    {
      return -EINVAL;
    }
  return clock_group_release(group);
}

static bool dsi_clock_valid(const struct bcm2711_cprman_dsi_clock_s *clock)
{
  return clock != NULL && clock->identity == clock && clock->ready &&
         clock->controller != NULL &&
         clock->controller->identity == clock->controller &&
         clock->index < 2u;
}

static uint32_t dsi_clock_channel_offset(unsigned int index)
{
  return index == 0u ? A2W_PLLD_DSI0 : A2W_PLLD_DSI1;
}

static uint32_t dsi_clock_load_bit(unsigned int index)
{
  return index == 0u ? CM_PLLD_LOAD_DSI0 : CM_PLLD_LOAD_DSI1;
}

static int dsi_clock_parent_rate(struct bcm2711_cprman_s *controller,
                                 uint32_t *rate)
{
  uint32_t control;
  uint32_t value;
  uint64_t measured;
  int ret = gate_read(controller, A2W_PLLD_CTRL, &control);

  if (ret == 0)
    {
      ret = gate_read(controller, A2W_PLLD_FRAC, &value);
    }
  if (ret < 0)
    {
      return ret;
    }
  if ((control & A2W_PLL_CTRL_PRST_DISABLE) == 0u)
    {
      return -ENODATA;
    }
  measured = cprman_pll_rate(controller, A2W_PLLD_CTRL, A2W_PLLD_FRAC);
  if (measured == 0u || measured > UINT32_MAX)
    {
      return measured == 0u ? -ENODATA : -ERANGE;
    }
  *rate = (uint32_t)measured;
  return 0;
}

static int dsi_clock_restore_phy(
  struct bcm2711_cprman_dsi_clock_s *clock)
{
  struct bcm2711_cprman_s *controller = clock->controller;
  uint32_t offset = dsi_clock_channel_offset(clock->index);
  uint32_t load = dsi_clock_load_bit(clock->index);
  uint32_t parent;
  uint32_t value;
  int ret = dsi_clock_parent_rate(controller, &parent);

  if (ret < 0 || parent != clock->parent_hz)
    {
      clock->fault = true;
      return ret < 0 ? ret : -EUCLEAN;
    }

  ret = gate_read(controller, offset, &value);
  if (ret == 0)
    {
      ret = gate_write(controller, offset, value | A2W_PLL_CHANNEL_DISABLE,
                       0u);
    }
  if (ret == 0)
    {
      ret = gate_read(controller, offset, &value);
    }
  if (ret == 0 && (value & A2W_PLL_CHANNEL_DISABLE) == 0u)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = gate_write(controller, offset, clock->saved_channel, 0u);
    }
  if (ret == 0)
    {
      ret = gate_read(controller, offset, &value);
    }
  if (ret == 0 && value != clock->saved_channel)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = gate_write(controller, CM_PLLD, clock->saved_cm | load, 0u);
    }
  if (ret == 0)
    {
      ret = gate_write(controller, CM_PLLD, clock->saved_cm, 0u);
    }
  if (ret == 0)
    {
      ret = gate_read(controller, CM_PLLD, &value);
    }
  if (ret == 0 && value != clock->saved_cm)
    {
      ret = -EUCLEAN;
    }
  if (ret < 0)
    {
      clock->fault = true;
      return ret;
    }

  controller->reservation = NULL;
  clock->leased = false;
  clock->fault = false;
  clock->actual_hz = 0;
  return 0;
}

static void dsi_cm_offsets(unsigned int index, bool escape,
                           uint32_t *control, uint32_t *divider)
{
  if (index == 0u)
    {
      *control = escape ? CM_DSI0ECTL : CM_DSI0PCTL;
      *divider = escape ? CM_DSI0EDIV : CM_DSI0PDIV;
    }
  else
    {
      *control = escape ? CM_DSI1ECTL : CM_DSI1PCTL;
      *divider = escape ? CM_DSI1EDIV : CM_DSI1PDIV;
    }
}

static int dsi_cm_restore_one(struct bcm2711_cprman_dsi_clock_s *clock,
                              bool escape, bool verify_drift)
{
  struct bcm2711_cprman_s *controller = clock->controller;
  uint32_t ctl_offset;
  uint32_t div_offset;
  uint32_t original_ctl = escape ? clock->saved_escape_ctl :
                                   clock->saved_pixel_ctl;
  uint32_t original_div = escape ? clock->saved_escape_div :
                                   clock->saved_pixel_div;
  uint32_t programmed_ctl = escape ? clock->programmed_escape_ctl :
                                     clock->programmed_pixel_ctl;
  uint32_t programmed_div = escape ? clock->programmed_escape_div :
                                     clock->programmed_pixel_div;
  struct cprman_clock_desc_s desc;
  uint32_t ctl;
  uint32_t div;
  int ret;

  dsi_cm_offsets(clock->index, escape, &ctl_offset, &div_offset);
  desc = (struct cprman_clock_desc_s)
    {ctl_offset, div_offset, escape ? 4u : 0u, escape ? 8u : 0u,
     CLOCK_PARENT_PER};
  if (verify_drift)
    {
      ret = gate_read(controller, ctl_offset, &ctl);
      if (ret == 0)
        {
          ret = gate_read(controller, div_offset, &div);
        }
      if (ret == 0 &&
          (((ctl ^ programmed_ctl) & ~CM_STATUS) != 0u ||
           div != programmed_div))
        {
          ret = -EUCLEAN;
        }
      if (ret < 0)
        {
          clock->fault = true;
          return ret;
        }
    }
  ret = gate_write(controller, ctl_offset, original_ctl, CM_STATUS);
  if (ret == 0)
    {
      ret = gate_wait(controller, &desc, original_ctl, false);
    }
  if (ret == 0)
    {
      ret = gate_write(controller, div_offset, original_div, 0u);
    }
  if (ret == 0)
    {
      ret = gate_verify_pair(controller, &desc, original_ctl, original_div);
    }
  if (ret < 0)
    {
      clock->fault = true;
    }
  return ret;
}

static int dsi_cm_restore(struct bcm2711_cprman_dsi_clock_s *clock,
                          bool verify_drift)
{
  int ret = 0;

  if (clock->pixel_programmed)
    {
      ret = dsi_cm_restore_one(clock, false, verify_drift);
      if (ret < 0)
        {
          return ret;
        }
      clock->pixel_programmed = false;
    }
  if (clock->escape_programmed)
    {
      ret = dsi_cm_restore_one(clock, true, verify_drift);
      if (ret < 0)
        {
          return ret;
        }
      clock->escape_programmed = false;
    }
  clock->cm_leased = false;
  clock->escape_hz = 0;
  clock->pixel_hz = 0;
  return 0;
}

static int dsi_cm_enable(struct bcm2711_cprman_dsi_clock_s *clock,
                         bool escape, uint32_t target, uint32_t divider)
{
  struct bcm2711_cprman_s *controller = clock->controller;
  uint32_t ctl_offset;
  uint32_t div_offset;
  struct cprman_clock_desc_s desc;
  int ret;

  dsi_cm_offsets(clock->index, escape, &ctl_offset, &div_offset);
  desc = (struct cprman_clock_desc_s)
    {ctl_offset, div_offset, escape ? 4u : 0u, escape ? 8u : 0u,
     CLOCK_PARENT_PER};
  ret = gate_write(controller, ctl_offset, target, CM_STATUS);
  if (ret == 0)
    {
      ret = gate_wait(controller, &desc, target, false);
    }
  if (ret == 0)
    {
      ret = gate_verify_pair(controller, &desc, target,
                             escape ? clock->saved_escape_div :
                                      clock->saved_pixel_div);
    }
  if (ret == 0)
    {
      ret = gate_write(controller, div_offset, divider, 0u);
    }
  if (ret == 0)
    {
      ret = gate_verify_pair(controller, &desc, target, divider);
    }
  if (ret == 0)
    {
      ret = gate_write(controller, ctl_offset, target | CM_ENABLE,
                       CM_STATUS);
    }
  if (ret == 0)
    {
      ret = gate_wait(controller, &desc, target | CM_ENABLE, true);
    }
  if (ret == 0)
    {
      ret = gate_verify_pair(controller, &desc, target | CM_ENABLE,
                             divider);
    }
  return ret;
}

static uint32_t dsi_cm_target(uint32_t ctl, unsigned int source,
                              bool fractional)
{
  uint32_t target = (ctl & ~(CM_SRC_MASK | CM_ENABLE | CM_GATE |
                            CM_FRAC | CM_MASH)) | source | CM_GATE;

  return fractional ? target | CM_FRAC : target;
}

int bcm2711_cprman_initialize_dsi_clock(
  struct bcm2711_cprman_dsi_clock_s *clock,
  struct bcm2711_cprman_s *controller, unsigned int index)
{
  if (clock == NULL || controller == NULL ||
      controller->identity != controller || controller->fault ||
      controller->leased || controller->reservation != NULL || index >= 2u)
    {
      return -EINVAL;
    }
  if (clock->identity != NULL)
    {
      return -EBUSY;
    }
  memset(clock, 0, sizeof(*clock));
  clock->controller = controller;
  clock->index = index;
  clock->identity = clock;
  clock->ready = true;
  return 0;
}

int bcm2711_cprman_acquire_dsi_clock(
  struct bcm2711_cprman_dsi_clock_s *clock,
  uint32_t minimum_hz, uint32_t maximum_hz, uint32_t *actual_hz)
{
  struct bcm2711_cprman_s *controller;
  uint32_t offset;
  uint32_t load;
  uint32_t channel;
  uint32_t cm;
  uint32_t parent;
  uint32_t divider;
  uint32_t actual;
  uint32_t written;
  int failure;
  int ret;

  if (!dsi_clock_valid(clock) || actual_hz == NULL ||
      minimum_hz == 0u || minimum_hz > maximum_hz)
    {
      return -EINVAL;
    }
  controller = clock->controller;
  if (clock->leased || clock->fault)
    {
      return clock->fault ? -EUCLEAN : -EBUSY;
    }
  if (controller->fault || controller->leased ||
      controller->reservation != NULL)
    {
      return controller->fault ? -EIO : -EBUSY;
    }

  offset = dsi_clock_channel_offset(clock->index);
  load = dsi_clock_load_bit(clock->index);
  ret = gate_read(controller, offset, &channel);
  if (ret == 0)
    {
      ret = gate_read(controller, CM_PLLD, &cm);
    }
  if (ret == 0)
    {
      ret = dsi_clock_parent_rate(controller, &parent);
    }
  if (ret < 0)
    {
      return ret;
    }
  if ((channel & A2W_PLL_CHANNEL_DISABLE) == 0u)
    {
      return -EBUSY;
    }
  divider = (uint32_t)(((uint64_t)parent + maximum_hz - 1u) /
                       maximum_hz);
  if (divider == 0u)
    {
      divider = 1u;
    }
  if (divider > 256u)
    {
      divider = 256u;
    }
  actual = parent / divider;
  if (actual < minimum_hz || actual > maximum_hz)
    {
      return -ERANGE;
    }

  clock->saved_channel = channel;
  clock->saved_cm = cm;
  clock->parent_hz = parent;
  controller->reservation = clock;
  clock->leased = true;
  clock->fault = true;
  written = (channel & ~A2W_PLL_CHANNEL_DIV_MASK) |
            (divider == 256u ? 0u : divider);
  ret = gate_write(controller, offset, written, 0u);
  if (ret == 0)
    {
      ret = gate_read(controller, offset, &channel);
    }
  if (ret == 0 && channel != written)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = gate_write(controller, CM_PLLD, cm | load, 0u);
    }
  if (ret == 0)
    {
      ret = gate_write(controller, CM_PLLD, cm, 0u);
    }
  if (ret == 0)
    {
      ret = gate_read(controller, CM_PLLD, &channel);
    }
  if (ret == 0 && channel != cm)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = gate_write(controller, offset,
                       written & ~A2W_PLL_CHANNEL_DISABLE, 0u);
    }
  if (ret == 0)
    {
      ret = gate_read(controller, offset, &channel);
    }
  if (ret == 0 && channel != (written & ~A2W_PLL_CHANNEL_DISABLE))
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      uint32_t observed;

      ret = dsi_clock_parent_rate(controller, &observed);
      if (ret == 0 && observed != parent)
        {
          ret = -EAGAIN;
        }
    }
  if (ret < 0)
    {
      failure = ret;
      ret = dsi_clock_restore_phy(clock);
      return ret < 0 ? ret : failure;
    }
  clock->fault = false;
  clock->actual_hz = actual;
  *actual_hz = actual;
  return 0;
}

int bcm2711_cprman_acquire_dsi_clocks(
  struct bcm2711_cprman_dsi_clock_s *clock,
  uint32_t phy_minimum_hz, uint32_t phy_maximum_hz,
  uint32_t escape_minimum_hz, uint32_t escape_maximum_hz,
  uint32_t *phy_actual_hz, uint32_t *escape_actual_hz,
  uint32_t *pixel_actual_hz)
{
  struct bcm2711_cprman_s *controller;
  struct cprman_clock_desc_s escape_desc;
  uint32_t escape_ctl_offset;
  uint32_t escape_div_offset;
  uint32_t pixel_ctl_offset;
  uint32_t pixel_div_offset;
  uint32_t escape_ctl;
  uint32_t escape_div;
  uint32_t pixel_ctl;
  uint32_t pixel_div;
  uint32_t plld_ctl;
  uint32_t plld_per_channel;
  uint32_t parent_per;
  uint32_t parent_escape;
  uint32_t escape_divider;
  uint32_t escape_hz;
  uint32_t pixel_hz;
  uint32_t target_escape;
  uint32_t target_pixel;
  uint32_t div;
  uint32_t phy_hz;
  int failure;
  int ret;

  if (!dsi_clock_valid(clock) || phy_actual_hz == NULL ||
      escape_actual_hz == NULL || pixel_actual_hz == NULL ||
      escape_minimum_hz == 0u || escape_minimum_hz > escape_maximum_hz ||
      clock->leased || clock->cm_leased || clock->fault)
    {
      return -EINVAL;
    }
  controller = clock->controller;
  ret = bcm2711_cprman_acquire_dsi_clock(
    clock, phy_minimum_hz, phy_maximum_hz, &phy_hz);
  if (ret < 0)
    {
      return ret;
    }

  dsi_cm_offsets(clock->index, true,
                 &escape_ctl_offset, &escape_div_offset);
  dsi_cm_offsets(clock->index, false,
                 &pixel_ctl_offset, &pixel_div_offset);
  ret = gate_read(controller, escape_ctl_offset, &escape_ctl);
  if (ret == 0)
    {
      ret = gate_read(controller, escape_div_offset, &escape_div);
    }
  if (ret == 0)
    {
      ret = gate_read(controller, pixel_ctl_offset, &pixel_ctl);
    }
  if (ret == 0)
    {
      ret = gate_read(controller, pixel_div_offset, &pixel_div);
    }
  if (ret == 0)
    {
      ret = gate_read(controller, A2W_PLLD_CTRL, &plld_ctl);
    }
  if (ret == 0)
    {
      ret = gate_read(controller, A2W_PLLD_PER, &plld_per_channel);
    }
  if (ret == 0 &&
      ((plld_ctl & A2W_PLL_CTRL_PRST_DISABLE) == 0u ||
       (plld_per_channel & A2W_PLL_CHANNEL_DISABLE) != 0u ||
       (escape_ctl & (CM_ENABLE | CM_BUSY | CM_KILL)) != 0u ||
       (pixel_ctl & (CM_ENABLE | CM_BUSY | CM_KILL)) != 0u))
    {
      ret = -EBUSY;
    }
  if (ret == 0)
    {
      parent_per = cprman_parent_rate(controller, CLOCK_PARENT_PER, 6u);
      if (parent_per == 0u)
        {
          ret = -ENODATA;
        }
    }
  if (ret == 0)
    {
      uint64_t scaled = ((uint64_t)parent_per << 8) +
                        escape_maximum_hz - 1u;

      escape_divider = (uint32_t)(scaled / escape_maximum_hz);
      if (escape_divider < (1u << 8))
        {
          escape_divider = 1u << 8;
        }
      if (escape_divider > 0xfffu)
        {
          ret = -ERANGE;
        }
      escape_hz = (uint32_t)(((uint64_t)parent_per << 8) /
                             escape_divider);
      if (ret == 0 &&
          (escape_hz < escape_minimum_hz ||
           escape_hz > escape_maximum_hz))
        {
          ret = -ERANGE;
        }
    }
  pixel_hz = phy_hz / 8u;
  if (ret == 0 && pixel_hz == 0u)
    {
      ret = -ERANGE;
    }
  if (ret < 0)
    {
      failure = ret;
      ret = dsi_clock_restore_phy(clock);
      return ret < 0 ? ret : failure;
    }

  escape_desc = (struct cprman_clock_desc_s)
    {escape_ctl_offset, escape_div_offset, 4u, 8u, CLOCK_PARENT_PER};
  target_escape = dsi_cm_target(escape_ctl, 6u,
                     (escape_divider & 0xffu) != 0u);
  div = (escape_div & ~gate_div_mask(&escape_desc)) |
        (escape_divider << (12u - 8u));
  target_pixel = dsi_cm_target(pixel_ctl, 8u, false);

  clock->saved_escape_ctl = escape_ctl;
  clock->saved_escape_div = escape_div;
  clock->programmed_escape_ctl = target_escape | CM_ENABLE;
  clock->programmed_escape_div = div;
  clock->saved_pixel_ctl = pixel_ctl;
  clock->saved_pixel_div = pixel_div;
  clock->programmed_pixel_ctl = target_pixel | CM_ENABLE;
  clock->programmed_pixel_div = pixel_div;
  clock->cm_leased = true;
  clock->fault = true;
  clock->escape_programmed = true;
  ret = dsi_cm_enable(clock, true, target_escape, div);
  if (ret == 0)
    {
      clock->pixel_programmed = true;
      ret = dsi_cm_enable(clock, false, target_pixel, pixel_div);
    }
  if (ret == 0)
    {
      parent_escape = cprman_parent_rate(controller, CLOCK_PARENT_PER, 6u);
      if (parent_escape != parent_per ||
          dsi_clock_parent_rate(controller, &div) < 0 ||
          div != clock->parent_hz)
        {
          ret = -EAGAIN;
        }
    }
  if (ret < 0)
    {
      failure = ret;
      ret = dsi_cm_restore(clock, false);
      if (ret == 0)
        {
          ret = dsi_clock_restore_phy(clock);
        }
      return ret < 0 ? ret : failure;
    }

  clock->fault = false;
  clock->escape_hz = escape_hz;
  clock->pixel_hz = pixel_hz;
  *phy_actual_hz = phy_hz;
  *escape_actual_hz = escape_hz;
  *pixel_actual_hz = pixel_hz;
  return 0;
}

int bcm2711_cprman_release_dsi_clock(
  struct bcm2711_cprman_dsi_clock_s *clock)
{
  if (!dsi_clock_valid(clock) || !clock->leased ||
      clock->controller->reservation != clock)
    {
      return -EINVAL;
    }
  if (clock->cm_leased)
    {
      int ret = dsi_cm_restore(clock, true);
      if (ret < 0)
        {
          return ret;
        }
    }
  return dsi_clock_restore_phy(clock);
}

#define PCM_CTL_OFFSET 0x098u
#define PCM_DIV_OFFSET 0x09cu
#define PCM_MIN_DIVIDER (2u << 12)
#define PCM_MAX_DIVIDER 0x00fff000u

static bool pcm_clock_valid(const struct bcm2711_pcm_clock_s *clock)
{
  return clock != NULL && clock->identity == clock && clock->ready;
}

static int pcm_parent_check(struct bcm2711_pcm_clock_s *clock)
{
  void *context = clock->ops.parent_context == NULL ?
                  clock->ops.context : clock->ops.parent_context;
  return clock->ops.parent_hz == NULL ||
         clock->ops.parent_hz(context) == clock->parent_hz ?
         0 : -EAGAIN;
}

static int pcm_read(struct bcm2711_pcm_clock_s *clock, unsigned int offset,
                    uint32_t *value)
{
  int ret = clock->ops.read(clock->ops.context, offset, value);
  if (ret == 0)
    {
      *value &= CM_VALUE;
    }
  return ret;
}

static int pcm_write(struct bcm2711_pcm_clock_s *clock, unsigned int offset,
                     uint32_t value, uint32_t ignore)
{
  uint32_t actual;
  int ret = clock->ops.write(clock->ops.context, offset,
                             CM_PASSWORD | (value & CM_VALUE & ~ignore));
  clock->ops.barrier(clock->ops.context);
  if (ret == 0)
    {
      ret = pcm_read(clock, offset, &actual);
      if (ret == 0 && ((actual ^ value) & ~ignore) != 0)
        {
          ret = -EIO;
        }
    }
  return ret;
}

static int pcm_wait(struct bcm2711_pcm_clock_s *clock, uint32_t expected,
                    bool running)
{
  for (unsigned int i = 0; i < CM_POLL_LIMIT; i++)
    {
      uint32_t ctl;
      int ret = pcm_read(clock, PCM_CTL_OFFSET, &ctl);
      if (ret < 0)
        {
          return ret;
        }
      if (((ctl ^ expected) & ~CM_STATUS) != 0)
        {
          return -EIO;
        }
      if (((ctl & CM_BUSY) != 0) == running)
        {
          return 0;
        }
      clock->ops.relax(clock->ops.context);
    }
  return -ETIMEDOUT;
}

static int pcm_verify_pair(struct bcm2711_pcm_clock_s *clock,
                           uint32_t expected_ctl, uint32_t expected_div)
{
  uint32_t ctl;
  uint32_t div;
  int ret = pcm_read(clock, PCM_CTL_OFFSET, &ctl);
  if (ret == 0)
    {
      ret = pcm_read(clock, PCM_DIV_OFFSET, &div);
    }
  if (ret == 0 &&
      (((ctl ^ expected_ctl) & ~CM_STATUS) != 0 || div != expected_div))
    {
      ret = -EUCLEAN;
    }
  return ret;
}

int bcm2711_pcm_clock_divider(uint32_t parent_hz, uint32_t requested_hz,
                              uint32_t *divider, uint32_t *actual_hz)
{
  if (parent_hz == 0 || requested_hz == 0 || divider == NULL ||
      actual_hz == NULL)
    {
      return -EINVAL;
    }
  uint64_t numerator = (uint64_t)parent_hz << 12;
  if (numerator % requested_hz != 0)
    {
      return -ERANGE;
    }
  uint64_t value = numerator / requested_hz;
  if (value < PCM_MIN_DIVIDER || value > PCM_MAX_DIVIDER)
    {
      return -ERANGE;
    }
  uint32_t observed = (uint32_t)(numerator / value);
  if (observed != requested_hz)
    {
      return -ERANGE;
    }
  *divider = (uint32_t)value;
  *actual_hz = observed;
  return 0;
}

int bcm2711_pcm_clock_initialize(struct bcm2711_pcm_clock_s *clock,
                                 const struct bcm2711_pcm_clock_ops_s *ops,
                                 uint32_t parent_hz, unsigned int source)
{
  if (clock == NULL || ops == NULL || ops->read == NULL ||
      ops->write == NULL || ops->barrier == NULL || ops->relax == NULL ||
      parent_hz == 0 || (source != 1u && source != 6u))
    {
      return -EINVAL;
    }
  if (clock->identity != NULL)
    {
      return -EBUSY;
    }
  struct bcm2711_pcm_clock_s result;
  memset(&result, 0, sizeof(result));
  result.ops = *ops;
  result.parent_hz = parent_hz;
  result.source = source;
  int ret = pcm_parent_check(&result);
  if (ret == 0)
    ret = pcm_read(&result, PCM_CTL_OFFSET, &result.original_ctl);
  if (ret == 0)
    {
      ret = pcm_read(&result, PCM_DIV_OFFSET, &result.original_div);
    }
  if (ret == 0 &&
      ((result.original_ctl & CM_ENABLE) != 0 ||
       (result.original_ctl & (CM_BUSY | CM_KILL)) != 0 ||
       result.original_div == 0))
    {
      ret = -EBUSY;
    }
  if (ret == 0)
    ret = pcm_parent_check(&result);
  if (ret < 0)
    {
      return ret;
    }
  result.identity = clock;
  result.ready = true;
  result.current_ctl = result.original_ctl;
  result.current_div = result.original_div;
  *clock = result;
  return 0;
}

static int pcm_restore_original(struct bcm2711_pcm_clock_s *clock)
{
  uint32_t ctl;
  uint32_t div;
  int ret = pcm_read(clock, PCM_CTL_OFFSET, &ctl);
  if (ret == 0)
    {
      ret = pcm_read(clock, PCM_DIV_OFFSET, &div);
    }
  (void)div;
  if (ret == 0 && (ctl & CM_KILL) != 0)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0 && (ctl & CM_ENABLE) != 0)
    {
      ctl &= ~CM_ENABLE;
      ret = pcm_write(clock, PCM_CTL_OFFSET, ctl, CM_STATUS);
    }
  if (ret == 0 && (ctl & CM_BUSY) != 0)
    {
      ret = pcm_wait(clock, ctl, false);
    }
  if (ret == 0)
    {
      ret = pcm_read(clock, PCM_CTL_OFFSET, &ctl);
    }
  if (ret == 0)
    {
      ret = pcm_write(clock, PCM_DIV_OFFSET, clock->original_div, 0);
    }
  if (ret == 0)
    {
      ret = pcm_verify_pair(clock, ctl, clock->original_div);
    }
  if (ret == 0)
    {
      ret = pcm_write(clock, PCM_CTL_OFFSET, clock->original_ctl, CM_STATUS);
    }
  if (ret == 0)
    {
      ret = pcm_wait(clock, clock->original_ctl, false);
    }
  if (ret == 0)
    {
      ret = pcm_verify_pair(clock, clock->original_ctl,
                            clock->original_div);
    }
  if (ret == 0)
    {
      clock->current_ctl = clock->original_ctl;
      clock->current_div = clock->original_div;
      clock->requested_hz = 0;
      clock->active = false;
      clock->fault = false;
    }
  return ret;
}

static int pcm_fail(struct bcm2711_pcm_clock_s *clock, int error)
{
  int ret = pcm_restore_original(clock);
  if (ret < 0)
    {
      clock->fault = true;
      return -EUCLEAN;
    }
  return error;
}

int bcm2711_pcm_clock_set_rate(struct bcm2711_pcm_clock_s *clock,
                               uint32_t requested_hz, uint32_t *actual_hz)
{
  if (!pcm_clock_valid(clock))
    {
      return -ENODEV;
    }
  if (actual_hz == NULL)
    {
      return -EINVAL;
    }
  if (clock->fault)
    {
      return -EUCLEAN;
    }
  if (clock->active)
    {
      return -EBUSY;
    }
  int ret = pcm_parent_check(clock);
  if (ret < 0)
    {
      clock->fault = true;
      return ret;
    }
  uint32_t divider;
  uint32_t actual;
  ret = bcm2711_pcm_clock_divider(clock->parent_hz, requested_hz,
                                  &divider, &actual);
  if (ret < 0)
    {
      return ret;
    }
  uint32_t ctl;
  uint32_t div;
  ret = pcm_read(clock, PCM_CTL_OFFSET, &ctl);
  if (ret == 0)
    {
      ret = pcm_read(clock, PCM_DIV_OFFSET, &div);
    }
  if (ret == 0 &&
      (((ctl ^ clock->current_ctl) & ~CM_STATUS) != 0 ||
       div != clock->current_div || (ctl & CM_BUSY) != 0))
    {
      clock->fault = true;
      return -EUCLEAN;
    }
  if (ret == 0)
    ret = pcm_parent_check(clock);
  if (ret < 0)
    {
      clock->fault = true;
      return ret;
    }

  uint32_t target =
    (ctl & ~(CM_SRC_MASK | CM_ENABLE | CM_GATE | CM_MASH)) |
    clock->source | CM_GATE;
  if ((divider & 0xfffu) != 0)
    {
      target |= CM_FRAC;
    }
  clock->fault = true;
  ret = pcm_write(clock, PCM_CTL_OFFSET, target, CM_STATUS);
  if (ret == 0)
    {
      ret = pcm_wait(clock, target, false);
    }
  if (ret == 0)
    {
      ret = pcm_verify_pair(clock, target, div);
    }
  if (ret == 0)
    {
      ret = pcm_write(clock, PCM_DIV_OFFSET, divider, 0);
    }
  if (ret == 0)
    {
      ret = pcm_verify_pair(clock, target, divider);
    }
  if (ret == 0)
    {
      ret = pcm_write(clock, PCM_CTL_OFFSET, target | CM_ENABLE, CM_STATUS);
    }
  if (ret == 0)
    {
      ret = pcm_wait(clock, target | CM_ENABLE, true);
    }
  if (ret == 0)
    {
      ret = pcm_verify_pair(clock, target | CM_ENABLE, divider);
    }
  if (ret == 0 && (uint32_t)(((uint64_t)clock->parent_hz << 12) /
                             divider) != requested_hz)
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    ret = pcm_parent_check(clock);
  if (ret < 0)
    {
      return pcm_fail(clock, ret);
    }
  clock->current_ctl = target | CM_ENABLE;
  clock->current_div = divider;
  clock->requested_hz = requested_hz;
  clock->active = true;
  clock->fault = false;
  *actual_hz = actual;
  return 0;
}

int bcm2711_pcm_clock_stop(struct bcm2711_pcm_clock_s *clock)
{
  if (!pcm_clock_valid(clock))
    {
      return -ENODEV;
    }
  if (clock->fault)
    {
      return -EUCLEAN;
    }
  int ret = pcm_parent_check(clock);
  if (ret < 0)
    {
      clock->fault = true;
      return ret;
    }
  if (!clock->active)
    {
      return 0;
    }
  uint32_t ctl;
  uint32_t div;
  ret = pcm_read(clock, PCM_CTL_OFFSET, &ctl);
  if (ret == 0)
    {
      ret = pcm_read(clock, PCM_DIV_OFFSET, &div);
    }
  if (ret == 0 &&
      (((ctl ^ clock->current_ctl) & ~CM_STATUS) != 0 ||
       div != clock->current_div || (ctl & CM_BUSY) == 0))
    {
      clock->fault = true;
      return -EUCLEAN;
    }
  if (ret < 0)
    {
      clock->fault = true;
      return ret;
    }
  uint32_t target = ctl & ~CM_ENABLE;
  clock->fault = true;
  ret = pcm_write(clock, PCM_CTL_OFFSET, target, CM_STATUS);
  if (ret == 0)
    {
      ret = pcm_wait(clock, target, false);
    }
  if (ret == 0)
    {
      ret = pcm_verify_pair(clock, target, div);
    }
  if (ret == 0)
    ret = pcm_parent_check(clock);
  if (ret < 0)
    {
      return pcm_fail(clock, ret);
    }
  clock->current_ctl = target;
  clock->active = false;
  clock->fault = false;
  return 0;
}

int bcm2711_pcm_clock_restore(struct bcm2711_pcm_clock_s *clock)
{
  if (!pcm_clock_valid(clock))
    {
      return -ENODEV;
    }
  if (clock->fault)
    {
      return -EUCLEAN;
    }
  if (clock->active)
    {
      int stopped = bcm2711_pcm_clock_stop(clock);
      if (stopped < 0)
        {
          return stopped;
        }
    }
  int ret = pcm_verify_pair(clock, clock->current_ctl,
                            clock->current_div);
  if (ret == 0)
    ret = pcm_parent_check(clock);
  if (ret < 0)
    {
      clock->fault = true;
      return -EUCLEAN;
    }
  clock->fault = true;
  ret = pcm_restore_original(clock);
  if (ret < 0)
    {
      clock->fault = true;
      return -EUCLEAN;
    }
  ret = pcm_parent_check(clock);
  if (ret < 0)
    {
      clock->fault = true;
      return ret;
    }
  return 0;
}

int bcm2711_pcm_clock_recover(struct bcm2711_pcm_clock_s *clock)
{
  if (!pcm_clock_valid(clock))
    {
      return -ENODEV;
    }
  if (!clock->fault)
    {
      return 0;
    }
  int ret = pcm_restore_original(clock);
  if (ret < 0)
    {
      clock->fault = true;
      return -EUCLEAN;
    }
  return 0;
}

int bcm2711_pcm_clock_uninitialize(struct bcm2711_pcm_clock_s *clock)
{
  if (!pcm_clock_valid(clock))
    {
      return -ENODEV;
    }
  if (clock->fault || clock->active)
    {
      return clock->fault ? -EUCLEAN : -EBUSY;
    }
  int ret = pcm_verify_pair(clock, clock->original_ctl,
                            clock->original_div);
  if (ret < 0)
    {
      return -EUCLEAN;
    }
  memset(clock, 0, sizeof(*clock));
  return 0;
}
