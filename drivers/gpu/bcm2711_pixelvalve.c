/****************************************************************************
 * drivers/gpu/bcm2711_pixelvalve.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_pixelvalve.h"

/* Register offsets and BCM2711 PV0..PV4 parameters follow Linux v6.6
 * vc4_regs.h and vc4_crtc.c (fixed hashes in drivers/gpu/README.md). */
#define PV_CONTROL                      0x00u
#define PV_V_CONTROL                    0x04u
#define PV_VSYNCD_EVEN                  0x08u
#define PV_HORZA                        0x0cu
#define PV_HORZB                        0x10u
#define PV_VERTA                        0x14u
#define PV_VERTB                        0x18u
#define PV_VERTA_EVEN                   0x1cu
#define PV_VERTB_EVEN                   0x20u
#define PV_HACT_ACT                     0x30u
#define PV_MUX_CFG                      0x34u

#define PV_CONTROL_FORMAT_24            0u
#define PV_CONTROL_FORMAT_DSIV_24       4u
#define PV_CONTROL_FORMAT_SHIFT         21u
#define PV_CONTROL_FIFO_LEVEL_HIGH_MASK UINT32_C(0x06000000)
#define PV_CONTROL_FIFO_LEVEL_HIGH_SHIFT 25u
#define PV_CONTROL_FIFO_LEVEL_SHIFT      15u
#define PV_CONTROL_CLR_AT_START         (UINT32_C(1) << 14)
#define PV_CONTROL_TRIGGER_UNDERFLOW    (UINT32_C(1) << 13)
#define PV_CONTROL_WAIT_HSTART          (UINT32_C(1) << 12)
#define PV_CONTROL_PIXEL_REP_SHIFT       4u
#define PV_CONTROL_CLK_SELECT_MASK       UINT32_C(0x0000000c)
#define PV_CONTROL_CLK_SELECT_SHIFT      2u
#define PV_CONTROL_FIFO_CLR             (UINT32_C(1) << 1)
#define PV_CONTROL_EN                   UINT32_C(1)

#define PV_VCONTROL_DSI                 (UINT32_C(1) << 3)
#define PV_VCONTROL_CONTINUOUS          (UINT32_C(1) << 1)
#define PV_VCONTROL_VIDEN               UINT32_C(1)
#define PV_VCONTROL_INTERLACE           (UINT32_C(1) << 4)
#define PV_VCONTROL_ODD_FIRST           (UINT32_C(1) << 5)
#define PV_VCONTROL_ODD_DELAY_MASK      UINT32_C(0x007fffc0)
#define PV_VCONTROL_ODD_DELAY_SHIFT     6u

#define PV_MUX_RGB_NO_SWAP              (UINT32_C(8) << 2)
#define PV_TIMING_FIELD_MAX             UINT32_C(0xffff)
#define PV_DISABLE_SETTLE_US            20000u

struct pixelvalve_snapshot_s
{
  uint32_t control;
  uint32_t vcontrol;
  uint32_t vsyncd_even;
  uint32_t horza;
  uint32_t horzb;
  uint32_t verta;
  uint32_t vertb;
  uint32_t verta_even;
  uint32_t vertb_even;
  uint32_t hact_act;
  uint32_t mux_cfg;
};

struct pixelvalve_profile_s
{
  uint8_t pixels_per_clock;
  uint16_t fifo_depth;
  uint8_t clock_select;
  uint8_t format;
  bool dsi;
  bool hdmi;
};

struct pixelvalve_resolved_s
{
  uint32_t hbp;
  uint32_t hsync;
  uint32_t hfp;
  uint32_t hactive;
  uint32_t vbp;
  uint32_t vsync;
  uint32_t vfp;
  uint32_t vdisplay;
  uint32_t verta_even_bp;
  uint32_t vertb_even_fp;
  uint32_t vcontrol;
  uint32_t vsyncd_even;
  uint32_t fifo_full_level;
  uint32_t pixel_factor;
};

