/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_timing.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi_timing.h"

#define HDMI_HORZA_HFP_SHIFT          16u
#define HDMI_HORZA_HFP_MAX            UINT32_C(0x1fff)
#define HDMI_HORZA_VPOS               (UINT32_C(1) << 15)
#define HDMI_HORZA_HPOS               (UINT32_C(1) << 14)
#define HDMI_HORZA_HAP_MAX            UINT32_C(0x3fff)

#define HDMI_HORZB_HBP_SHIFT          16u
#define HDMI_HORZB_HBP_MAX            UINT32_C(0x7ff)
#define HDMI_HORZB_HSP_MAX            UINT32_C(0x7ff)

#define HDMI_VERTA_VSP_SHIFT          24u
#define HDMI_VERTA_VSP_MAX            UINT32_C(0x1f)
#define HDMI_VERTA_VFP_SHIFT          16u
#define HDMI_VERTA_VFP_MAX            UINT32_C(0x7f)
#define HDMI_VERTA_VAL_MAX            UINT32_C(0x1fff)

#define HDMI_VERTB_VSPO_SHIFT         16u
#define HDMI_VERTB_VSPO_MAX           UINT32_C(0x3fff)
#define HDMI_VERTB_VBP_MAX            UINT32_C(0x1ff)

#define HDMI_MISC_PIXEL_REP_MAX       UINT32_C(0x0f)

#define HDMI_VID_CTL_ENABLE           (UINT32_C(1) << 31)
#define HDMI_VID_CTL_UNDERFLOW_ENABLE (UINT32_C(1) << 30)
#define HDMI_VID_CTL_FRAME_RESET      (UINT32_C(1) << 29)
#define HDMI_VID_CTL_VSYNC_LOW        (UINT32_C(1) << 28)
#define HDMI_VID_CTL_HSYNC_LOW        (UINT32_C(1) << 27)
#define HDMI_VID_CTL_CLRRGB           (UINT32_C(1) << 23)

#define HDMI_SCHEDULER_MANUAL_FORMAT  (UINT32_C(1) << 15)
#define HDMI_SCHEDULER_IGNORE_VSYNC   (UINT32_C(1) << 5)
#define HDMI_SCHEDULER_MODE_HDMI      UINT32_C(1)

static int timing_field(uint64_t value, uint32_t maximum,
                        unsigned int shift, uint32_t *reg)
{
  if (value > maximum)
    {
      return -ERANGE;
    }
  *reg |= (uint32_t)value << shift;
  return 0;
}

int bcm2711_hdmi_timing_plan(unsigned int port,
                             const struct bcm2711_hdmi_timing_s *timing,
                             struct bcm2711_hdmi_timing_plan_s *plan)
{
  struct bcm2711_hdmi_timing_plan_s result;
  uint64_t hdisplay;
  uint64_t hbp;
  uint64_t hsync;
  uint64_t hfp;
  uint64_t vsp;
  uint64_t vfp;
  uint64_t vbp;
  uint64_t vspo;
  unsigned int repeat;
  int ret;

  if (port >= 2u || timing == NULL || plan == NULL ||
      timing->hdisplay == 0u || timing->vdisplay == 0u ||
      timing->hdisplay > timing->hsync_start ||
      timing->hsync_start >= timing->hsync_end ||
      timing->hsync_end > timing->htotal ||
      timing->vdisplay > timing->vsync_start ||
      timing->vsync_start >= timing->vsync_end ||
      timing->vsync_end > timing->vtotal)
    {
      return -EINVAL;
    }
  repeat = timing->double_clock ? 2u : 1u;
  hdisplay = (uint64_t)timing->hdisplay * repeat;
  hfp = (uint64_t)(timing->hsync_start - timing->hdisplay) * repeat;
  hsync = (uint64_t)(timing->hsync_end - timing->hsync_start) * repeat;
  hbp = (uint64_t)(timing->htotal - timing->hsync_end) * repeat;
  vsp = timing->vsync_end - timing->vsync_start;
  vfp = timing->vsync_start - timing->vdisplay;
  vbp = timing->vtotal - timing->vsync_end;
  vspo = (uint64_t)(timing->htotal >> (2u - repeat));
  memset(&result, 0, sizeof(result));

