/****************************************************************************
 * drivers/media/bcm2835_unicam.c
 * SPDX-License-Identifier: Apache-2.0
 *
 * Register offsets and field positions were independently derived from the
 * public Broadcom Unicam register definitions and cross-checked against the
 * Linux rpi-5.15.y bcm2835-unicam hardware header (GPL-2.0). This file is an
 * independent Apache-2.0 implementation and contains no copied GPL code.
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2835_unicam.h"

#define UNICAM_CTRL             0x000u
#define UNICAM_STA              0x004u
#define UNICAM_ANA              0x008u
#define UNICAM_PRI              0x00cu
#define UNICAM_CLK              0x010u
#define UNICAM_CLT              0x014u
#define UNICAM_DAT0             0x018u
#define UNICAM_DAT1             0x01cu
#define UNICAM_DAT2             0x020u
#define UNICAM_DAT3             0x024u
#define UNICAM_DLT              0x028u
#define UNICAM_CMP0             0x02cu
#define UNICAM_IPIPE            0x10cu
#define UNICAM_IDI0             0x108u
#define UNICAM_IBSA0            0x110u
#define UNICAM_IBEA0            0x114u
#define UNICAM_IBLS             0x118u
#define UNICAM_IBWP             0x11cu
#define UNICAM_IHWIN            0x120u
#define UNICAM_IVWIN            0x128u
#define UNICAM_ICTL             0x100u
#define UNICAM_ISTA             0x104u
#define UNICAM_MISC             0x400u

#define UNICAM_CPE              (1u << 0)
#define UNICAM_MEM              (1u << 1)
#define UNICAM_CPR              (1u << 2)
#define UNICAM_SOE              (1u << 4)
#define UNICAM_PFT_CONFIG       (0xfu << 8)
#define UNICAM_OET_CONFIG       (128u << 12)

#define UNICAM_ANA_AR           (1u << 2)
#define UNICAM_ANA_DDL          (1u << 3)
#define UNICAM_ANA_BIAS         (0x77u << 4)

#define UNICAM_PRI_READY        ((1u << 0) | (2u << 1) | (8u << 4) | \
                                 (0xeu << 8))
#define UNICAM_CMP0_PATTERN     (0x80000000u | (1u << 9) | \
                                 (1u << 8) | 1u)

#define UNICAM_CLE              (1u << 0)
#define UNICAM_CLLPE            (1u << 2)
#define UNICAM_CLHSE            (1u << 3)
#define UNICAM_CLTRE            (1u << 4)
#define UNICAM_DLE              (1u << 0)
#define UNICAM_DLLPE            (1u << 2)
#define UNICAM_DLHSE            (1u << 3)
#define UNICAM_DLTRE            (1u << 4)

#define UNICAM_FSIE             (1u << 0)
#define UNICAM_FEIE             (1u << 1)
#define UNICAM_IBOB             (1u << 2)
#define UNICAM_LIP              (1u << 5)
#define UNICAM_LCIE_MASK        (0x1fffu << 16)

#define UNICAM_IPIPE_PUM_MASK   0x7u
#define UNICAM_IPIPE_PPM_SHIFT  7u
#define UNICAM_IPIPE_PPM_MASK   (0x7u << 7)

#define UNICAM_STA_SBE          (1u << 2)
#define UNICAM_STA_PBE          (1u << 3)
#define UNICAM_STA_HOE          (1u << 4)
#define UNICAM_STA_PLE          (1u << 5)
#define UNICAM_STA_SSC          (1u << 6)
#define UNICAM_STA_CRCE         (1u << 7)
#define UNICAM_STA_OES          (1u << 8)
#define UNICAM_STA_IFO          (1u << 9)
#define UNICAM_STA_OFO          (1u << 10)
#define UNICAM_STA_BFO          (1u << 11)
#define UNICAM_STA_DL           (1u << 12)
#define UNICAM_STA_PS           (1u << 13)
#define UNICAM_STA_PI0          (1u << 15)
#define UNICAM_STA_PI1          (1u << 16)
#define UNICAM_STA_BUF0_RDY     (1u << 20)

#define UNICAM_STA_OVERFLOW     (UNICAM_STA_PLE | UNICAM_STA_IFO | \
                                 UNICAM_STA_OFO | UNICAM_STA_BFO)
#define UNICAM_STA_ERRORS       (UNICAM_STA_OVERFLOW | UNICAM_STA_SBE | \
                                 UNICAM_STA_PBE | UNICAM_STA_HOE | \
                                 UNICAM_STA_SSC | UNICAM_STA_CRCE | \
                                 UNICAM_STA_OES | UNICAM_STA_PS | \
                                 UNICAM_STA_DL)
#define UNICAM_STA_CLEAR        (UNICAM_STA_ERRORS | UNICAM_STA_PI0 | \
                                 UNICAM_STA_PI1)
#define UNICAM_ISTA_CLEAR       0x7u
#define UNICAM_MISC_FLAGS       ((1u << 6) | (1u << 9))

#define UNICAM_GATE_PASSWORD    0x5a000000u
#define UNICAM_GATE_MASK        0x0000ffffu
#define UNICAM_STRIDE_ALIGNMENT 32u
#define UNICAM_MAX_STRIDE       65504u

enum unicam_snapshot_index_e
{
  SNAP_CTRL = 0,
  SNAP_ANA,
  SNAP_PRI,
  SNAP_CLK,
  SNAP_CLT,
  SNAP_DAT0,
  SNAP_DAT1,
  SNAP_DAT2,
  SNAP_DAT3,
  SNAP_DLT,
  SNAP_CMP0,
  SNAP_IHWIN,
  SNAP_IVWIN,
  SNAP_IBLS,
  SNAP_ICTL,
  SNAP_IPIPE,
  SNAP_IDI0,
  SNAP_IBSA0,
  SNAP_IBEA0,
  SNAP_MISC,
  SNAP_GATE
};

static const uint32_t g_offsets[BCM2835_UNICAM_SNAPSHOT_COUNT] =
{
  UNICAM_CTRL, UNICAM_ANA, UNICAM_PRI, UNICAM_CLK, UNICAM_CLT,
  UNICAM_DAT0, UNICAM_DAT1, UNICAM_DAT2, UNICAM_DAT3, UNICAM_DLT,
  UNICAM_CMP0, UNICAM_IHWIN, UNICAM_IVWIN, UNICAM_IBLS, UNICAM_ICTL,
  UNICAM_IPIPE, UNICAM_IDI0, UNICAM_IBSA0, UNICAM_IBEA0, UNICAM_MISC,
  0u
};

static const uint32_t g_masks[BCM2835_UNICAM_SNAPSHOT_COUNT] =
{
  0x001fffffu, 0x00000fffu, 0x0003ffffu, 0x200001ffu, 0x0000ffffu,
  0x3000003fu, 0x3000003fu, 0x3000003fu, 0x3000003fu, 0x00ffffffu,
  0x800003ffu, 0xffffffffu, 0xffffffffu, 0x0000ffffu, 0x1fff0077u,
  0x0003ffffu, 0x000000ffu, 0xffffffffu, 0xffffffffu, 0x00000240u,
  UNICAM_GATE_MASK
};

static bool unicam_valid(const struct bcm2835_unicam_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->ops != NULL && session->ops->read32 != NULL &&
         session->ops->write32 != NULL && session->ops->barrier != NULL &&
         session->ops->relax != NULL;
}

static int unicam_normal(int ret)
{
  return ret > 0 ? -EIO : ret;
}

static uintptr_t unicam_entry_base(const struct bcm2835_unicam_s *session,
                                   unsigned int index)
{
  return index == SNAP_GATE ? session->control_base : session->base;
}

static uint32_t unicam_entry_offset(unsigned int index)
{
  return index == SNAP_GATE ? 0u : g_offsets[index];
}

static int unicam_read(const struct bcm2835_unicam_s *session,
                       uintptr_t base, uint32_t offset, uint32_t *value)
{
  int ret;

  ret = unicam_normal(session->ops->read32(session->context, base, offset,
                                          value));
  if (ret == 0 && *value == UINT32_MAX)
    {
      return -EIO;
    }
  return ret;
}

static int unicam_write(struct bcm2835_unicam_s *session, unsigned int index,
                        uint32_t value)
{
  uintptr_t base = unicam_entry_base(session, index);
  uint32_t offset = unicam_entry_offset(index);
  int ret;

  if (index == SNAP_GATE)
    {
      value &= UNICAM_GATE_MASK;
      ret = unicam_normal(session->ops->write32(
        session->context, base, offset, UNICAM_GATE_PASSWORD | value));
      session->ops->barrier(session->context);
      if (ret == 0)
        {
          session->programmed[index] = value;
        }
      return ret;
    }

  ret = unicam_normal(session->ops->write32(session->context, base, offset,
                                            value));
  session->ops->barrier(session->context);
  if (ret == 0)
    {
      session->programmed[index] = value;
    }
  return ret;
}

static int unicam_read_entry(const struct bcm2835_unicam_s *session,
                             unsigned int index, uint32_t *value)
{
  return unicam_read(session, unicam_entry_base(session, index),
                     unicam_entry_offset(index), value);
}

static int unicam_write_plain(struct bcm2835_unicam_s *session,
                              uint32_t offset, uint32_t value)
{
  int ret;

  ret = unicam_normal(session->ops->write32(session->context,
                                            session->base, offset, value));
  session->ops->barrier(session->context);
  return ret;
}

static int unicam_read_plain(const struct bcm2835_unicam_s *session,
                             uint32_t offset, uint32_t *value)
{
  return unicam_read(session, session->base, offset, value);
}

static int unicam_matching(const struct bcm2835_unicam_s *session,
                           const uint32_t expected[])
{
  unsigned int index;

  for (index = 0; index < BCM2835_UNICAM_SNAPSHOT_COUNT; index++)
    {
      uint32_t value = 0;
      int ret = unicam_read_entry(session, index, &value);

      if (ret < 0)
        {
          return ret;
        }
      if ((value & g_masks[index]) != (expected[index] & g_masks[index]))
        {
          return -EUCLEAN;
        }
    }
  return 0;
}

static int unicam_restore_original(struct bcm2835_unicam_s *session)
{
  unsigned int index;
  int ret;

  for (index = 0; index < SNAP_GATE; index++)
    {
      ret = unicam_write(session, index,
                         session->original[index]);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = unicam_write(session, SNAP_GATE, session->original[SNAP_GATE]);
  if (ret < 0)
    {
      return ret;
    }
  return unicam_matching(session, session->original);
}

static uint32_t unicam_lane_clock(unsigned int lanes);

static int unicam_disable(struct bcm2835_unicam_s *session)
{
  uint32_t ctrl;
  uint32_t expected_gate;
  int ret;

  if (session->active_config.data_lanes >= 1u &&
      session->active_config.data_lanes <= session->maximum_lanes)
    {
      expected_gate = unicam_lane_clock(session->active_config.data_lanes);
      ret = unicam_write(session, SNAP_GATE,
                         expected_gate);
    }
  else
    {
      expected_gate = session->original[SNAP_GATE] & UNICAM_GATE_MASK;
      ret = unicam_write(session, SNAP_GATE, expected_gate);
    }
  if (ret == 0)
    {
      ret = unicam_read_entry(session, SNAP_ANA, &ctrl);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_ANA, ctrl | UNICAM_ANA_DDL);
    }
  if (ret == 0)
    {
      ret = unicam_read_entry(session, SNAP_CTRL, &ctrl);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_CTRL, ctrl | UNICAM_SOE);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_DAT0, 0);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_DAT1, 0);
    }
  if (ret == 0 && session->maximum_lanes > 2u)
    {
      ret = unicam_write(session, SNAP_DAT2, 0);
    }
  if (ret == 0 && session->maximum_lanes > 2u)
    {
      ret = unicam_write(session, SNAP_DAT3, 0);
    }
  if (ret == 0)
    {
      ret = unicam_read_entry(session, SNAP_CTRL, &ctrl);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_CTRL, ctrl | UNICAM_CPR);
    }
  if (ret == 0)
    {
      ret = unicam_read_entry(session, SNAP_CTRL, &ctrl);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_CTRL, ctrl & ~UNICAM_CPR);
    }
  if (ret == 0)
    {
      ret = unicam_read_entry(session, SNAP_CTRL, &ctrl);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_CTRL, ctrl & ~UNICAM_CPE);
    }
  if (ret < 0)
    {
      return ret;
    }

  ret = unicam_read_entry(session, SNAP_CTRL, &ctrl);
  if (ret < 0)
    {
      return ret;
    }
  if ((ctrl & (UNICAM_CPE | UNICAM_CPR)) != 0 ||
      (ctrl & UNICAM_SOE) == 0)
    {
      return -EUCLEAN;
    }
  ret = unicam_read_entry(session, SNAP_GATE, &ctrl);
  if (ret < 0)
    {
      return ret;
    }
  return (ctrl & UNICAM_GATE_MASK) == expected_gate ? 0 : -EUCLEAN;
}

static int unicam_fail(struct bcm2835_unicam_s *session, int ret)
{
  session->fault = true;
  session->owned = true;
  return ret;
}

int bcm2835_unicam_config_validate(
  unsigned int maximum_lanes,
  const struct bcm2835_unicam_capture_config_s *c,
  uint32_t *expected_bytes)
{
  uint64_t end;
  uint64_t bytes;

  if (c == NULL || expected_bytes == NULL || maximum_lanes < 1u ||
      maximum_lanes > BCM2835_UNICAM_MAX_LANES ||
      c->data_lanes < 1u || c->data_lanes > maximum_lanes ||
      c->data_type < 1u || c->data_type > 0x3fu || c->width == 0 ||
      c->height == 0 || c->width > c->stride ||
      c->cpu_address == 0 ||
      c->stride < UNICAM_STRIDE_ALIGNMENT ||
      c->stride > UNICAM_MAX_STRIDE ||
      (c->stride % UNICAM_STRIDE_ALIGNMENT) != 0 ||
      (c->dma_address % UNICAM_STRIDE_ALIGNMENT) != 0 ||
      (unsigned int)c->unpack > BCM2835_UNICAM_UNPACK_16 ||
      (c->pack != BCM2835_UNICAM_PACK_NONE &&
       c->pack != BCM2835_UNICAM_PACK_16) ||
      (c->pack == BCM2835_UNICAM_PACK_16 &&
       c->unpack == BCM2835_UNICAM_UNPACK_NONE))
    {
      return -EINVAL;
    }

  bytes = (uint64_t)c->stride * c->height;
  end = (uint64_t)c->dma_address + bytes;
  if (bytes == 0 || bytes > UINT32_MAX || end > UINT32_MAX)
    {
      return -ERANGE;
    }
  *expected_bytes = (uint32_t)bytes;
  return 0;
}

static uint32_t unicam_lane_clock(unsigned int lanes)
{
  uint32_t value = 1u;
  unsigned int index;

  for (index = 0; index < lanes; index++)
    {
      value = (value << 2) | 1u;
    }
  return value;
}

static uint32_t unicam_line_interval(uint32_t height)
{
  uint32_t value = height >> 2;

  if (value < 128u)
    {
      value = 128u;
    }
  return value > 0x1fffu ? 0x1fffu : value;
}

static uint32_t unicam_lane_bits(bool continuous_clock)
{
  uint32_t value = (1u << 0) | (1u << 2);

  if (continuous_clock)
    {
      value |= (1u << 3) | (1u << 4);
    }
  return value;
}

static int unicam_program(struct bcm2835_unicam_s *session,
                          const struct bcm2835_unicam_capture_config_s *c,
                          uint32_t bytes)
{
  uint32_t value;
  uint32_t lanes = unicam_lane_bits(c->clock_continuous);
  uint32_t misc;
  int ret;

  ret = unicam_write(session, SNAP_GATE, unicam_lane_clock(c->data_lanes));
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_CTRL, UNICAM_MEM);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_ANA,
                         UNICAM_ANA_AR | UNICAM_ANA_BIAS);
    }
  if (ret == 0)
    {
      session->ops->relax(session->context);
      ret = unicam_write(session, SNAP_ANA, UNICAM_ANA_BIAS);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_CTRL, UNICAM_MEM | UNICAM_CPR);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_CTRL, UNICAM_MEM);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_CTRL,
                         UNICAM_MEM | UNICAM_PFT_CONFIG |
                         UNICAM_OET_CONFIG);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_IHWIN, 0);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_IVWIN, 0);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_PRI, UNICAM_PRI_READY);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_ICTL,
                         UNICAM_FSIE | UNICAM_FEIE | UNICAM_IBOB |
                         (unicam_line_interval(c->height) << 16));
    }
  if (ret == 0)
    {
      ret = unicam_write_plain(session, UNICAM_STA, UNICAM_STA_CLEAR);
    }
  if (ret == 0)
    {
      ret = unicam_write_plain(session, UNICAM_ISTA, UNICAM_ISTA_CLEAR);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_CLT, 0x602u);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_DLT, 0x602u);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_CTRL,
                         UNICAM_MEM | UNICAM_PFT_CONFIG |
                         UNICAM_OET_CONFIG);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_CMP0, UNICAM_CMP0_PATTERN);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_CLK,
                         ((1u << 0) | (1u << 2) |
                          (c->clock_continuous ?
                           (1u << 3) | (1u << 4) : 0u)));
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_DAT0, lanes);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_DAT1,
                         c->data_lanes >= 2u ? lanes : 0);
    }
  if (ret == 0 && session->maximum_lanes > 2u)
    {
      ret = unicam_write(session, SNAP_DAT2,
                         c->data_lanes >= 3u ? lanes : 0);
    }
  if (ret == 0 && session->maximum_lanes > 2u)
    {
      ret = unicam_write(session, SNAP_DAT3,
                         c->data_lanes >= 4u ? lanes : 0);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_IBLS, c->stride);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_IBSA0, c->dma_address);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_IBEA0, c->dma_address + bytes);
    }
  if (ret == 0)
    {
      value = (uint32_t)c->unpack |
              ((uint32_t)c->pack << UNICAM_IPIPE_PPM_SHIFT);
      ret = unicam_write(session, SNAP_IPIPE, value);
    }
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_IDI0, c->data_type);
    }
  if (ret == 0)
    {
      misc = (session->programmed[SNAP_MISC] & ~UNICAM_MISC_FLAGS) |
             UNICAM_MISC_FLAGS;
      ret = unicam_write(session, SNAP_MISC, misc);
    }
  if (ret == 0)
    {
      value = session->programmed[SNAP_CTRL] | UNICAM_CPE;
      ret = unicam_write(session, SNAP_CTRL, value);
    }
  if (ret == 0)
    {
      value = session->programmed[SNAP_ICTL] | UNICAM_LIP;
      ret = unicam_write(session, SNAP_ICTL, value);
    }
  if (ret < 0)
    {
      return ret;
    }
  return unicam_matching(session, session->programmed);
}

int bcm2835_unicam_initialize(struct bcm2835_unicam_s *session,
                              const struct bcm2835_unicam_ops_s *ops,
                              void *context, uintptr_t base, size_t size,
                              uintptr_t control_base, size_t control_size,
                              unsigned int maximum_lanes)
{
  struct bcm2835_unicam_s local;
  uint32_t ctrl = 0;
  unsigned int index;
  int ret;

  if (session == NULL || ops == NULL || ops->read32 == NULL ||
      ops->write32 == NULL || ops->barrier == NULL || ops->relax == NULL ||
      base == 0 || size < 0x404u || control_base == 0 || control_size < 4u ||
      maximum_lanes < 1u || maximum_lanes > BCM2835_UNICAM_MAX_LANES)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  local.ops = ops;
  local.context = context;
  local.base = base;
  local.size = size;
  local.control_base = control_base;
  local.control_size = control_size;
  local.maximum_lanes = maximum_lanes;
  for (index = 0; index < BCM2835_UNICAM_SNAPSHOT_COUNT; index++)
    {
      ret = unicam_read_entry(&local, index, &local.original[index]);
      if (ret < 0)
        {
          return ret;
        }
      local.programmed[index] = local.original[index];
    }

  ctrl = local.original[SNAP_CTRL];
  if ((ctrl & (UNICAM_CPE | UNICAM_CPR | UNICAM_SOE)) != 0)
    {
      return -EBUSY;
    }
  local.identity = session;
  local.ready = true;
  *session = local;
  return 0;
}

int bcm2835_unicam_start_capture(
  struct bcm2835_unicam_s *session,
  const struct bcm2835_unicam_capture_config_s *config)
{
  uint32_t bytes = 0;
  int ret;

  if (!unicam_valid(session) || config == NULL)
    {
      return -EINVAL;
    }
  ret = bcm2835_unicam_config_validate(session->maximum_lanes, config,
                                       &bytes);
  if (ret < 0)
    {
      return ret;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->active || session->owned)
    {
      return -EBUSY;
    }

  ret = unicam_matching(session, session->original);
  if (ret < 0)
    {
      return ret;
    }

  session->active_config = *config;
  session->pending_rearm = false;
  session->owned = true;
  ret = unicam_program(session, config, bytes);
  if (ret < 0)
    {
      return unicam_fail(session, ret);
    }
  session->active = true;
  return 0;
}

static int unicam_status_error(uint32_t status)
{
  if ((status & UNICAM_STA_ERRORS) == 0)
    {
      return 0;
    }
  return (status & UNICAM_STA_OVERFLOW) != 0 ? -ENOSPC : -EIO;
}

static int unicam_complete_ready(struct bcm2835_unicam_s *session,
                                 uint32_t status, unsigned int polls,
                                 struct bcm2835_unicam_frame_s *frame)
{
  struct bcm2835_unicam_frame_s local;
  uint32_t start;
  uint32_t end;
  int ret;

  memset(&local, 0, sizeof(local));
  local.status = status;
  local.polls = polls;
  ret = unicam_read_plain(session, UNICAM_IBWP, &local.write_pointer);
  if (ret < 0)
    {
      return unicam_fail(session, ret);
    }
  start = session->active_config.dma_address;
  end = start + (uint32_t)(session->active_config.stride *
                           session->active_config.height);
  if (local.write_pointer < start || local.write_pointer > end)
    {
      return unicam_fail(session, -EUCLEAN);
    }
  local.write_pointer_offset = local.write_pointer - start;
  local.expected_bytes = end - start;
  local.frame_ready = true;

  ret = unicam_write_plain(session, UNICAM_STA, local.status);
  if (ret < 0)
    {
      return unicam_fail(session, ret);
    }
  *frame = local;
  return 0;
}

int bcm2835_unicam_wait_frame(struct bcm2835_unicam_s *session,
                              unsigned int poll_limit,
                              struct bcm2835_unicam_frame_s *frame)
{
  struct bcm2835_unicam_frame_s local;
  unsigned int poll;
  int ret;

  if (!unicam_valid(session) || frame == NULL || poll_limit == 0 ||
      !session->active || !session->owned)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }

  memset(&local, 0, sizeof(local));
  for (poll = 1; poll <= poll_limit; poll++)
    {
      ret = unicam_read_plain(session, UNICAM_STA, &local.status);
      if (ret < 0)
        {
          return unicam_fail(session, ret);
        }
      local.polls = poll;
      ret = unicam_status_error(local.status);
      if (ret < 0)
        {
          return ret;
        }
      if ((local.status & (UNICAM_STA_PI0 | UNICAM_STA_BUF0_RDY)) != 0)
        {
          break;
        }
      if (poll != poll_limit)
        {
          session->ops->relax(session->context);
        }
    }
  if (poll > poll_limit)
    {
      return -ETIMEDOUT;
    }

  return unicam_complete_ready(session, local.status, local.polls, frame);
}

int bcm2835_unicam_complete_frame(struct bcm2835_unicam_s *session,
                                  struct bcm2835_unicam_frame_s *frame)
{
  uint32_t status;
  int ret;

  if (!unicam_valid(session) || frame == NULL || !session->active ||
      !session->owned)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }

  ret = unicam_read_plain(session, UNICAM_STA, &status);
  if (ret < 0)
    {
      return unicam_fail(session, ret);
    }
  ret = unicam_status_error(status);
  if (ret < 0)
    {
      return ret;
    }
  if ((status & (UNICAM_STA_PI0 | UNICAM_STA_BUF0_RDY)) == 0)
    {
      return -EAGAIN;
    }
  return unicam_complete_ready(session, status, 0, frame);
}

static bool unicam_same_format(
  const struct bcm2835_unicam_capture_config_s *a,
  const struct bcm2835_unicam_capture_config_s *b)
{
  return a->width == b->width && a->height == b->height &&
         a->stride == b->stride && a->data_lanes == b->data_lanes &&
         a->data_type == b->data_type && a->unpack == b->unpack &&
         a->pack == b->pack && a->clock_continuous == b->clock_continuous;
}

int bcm2835_unicam_program_next(
  struct bcm2835_unicam_s *session,
  const struct bcm2835_unicam_capture_config_s *config)
{
  uint32_t bytes = 0;
  uint32_t expected;
  uint32_t end;
  int ret;

  if (!unicam_valid(session) || config == NULL || !session->active ||
      !session->owned || !unicam_same_format(config, &session->active_config))
    {
      return -EINVAL;
    }
  ret = bcm2835_unicam_config_validate(session->maximum_lanes, config,
                                       &bytes);
  if (ret < 0)
    {
      return ret;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->pending_rearm)
    {
      return -EBUSY;
    }

  ret = unicam_read(session, session->base, UNICAM_IBSA0, &expected);
  if (ret == 0 && expected != session->programmed[SNAP_IBSA0])
    {
      ret = -EUCLEAN;
    }
  if (ret == 0)
    {
      ret = unicam_read(session, session->base, UNICAM_IBEA0, &expected);
    }
  if (ret == 0 && expected != session->programmed[SNAP_IBEA0])
    {
      ret = -EUCLEAN;
    }
  if (ret < 0)
    {
      return unicam_fail(session, ret);
    }

  end = config->dma_address + bytes;
  ret = unicam_write(session, SNAP_IBSA0, config->dma_address);
  if (ret == 0)
    {
      ret = unicam_write(session, SNAP_IBEA0, end);
    }
  if (ret < 0)
    {
      return unicam_fail(session, ret);
    }
  session->pending_config = *config;
  session->pending_rearm = true;
  return 0;
}

int bcm2835_unicam_promote_next(struct bcm2835_unicam_s *session)
{
  if (!unicam_valid(session) || !session->active || !session->owned)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->pending_rearm)
    {
      return -ENODATA;
    }
  session->active_config = session->pending_config;
  session->pending_rearm = false;
  return 0;
}

int bcm2835_unicam_stop_capture(struct bcm2835_unicam_s *session)
{
  int ret;

  if (!unicam_valid(session) || !session->active || !session->owned)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }

  ret = unicam_matching(session, session->programmed);
  if (ret == 0)
    {
      ret = unicam_disable(session);
    }
  if (ret == 0)
    {
      ret = unicam_restore_original(session);
    }
  if (ret < 0)
    {
      return unicam_fail(session, ret);
    }
  session->active = false;
  session->owned = false;
  session->fault = false;
  memset(&session->active_config, 0, sizeof(session->active_config));
  return 0;
}

int bcm2835_unicam_close(struct bcm2835_unicam_s *session)
{
  int ret;

  if (!unicam_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (session->active || session->owned)
    {
      ret = bcm2835_unicam_stop_capture(session);
      if (ret < 0)
        {
          return ret;
        }
    }
  ret = unicam_matching(session, session->original);
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2835_unicam_recover_close(struct bcm2835_unicam_s *session)
{
  int ret;

  if (!unicam_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->owned || session->active)
    {
      ret = unicam_disable(session);
      if (ret < 0)
        {
          return unicam_fail(session, ret);
        }
    }
  ret = unicam_restore_original(session);
  if (ret < 0)
    {
      return unicam_fail(session, ret);
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2835_unicam_uninitialize(struct bcm2835_unicam_s *session)
{
  if (!unicam_valid(session))
    {
      return -ENODEV;
    }
  if (session->active || session->owned || session->fault)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