static const struct pixelvalve_profile_s *pv_profile(
  enum bcm2711_pixelvalve_variant_e variant)
{
  static const struct pixelvalve_profile_s profiles[5] =
  {
    { 1u, 64u, 0u, PV_CONTROL_FORMAT_24, true, false },
    { 1u, 64u, 0u, PV_CONTROL_FORMAT_DSIV_24, true, false },
    { 2u, 256u, 1u, PV_CONTROL_FORMAT_24, false, true },
    { 1u, 64u, 2u, PV_CONTROL_FORMAT_24, false, false },
    { 2u, 64u, 1u, PV_CONTROL_FORMAT_24, false, true }
  };

  if ((unsigned int)variant >= sizeof(profiles) / sizeof(profiles[0]))
    {
      return NULL;
    }
  return &profiles[(unsigned int)variant];
}

static bool pv_config_valid(const struct bcm2711_pixelvalve_config_s *config)
{
  const struct pixelvalve_profile_s *profile;

  if (config == NULL)
    {
      return false;
    }
  profile = pv_profile(config->variant);
  return profile != NULL && !(profile->hdmi && config->double_clock);
}

static bool pv_linked(const struct bcm2711_pixelvalve_s *pixelvalve)
{
  return pixelvalve != NULL && pixelvalve->identity == pixelvalve &&
         pixelvalve->ready && pixelvalve->ops.read32 != NULL &&
         pixelvalve->ops.write32 != NULL &&
         pixelvalve->ops.barrier != NULL &&
         pixelvalve->ops.delay_us != NULL &&
         pv_config_valid(&pixelvalve->config);
}

static int pv_read(struct bcm2711_pixelvalve_s *pixelvalve,
                   uint32_t offset, uint32_t *value)
{
  int ret;

  if (value == NULL)
    {
      return -EINVAL;
    }
  ret = pixelvalve->ops.read32(pixelvalve->ops.context,
                               pixelvalve->base, offset, value);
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

static int pv_write(struct bcm2711_pixelvalve_s *pixelvalve,
                    uint32_t offset, uint32_t value)
{
  int ret = pixelvalve->ops.write32(pixelvalve->ops.context,
                                    pixelvalve->base, offset, value);

  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      pixelvalve->ops.barrier(pixelvalve->ops.context);
    }
  return ret;
}

static int pv_write_verify(struct bcm2711_pixelvalve_s *pixelvalve,
                           uint32_t offset, uint32_t value)
{
  uint32_t actual;
  int ret = pv_write(pixelvalve, offset, value);

  if (ret == 0)
    {
      ret = pv_read(pixelvalve, offset, &actual);
    }
  return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;
}

static int pv_delay(struct bcm2711_pixelvalve_s *pixelvalve,
                    unsigned int microseconds)
{
  int ret = pixelvalve->ops.delay_us(pixelvalve->ops.context,
                                     microseconds);

  return ret > 0 ? -EIO : ret;
}

static int pv_fault(struct bcm2711_pixelvalve_s *pixelvalve, int error)
{
  pixelvalve->fault = true;
  pixelvalve->last_error = error;
  return error;
}

static int pv_resolve_timing(
  const struct bcm2711_pixelvalve_config_s *config,
  const struct bcm2711_pixelvalve_timing_s *timing,
  struct pixelvalve_resolved_s *resolved)
{
  const struct pixelvalve_profile_s *profile;
  uint64_t multiplier;
  uint64_t divisor;
  uint64_t scaled[4];
  uint32_t vertical[4];
  uint64_t field_delay;
  bool odd_first;
  unsigned int index;

  if (!pv_config_valid(config) || timing == NULL)
    {
      return -EINVAL;
    }
  profile = pv_profile(config->variant);
  if (profile == NULL)
    {
      return -EINVAL;
    }
  if (timing->hdisplay == 0u || timing->vdisplay == 0u ||
      timing->hdisplay > timing->hsync_start ||
      timing->hsync_start >= timing->hsync_end ||
      timing->hsync_end > timing->htotal ||
      timing->vdisplay > timing->vsync_start ||
      timing->vsync_start >= timing->vsync_end ||
      timing->vsync_end > timing->vtotal)
    {
      return -EINVAL;
    }

