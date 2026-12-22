/****************************************************************************
 * drivers/gpu/bcm2711_pixelvalve.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_pixelvalve.h"

/* Register offsets and BCM2711 PV0/PV1 parameters follow Linux v6.6
 * vc4_regs.h and vc4_crtc.c (fixed hashes in drivers/gpu/README.md). */
#define PV_CONTROL                      0x00u
#define PV_V_CONTROL                    0x04u
#define PV_VSYNCD_EVEN                  0x08u
#define PV_HORZA                        0x0cu
#define PV_HORZB                        0x10u
#define PV_VERTA                        0x14u
#define PV_VERTB                        0x18u
#define PV_HACT_ACT                     0x30u
#define PV_MUX_CFG                      0x34u

#define PV_CONTROL_FORMAT_24            0u
#define PV_CONTROL_FORMAT_DSIV_24       4u
#define PV_CONTROL_FORMAT_SHIFT         21u
#define PV_FIFO_FULL_LEVEL               46u
#define PV_CONTROL_FIFO_LEVEL_SHIFT      15u
#define PV_CONTROL_CLR_AT_START         (UINT32_C(1) << 14)
#define PV_CONTROL_TRIGGER_UNDERFLOW    (UINT32_C(1) << 13)
#define PV_CONTROL_WAIT_HSTART          (UINT32_C(1) << 12)
#define PV_CONTROL_PIXEL_REP_SHIFT       4u
#define PV_CONTROL_FIFO_CLR             (UINT32_C(1) << 1)
#define PV_CONTROL_EN                   UINT32_C(1)

#define PV_VCONTROL_DSI                 (UINT32_C(1) << 3)
#define PV_VCONTROL_CONTINUOUS          (UINT32_C(1) << 1)
#define PV_VCONTROL_VIDEN               UINT32_C(1)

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
  uint32_t hact_act;
  uint32_t mux_cfg;
};

static bool pv_linked(const struct bcm2711_pixelvalve_s *pixelvalve)
{
  return pixelvalve != NULL && pixelvalve->identity == pixelvalve &&
         pixelvalve->ready && pixelvalve->ops.read32 != NULL &&
         pixelvalve->ops.write32 != NULL &&
         pixelvalve->ops.barrier != NULL &&
         pixelvalve->ops.delay_us != NULL &&
         (pixelvalve->config.variant == BCM2711_PIXELVALVE_DSI0 ||
          pixelvalve->config.variant == BCM2711_PIXELVALVE_DSI1);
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

int bcm2711_pixelvalve_validate_timing(
  const struct bcm2711_pixelvalve_config_s *config,
  const struct bcm2711_pixelvalve_timing_s *timing)
{
  uint64_t multiplier;
  uint64_t fields[8];
  unsigned int index;

  if (config == NULL || timing == NULL ||
      (config->variant != BCM2711_PIXELVALVE_DSI0 &&
       config->variant != BCM2711_PIXELVALVE_DSI1))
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

  multiplier = config->double_clock ? 2u : 1u;
  fields[0] = (uint64_t)(timing->htotal - timing->hsync_end) * multiplier;
  fields[1] = (uint64_t)(timing->hsync_end - timing->hsync_start) *
              multiplier;
  fields[2] = (uint64_t)(timing->hsync_start - timing->hdisplay) *
              multiplier;
  fields[3] = (uint64_t)timing->hdisplay * multiplier;
  fields[4] = timing->vtotal - timing->vsync_end;
  fields[5] = timing->vsync_end - timing->vsync_start;
  fields[6] = timing->vsync_start - timing->vdisplay;
  fields[7] = timing->vdisplay;
  for (index = 0; index < sizeof(fields) / sizeof(fields[0]); index++)
    {
      if (fields[index] > PV_TIMING_FIELD_MAX)
        {
          return -ERANGE;
        }
    }
  return 0;
}

static int pv_read_snapshot(struct bcm2711_pixelvalve_s *pixelvalve,
                            struct pixelvalve_snapshot_s *snapshot)
{
  static const uint32_t offsets[] =
  {
    PV_CONTROL, PV_V_CONTROL, PV_VSYNCD_EVEN, PV_HORZA, PV_HORZB,
    PV_VERTA, PV_VERTB, PV_HACT_ACT, PV_MUX_CFG
  };
  uint32_t *values[] =
  {
    &snapshot->control, &snapshot->vcontrol, &snapshot->vsyncd_even,
    &snapshot->horza, &snapshot->horzb, &snapshot->verta,
    &snapshot->vertb, &snapshot->hact_act, &snapshot->mux_cfg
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
  pixelvalve->saved_hact_act = snapshot->hact_act;
  pixelvalve->saved_mux_cfg = snapshot->mux_cfg;
}

static uint32_t pv_display_control(
  const struct bcm2711_pixelvalve_config_s *config)
{
  uint32_t format = config->variant == BCM2711_PIXELVALVE_DSI1 ?
                    PV_CONTROL_FORMAT_DSIV_24 : PV_CONTROL_FORMAT_24;

  return (PV_FIFO_FULL_LEVEL << PV_CONTROL_FIFO_LEVEL_SHIFT) |
         (format << PV_CONTROL_FORMAT_SHIFT) |
         ((config->double_clock ? 1u : 0u) <<
          PV_CONTROL_PIXEL_REP_SHIFT) |
         PV_CONTROL_CLR_AT_START | PV_CONTROL_TRIGGER_UNDERFLOW |
         PV_CONTROL_WAIT_HSTART;
}

static int pv_program(struct bcm2711_pixelvalve_s *pixelvalve,
                      const struct bcm2711_pixelvalve_timing_s *timing)
{
  uint32_t multiplier = pixelvalve->config.double_clock ? 2u : 1u;
  uint32_t control = pv_display_control(&pixelvalve->config);
  uint32_t hbp = (timing->htotal - timing->hsync_end) * multiplier;
  uint32_t hsync = (timing->hsync_end - timing->hsync_start) * multiplier;
  uint32_t hfp = (timing->hsync_start - timing->hdisplay) * multiplier;
  uint32_t hactive = timing->hdisplay * multiplier;
  uint32_t vbp = timing->vtotal - timing->vsync_end;
  uint32_t vsync = timing->vsync_end - timing->vsync_start;
  uint32_t vfp = timing->vsync_start - timing->vdisplay;
  int ret;

  ret = pv_write_verify(pixelvalve, PV_HORZA, (hbp << 16) | hsync);
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_HORZB,
                            (hfp << 16) | hactive);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_V_CONTROL,
                            PV_VCONTROL_CONTINUOUS | PV_VCONTROL_DSI);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_VSYNCD_EVEN, 0u);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_VERTA, (vbp << 16) | vsync);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_VERTB,
                            (vfp << 16) | timing->vdisplay);
    }
  if (ret == 0)
    {
      ret = pv_write_verify(pixelvalve, PV_HACT_ACT, hactive);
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
                            PV_VCONTROL_CONTINUOUS | PV_VCONTROL_DSI |
                            PV_VCONTROL_VIDEN);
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
      (base & 3u) != 0u ||
      (config->variant != BCM2711_PIXELVALVE_DSI0 &&
       config->variant != BCM2711_PIXELVALVE_DSI1))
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
