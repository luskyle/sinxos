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