  multiplier = config->double_clock && !profile->hdmi ? 2u : 1u;
  divisor = profile->pixels_per_clock;
  scaled[0] = (uint64_t)(timing->htotal - timing->hsync_end) * multiplier /
              divisor;
  scaled[1] = (uint64_t)(timing->hsync_end - timing->hsync_start) *
              multiplier / divisor;
  scaled[2] = (uint64_t)(timing->hsync_start - timing->hdisplay) *
              multiplier / divisor;
  scaled[3] = (uint64_t)timing->hdisplay * multiplier / divisor;
  vertical[0] = timing->vtotal - timing->vsync_end;
  vertical[1] = timing->vsync_end - timing->vsync_start;
  vertical[2] = timing->vsync_start - timing->vdisplay;
  vertical[3] = timing->vdisplay;
  for (index = 0; index < 4u; index++)
    {
      if (scaled[index] > PV_TIMING_FIELD_MAX ||
          vertical[index] > PV_TIMING_FIELD_MAX)
        {
          return -ERANGE;
        }
    }

  resolved->hbp = (uint32_t)scaled[0];
  resolved->hsync = (uint32_t)scaled[1];
  resolved->hfp = (uint32_t)scaled[2];
  resolved->hactive = (uint32_t)scaled[3];
  resolved->vbp = vertical[0];
  resolved->vsync = vertical[1];
  resolved->vfp = vertical[2];
  resolved->vdisplay = vertical[3];
  resolved->verta_even_bp = resolved->vbp;
  resolved->vertb_even_fp = resolved->vfp;
  resolved->vcontrol = PV_VCONTROL_CONTINUOUS |
                       (profile->dsi ? PV_VCONTROL_DSI : 0u);
  resolved->vsyncd_even = 0u;
  if (timing->interlaced)
    {
      field_delay = (uint64_t)timing->htotal * multiplier / (2u * divisor);
      if (field_delay > (PV_VCONTROL_ODD_DELAY_MASK >>
                         PV_VCONTROL_ODD_DELAY_SHIFT))
        {
          return -ERANGE;
        }
      odd_first = config->variant == BCM2711_PIXELVALVE_VEC &&
                  timing->htotal == 858u;
      if (odd_first)
        {
          resolved->vertb_even_fp++;
        }
      else
        {
          resolved->verta_even_bp++;
        }
      if (resolved->verta_even_bp > PV_TIMING_FIELD_MAX ||
          resolved->vertb_even_fp > PV_TIMING_FIELD_MAX)
        {
          return -ERANGE;
        }
      resolved->vcontrol |= PV_VCONTROL_INTERLACE;
      if (odd_first)
        {
          resolved->vcontrol |= PV_VCONTROL_ODD_FIRST;
          resolved->vsyncd_even = (uint32_t)field_delay;
        }
      else
        {
          resolved->vcontrol |=
            (uint32_t)field_delay << PV_VCONTROL_ODD_DELAY_SHIFT;
        }
    }
  resolved->fifo_full_level =
    config->variant == BCM2711_PIXELVALVE_HDMI1 ? 32u :
    profile->fifo_depth - 18u;
  resolved->pixel_factor = timing->hdisplay * (uint32_t)multiplier;
  return 0;
}

int bcm2711_pixelvalve_validate_timing(
  const struct bcm2711_pixelvalve_config_s *config,
  const struct bcm2711_pixelvalve_timing_s *timing)
{
  struct pixelvalve_resolved_s resolved;

  return pv_resolve_timing(config, timing, &resolved);
}

static int pv_read_snapshot(struct bcm2711_pixelvalve_s *pixelvalve,
                            struct pixelvalve_snapshot_s *snapshot)
{
  static const uint32_t offsets[] =
  {
    PV_CONTROL, PV_V_CONTROL, PV_VSYNCD_EVEN, PV_HORZA, PV_HORZB,
    PV_VERTA, PV_VERTB, PV_VERTA_EVEN, PV_VERTB_EVEN, PV_HACT_ACT,
    PV_MUX_CFG
  };
  uint32_t *values[] =
  {
    &snapshot->control, &snapshot->vcontrol, &snapshot->vsyncd_even,
    &snapshot->horza, &snapshot->horzb, &snapshot->verta,
    &snapshot->vertb, &snapshot->verta_even, &snapshot->vertb_even,
    &snapshot->hact_act, &snapshot->mux_cfg
  };
  unsigned int index;
  int ret;