  ret = timing_field(hdisplay, HDMI_HORZA_HAP_MAX, 0u, &result.horza);
  if (ret == 0)
    {
      ret = timing_field(hfp, HDMI_HORZA_HFP_MAX, HDMI_HORZA_HFP_SHIFT,
                         &result.horza);
    }
  if (ret == 0)
    {
      result.horza |= (timing->vsync_positive ? HDMI_HORZA_VPOS : 0u) |
                      (timing->hsync_positive ? HDMI_HORZA_HPOS : 0u);
      ret = timing_field(hsync, HDMI_HORZB_HSP_MAX, 0u, &result.horzb);
    }
  if (ret == 0)
    {
      ret = timing_field(hbp, HDMI_HORZB_HBP_MAX, HDMI_HORZB_HBP_SHIFT,
                         &result.horzb);
    }
  if (ret == 0)
    {
      ret = timing_field(timing->vdisplay, HDMI_VERTA_VAL_MAX, 0u,
                         &result.verta);
    }
  if (ret == 0)
    {
      ret = timing_field(vfp, HDMI_VERTA_VFP_MAX, HDMI_VERTA_VFP_SHIFT,
                         &result.verta);
    }
  if (ret == 0)
    {
      ret = timing_field(vsp, HDMI_VERTA_VSP_MAX, HDMI_VERTA_VSP_SHIFT,
                         &result.verta);
    }
  if (ret == 0)
    {
      ret = timing_field(vspo, HDMI_VERTB_VSPO_MAX, HDMI_VERTB_VSPO_SHIFT,
                         &result.vertb_even);
    }
  if (ret == 0)
    {
      ret = timing_field(vbp, HDMI_VERTB_VBP_MAX, 0u,
                         &result.vertb_even);
    }
  if (ret == 0)
    {
      result.vertb_odd = (uint32_t)vspo << HDMI_VERTB_VSPO_SHIFT;
      ret = timing_field(vbp + (timing->interlaced ? 1u : 0u),
                         HDMI_VERTB_VBP_MAX, 0u, &result.vertb_odd);
    }
  if (ret == 0)
    {
      ret = timing_field(repeat - 1u, HDMI_MISC_PIXEL_REP_MAX, 0u,
                         &result.misc_control);
    }
  if (ret < 0)
    {
      return ret;
    }

  result.vid_control = HDMI_VID_CTL_ENABLE | HDMI_VID_CTL_UNDERFLOW_ENABLE |
                       HDMI_VID_CTL_FRAME_RESET | HDMI_VID_CTL_CLRRGB |
                       (timing->vsync_positive ? 0u : HDMI_VID_CTL_VSYNC_LOW) |
                       (timing->hsync_positive ? 0u : HDMI_VID_CTL_HSYNC_LOW);
  result.scheduler_prepare = HDMI_SCHEDULER_MANUAL_FORMAT |
                             HDMI_SCHEDULER_IGNORE_VSYNC;
  result.scheduler_mode = HDMI_SCHEDULER_MODE_HDMI;
  *plan = result;
  return 0;
}

static const uint32_t g_timing_offsets[8] =
{
  BCM2711_HDMI_TIMING_SCHEDULER, BCM2711_HDMI_TIMING_HORZA,
  BCM2711_HDMI_TIMING_HORZB, BCM2711_HDMI_TIMING_VERTA0,
  BCM2711_HDMI_TIMING_VERTB0, BCM2711_HDMI_TIMING_VERTA1,
  BCM2711_HDMI_TIMING_VERTB1, BCM2711_HDMI_TIMING_MISC
};

static uint32_t *timing_value(struct bcm2711_hdmi_timing_regs_s *regs,
                              unsigned int index)
{
  uint32_t *values = &regs->scheduler;
  return &values[index];
}

static bool timing_session_linked(
  const struct bcm2711_hdmi_timing_session_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->ops.read != NULL && session->ops.write != NULL &&
         session->ops.barrier != NULL;
}

static int timing_read(struct bcm2711_hdmi_timing_session_s *session,
                       uint32_t offset, uint32_t *value)
{
  int ret = session->ops.read(session->ops.context, offset, value);
  session->ops.barrier(session->ops.context);
  if (ret > 0 || (ret == 0 && *value == UINT32_MAX))
    {
      ret = -EIO;
    }
  return ret;
}

static int timing_write_verify(
  struct bcm2711_hdmi_timing_session_s *session, uint32_t offset,
  uint32_t value)
{
  uint32_t actual;
  int ret = session->ops.write(session->ops.context, offset, value);

  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      session->ops.barrier(session->ops.context);
      ret = timing_read(session, offset, &actual);
    }
  return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;
}

static int timing_fault(
  struct bcm2711_hdmi_timing_session_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
}

int bcm2711_hdmi_timing_session_initialize(
  struct bcm2711_hdmi_timing_session_s *session,
  const struct bcm2711_hdmi_timing_ops_s *ops, unsigned int port)
{
  if (session == NULL || ops == NULL || ops->read == NULL ||
      ops->write == NULL || ops->barrier == NULL || port >= 2u ||
      session->identity != NULL)
    {
      return -EINVAL;
    }
  memset(session, 0, sizeof(*session));
  session->ops = *ops;
  session->port = port;
  session->identity = session;
  session->ready = true;
  return 0;
}