  for (index = 0; index < sizeof(offsets) / sizeof(offsets[0]); index++)
    {
      ret = pv_read(pixelvalve, offsets[index], values[index]);
      if (ret < 0)
        {
          return ret;
        }
      if (index == 0u && (*values[index] & PV_CONTROL_EN) != 0u)
        {
          return -EBUSY;
        }
      if (index == 0u)
        {
          /* FIFO clear is a transient command, not saved idle state. */
          *values[index] &= ~PV_CONTROL_FIFO_CLR;
        }
      if (index == 1u && (*values[index] & PV_VCONTROL_VIDEN) != 0u)
        {
          return -EBUSY;
        }
    }
  return 0;
}

static void pv_store_snapshot(struct bcm2711_pixelvalve_s *pixelvalve,
                              const struct pixelvalve_snapshot_s *snapshot)
{
  pixelvalve->saved_control = snapshot->control;
  pixelvalve->saved_vcontrol = snapshot->vcontrol;
  pixelvalve->saved_vsyncd_even = snapshot->vsyncd_even;
  pixelvalve->saved_horza = snapshot->horza;
  pixelvalve->saved_horzb = snapshot->horzb;
  pixelvalve->saved_verta = snapshot->verta;
  pixelvalve->saved_vertb = snapshot->vertb;
  pixelvalve->saved_verta_even = snapshot->verta_even;
  pixelvalve->saved_vertb_even = snapshot->vertb_even;
  pixelvalve->saved_hact_act = snapshot->hact_act;
  pixelvalve->saved_mux_cfg = snapshot->mux_cfg;
}

static uint32_t pv_display_control(
  const struct bcm2711_pixelvalve_config_s *config,
  const struct pixelvalve_resolved_s *resolved)
{
  const struct pixelvalve_profile_s *profile = pv_profile(config->variant);
  uint32_t level = resolved->fifo_full_level;
  uint32_t pixel_representation =
    config->double_clock && !profile->hdmi ? 1u : 0u;

  return (((level >> 6) << PV_CONTROL_FIFO_LEVEL_HIGH_SHIFT) &
          PV_CONTROL_FIFO_LEVEL_HIGH_MASK) |
         ((level & 0x3fu) << PV_CONTROL_FIFO_LEVEL_SHIFT) |
         (profile->format << PV_CONTROL_FORMAT_SHIFT) |
         (pixel_representation << PV_CONTROL_PIXEL_REP_SHIFT) |
         (profile->clock_select << PV_CONTROL_CLK_SELECT_SHIFT) |
         PV_CONTROL_CLR_AT_START | PV_CONTROL_TRIGGER_UNDERFLOW |
         PV_CONTROL_WAIT_HSTART;
}

static int pv_program(struct bcm2711_pixelvalve_s *pixelvalve,
                      const struct bcm2711_pixelvalve_timing_s *timing)
{
  const struct pixelvalve_profile_s *profile =
    pv_profile(pixelvalve->config.variant);
  struct pixelvalve_resolved_s resolved;
  uint32_t control;
  int ret;

  ret = pv_resolve_timing(&pixelvalve->config, timing, &resolved);
  if (ret < 0 || profile == NULL)
    {
      return ret < 0 ? ret : -EINVAL;
    }
  control = pv_display_control(&pixelvalve->config, &resolved);
  ret = pv_write_verify(pixelvalve, PV_HORZA,
                        (resolved.hbp << 16) | resolved.hsync);
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_HORZB,
                            (resolved.hfp << 16) | resolved.hactive);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_V_CONTROL, resolved.vcontrol);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_VSYNCD_EVEN,
                            resolved.vsyncd_even);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_VERTA,
                            (resolved.vbp << 16) | resolved.vsync);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_VERTB,
                            (resolved.vfp << 16) | resolved.vdisplay);
    }
  if (ret == 0 && timing->interlaced)
    {
      ret = pv_write_verify(
        pixelvalve, PV_VERTA_EVEN,
        (resolved.verta_even_bp << 16) | resolved.vsync);
    }
  if (ret == 0 && timing->interlaced)
    {
      ret = pv_write_verify(
        pixelvalve, PV_VERTB_EVEN,
        (resolved.vertb_even_fp << 16) | resolved.vdisplay);
    }
  if (ret == 0 && profile->dsi)
    {
      ret = pv_write_verify(pixelvalve, PV_HACT_ACT,
                            resolved.pixel_factor);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_MUX_CFG, PV_MUX_RGB_NO_SWAP);
    }
  if (ret == 0)
    {
      /* FIFO_CLR is a command bit: issue it and then verify all persistent
       * fields with it clear before enabling the block. */
      ret = pv_write(pixelvalve, PV_CONTROL, control | PV_CONTROL_FIFO_CLR);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_CONTROL, control);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_CONTROL,
                            control | PV_CONTROL_EN);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_V_CONTROL,
                            resolved.vcontrol | PV_VCONTROL_VIDEN);
    }
  return ret;
}

static int pv_disable_viden(struct bcm2711_pixelvalve_s *pixelvalve)
{
  uint32_t vcontrol;
  int ret = pv_read(pixelvalve, PV_V_CONTROL, &vcontrol);

  if (ret == 0 && (vcontrol & PV_VCONTROL_VIDEN) != 0u)
    {
      ret = pv_write_verify(pixelvalve, PV_V_CONTROL,
                            vcontrol & ~PV_VCONTROL_VIDEN);
    }
  return ret;
}

static int pv_reset_and_restore(struct bcm2711_pixelvalve_s *pixelvalve)
{
  uint32_t control;
  int ret;

  ret = pv_read(pixelvalve, PV_CONTROL, &control);
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_CONTROL, control & ~PV_CONTROL_EN);
    }
  if (ret == 0)
    {
      ret = pv_write(pixelvalve, PV_CONTROL,
                     (control & ~PV_CONTROL_EN) | PV_CONTROL_FIFO_CLR);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_VSYNCD_EVEN,
                            pixelvalve->saved_vsyncd_even);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_HORZA, pixelvalve->saved_horza);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_HORZB, pixelvalve->saved_horzb);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_VERTA, pixelvalve->saved_verta);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_VERTB, pixelvalve->saved_vertb);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_VERTA_EVEN,
                            pixelvalve->saved_verta_even);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_VERTB_EVEN,
                            pixelvalve->saved_vertb_even);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_HACT_ACT,
                            pixelvalve->saved_hact_act);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_MUX_CFG,
                            pixelvalve->saved_mux_cfg);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_V_CONTROL,
                            pixelvalve->saved_vcontrol);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_CONTROL,
                            pixelvalve->saved_control);
    }
  return ret;
}

int bcm2711_pixelvalve_initialize(
  struct bcm2711_pixelvalve_s *pixelvalve,
  const struct bcm2711_pixelvalve_ops_s *ops, uintptr_t base,
  const struct bcm2711_pixelvalve_config_s *config)
{
  struct bcm2711_pixelvalve_s local;

  if (pixelvalve == NULL || ops == NULL || ops->read32 == NULL ||
      ops->write32 == NULL || ops->barrier == NULL ||
      ops->delay_us == NULL || config == NULL || base == 0u ||
      (base & 3u) != 0u || !pv_config_valid(config))
    {
      return -EINVAL;
    }
  if (pixelvalve->identity != NULL)
    {
      return -EBUSY;
    }
  memset(&local, 0, sizeof(local));
  local.ops = *ops;
  local.config = *config;
  local.base = base;
  local.identity = pixelvalve;
  local.ready = true;
  *pixelvalve = local;
  return 0;
}