int bcm2711_hdmi_timing_session_apply(
  struct bcm2711_hdmi_timing_session_s *session,
  const struct bcm2711_hdmi_timing_s *timing)
{
  struct bcm2711_hdmi_timing_plan_s plan;
  uint32_t scheduler;
  uint32_t *target[8];
  unsigned int index;
  int ret;

  if (!timing_session_linked(session) || timing == NULL)
    {
      return !timing_session_linked(session) ? -ENODEV : -EINVAL;
    }
  if (session->fault || session->applied)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  ret = bcm2711_hdmi_timing_plan(session->port, timing, &plan);
  if (ret < 0)
    {
      return ret;
    }

  ret = timing_read(session, g_timing_offsets[0], &scheduler);
  if (ret < 0)
    {
      return timing_fault(session, ret);
    }
  session->saved.scheduler = scheduler;
  session->snapshot_valid = false;
  for (index = 1; index < 8u; index++)
    {
      ret = timing_read(session, g_timing_offsets[index],
                        timing_value(&session->saved, index));
      if (ret < 0)
        {
          return timing_fault(session, ret);
        }
    }
  session->snapshot_valid = true;
  session->target.scheduler =
    scheduler | plan.scheduler_prepare | plan.scheduler_mode;
  session->target.horza = plan.horza;
  session->target.horzb = plan.horzb;
  session->target.verta0 = plan.verta;
  session->target.verta1 = plan.verta;
  session->target.vertb0 = plan.vertb_even;
  session->target.vertb1 = plan.vertb_odd;
  session->target.misc =
    (session->saved.misc & ~UINT32_C(0x0f)) | plan.misc_control;

  target[0] = &session->target.scheduler;
  target[1] = &session->target.horza;
  target[2] = &session->target.horzb;
  target[3] = &session->target.verta0;
  target[4] = &session->target.vertb0;
  target[5] = &session->target.verta1;
  target[6] = &session->target.vertb1;
  target[7] = &session->target.misc;
  for (index = 0; index < 8u; index++)
    {
      ret = timing_write_verify(session, g_timing_offsets[index],
                               *target[index]);
      if (ret < 0)
        {
          return timing_fault(session, ret);
        }
    }
  session->applied = true;
  session->last_error = 0;
  return 0;
}

int bcm2711_hdmi_timing_session_stop(
  struct bcm2711_hdmi_timing_session_s *session)
{
  const uint32_t *saved[8];
  unsigned int index;
  int ret;

  if (!timing_session_linked(session))
    {
      return -ENODEV;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->applied)
    {
      return -EINVAL;
    }
  saved[0] = &session->saved.scheduler;
  saved[1] = &session->saved.horza;
  saved[2] = &session->saved.horzb;
  saved[3] = &session->saved.verta0;
  saved[4] = &session->saved.vertb0;
  saved[5] = &session->saved.verta1;
  saved[6] = &session->saved.vertb1;
  saved[7] = &session->saved.misc;
  for (index = 0; index < 8u; index++)
    {
      ret = timing_write_verify(session, g_timing_offsets[index],
                               *saved[index]);
      if (ret < 0)
        {
          return timing_fault(session, ret);
        }
    }
  session->applied = false;
  session->last_error = 0;
  return 0;
}

int bcm2711_hdmi_timing_session_recover_close(
  struct bcm2711_hdmi_timing_session_s *session)
{
  const uint32_t *saved[8];
  unsigned int index;
  int ret;

  if (!timing_session_linked(session))
    {
      return -ENODEV;
    }
  if (!session->fault)
    {
      return session->applied ? -EBUSY : 0;
    }
  if (!session->snapshot_valid)
    {
      session->applied = false;
      session->fault = false;
      session->last_error = 0;
      return 0;
    }
  saved[0] = &session->saved.scheduler;
  saved[1] = &session->saved.horza;
  saved[2] = &session->saved.horzb;
  saved[3] = &session->saved.verta0;
  saved[4] = &session->saved.vertb0;
  saved[5] = &session->saved.verta1;
  saved[6] = &session->saved.vertb1;
  saved[7] = &session->saved.misc;
  for (index = 0; index < 8u; index++)
    {
      ret = timing_write_verify(session, g_timing_offsets[index],
                               *saved[index]);
      if (ret < 0)
        {
          return timing_fault(session, ret);
        }
    }
  session->applied = false;
  session->fault = false;
  session->last_error = 0;
  return 0;
}

int bcm2711_hdmi_timing_session_uninitialize(
  struct bcm2711_hdmi_timing_session_s *session)
{
  if (!timing_session_linked(session))
    {
      return -ENODEV;
    }
  if (session->fault || session->applied)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