int bcm2711_pixelvalve_start(
  struct bcm2711_pixelvalve_s *pixelvalve,
  const struct bcm2711_pixelvalve_timing_s *timing)
{
  struct pixelvalve_snapshot_s snapshot;
  int ret;

  if (!pv_linked(pixelvalve))
    {
      return -ENODEV;
    }
  if (pixelvalve->fault)
    {
      return -EUCLEAN;
    }
  if (pixelvalve->active)
    {
      return -EBUSY;
    }
  ret = bcm2711_pixelvalve_validate_timing(&pixelvalve->config, timing);
  if (ret < 0)
    {
      return ret;
    }
  ret = pv_read_snapshot(pixelvalve, &snapshot);
  if (ret < 0)
    {
      return ret;
    }

  pv_store_snapshot(pixelvalve, &snapshot);
  pixelvalve->timing = *timing;
  pixelvalve->active = true;
  ret = pv_write_verify(pixelvalve, PV_CONTROL,
                        snapshot.control & ~PV_CONTROL_EN);
  if (ret == 0)
    {
      ret = pv_write(pixelvalve, PV_CONTROL,
                     (snapshot.control & ~PV_CONTROL_EN) |
                     PV_CONTROL_FIFO_CLR);
    }
  if (ret == 0)
    {
      ret = pv_program(pixelvalve, timing);
    }
  if (ret < 0)
    {
      return pv_fault(pixelvalve, ret);
    }
  pixelvalve->last_error = 0;
  return 0;
}

int bcm2711_pixelvalve_stop(struct bcm2711_pixelvalve_s *pixelvalve)
{
  int ret;

  if (!pv_linked(pixelvalve) || !pixelvalve->active)
    {
      return -ENODEV;
    }
  if (pixelvalve->fault)
    {
      return -EUCLEAN;
    }
  ret = pv_disable_viden(pixelvalve);
  if (ret == 0)
    {
      ret = pv_delay(pixelvalve, PV_DISABLE_SETTLE_US);
    }
  if (ret == 0)
    {
      ret = pv_reset_and_restore(pixelvalve);
    }
  if (ret < 0)
    {
      return pv_fault(pixelvalve, ret);
    }
  pixelvalve->active = false;
  pixelvalve->last_error = 0;
  return 0;
}

int bcm2711_pixelvalve_recover_close(
  struct bcm2711_pixelvalve_s *pixelvalve)
{
  int ret;

  if (!pv_linked(pixelvalve))
    {
      return -ENODEV;
    }
  if (!pixelvalve->fault)
    {
      return pixelvalve->active ? bcm2711_pixelvalve_stop(pixelvalve) : 0;
    }

  ret = pv_disable_viden(pixelvalve);
  if (ret == 0)
    {
      ret = pv_delay(pixelvalve, PV_DISABLE_SETTLE_US);
    }
  if (ret == 0)
    {
      ret = pv_reset_and_restore(pixelvalve);
    }
  if (ret < 0)
    {
      return pv_fault(pixelvalve, ret);
    }
  pixelvalve->active = false;
  pixelvalve->fault = false;
  pixelvalve->last_error = 0;
  return 0;
}

int bcm2711_pixelvalve_uninitialize(
  struct bcm2711_pixelvalve_s *pixelvalve)
{
  if (!pv_linked(pixelvalve))
    {
      return -ENODEV;
    }
  if (pixelvalve->fault)
    {
      return -EUCLEAN;
    }
  if (pixelvalve->active)
    {
      return -EBUSY;
    }
  memset(pixelvalve, 0, sizeof(*pixelvalve));
  return 0;
}

int bcm2711_pixelvalve_get_status(
  const struct bcm2711_pixelvalve_s *pixelvalve,
  struct bcm2711_pixelvalve_status_s *status)
{
  if (!pv_linked(pixelvalve) || status == NULL)
    {
      return -EINVAL;
    }
  memset(status, 0, sizeof(*status));
  status->variant = pixelvalve->config.variant;
  status->hdisplay = pixelvalve->timing.hdisplay;
  status->vdisplay = pixelvalve->timing.vdisplay;
  status->double_clock = pixelvalve->config.double_clock;
  status->last_error = pixelvalve->last_error;
  status->ready = pixelvalve->ready;
  status->active = pixelvalve->active;
  status->fault = pixelvalve->fault;
  return 0;
}
