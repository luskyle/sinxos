/****************************************************************************
 * drivers/gpu/bcm2711_vec.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_vec.h"

/* Offsets and mode values follow Linux v6.6 drivers/gpu/drm/vc4/vc4_vec.c. */
#define VEC_WSE_RESET                 0x0c0u
#define VEC_WSE_CONTROL               0x0c4u
#define VEC_SCHPH                     0x108u
#define VEC_SOFT_RESET                0x10cu
#define VEC_CLMP0_START               0x144u
#define VEC_CLMP0_END                 0x148u
#define VEC_FREQ3_2                   0x180u
#define VEC_FREQ1_0                   0x184u
#define VEC_CONFIG0                   0x104u
#define VEC_CONFIG1                   0x188u
#define VEC_CONFIG2                   0x18cu
#define VEC_CONFIG3                   0x1a0u
#define VEC_MASK0                     0x204u
#define VEC_CFG                       0x208u
#define VEC_DAC_TEST                  0x20cu
#define VEC_DAC_CONFIG                0x210u
#define VEC_DAC_MISC                  0x214u

#define VEC_CONFIG0_SECAM_STD         (UINT32_C(1) << 21)
#define VEC_CONFIG0_PDEN              (UINT32_C(1) << 6)
#define VEC_CONFIG0_NTSC_STD          0u
#define VEC_CONFIG0_PAL_BDGHI_STD     UINT32_C(1)
#define VEC_CONFIG0_PAL_M_STD         UINT32_C(2)
#define VEC_CONFIG0_PAL_N_STD         UINT32_C(3)
#define VEC_CONFIG1_C_CVBS_CVBS       UINT32_C(7) << 10
#define VEC_CONFIG1_CUSTOM_FREQ       UINT32_C(1)
#define VEC_CONFIG2_PROG_SCAN         (UINT32_C(1) << 15)
#define VEC_CONFIG2_UV_DIG_DIS        (UINT32_C(1) << 6)
#define VEC_CONFIG2_RGB_DIG_DIS       (UINT32_C(1) << 5)
#define VEC_DAC_MISC_VID_ACT          (UINT32_C(1) << 8)
#define VEC_DAC_MISC_POWERDOWN        ((UINT32_C(1) << 6) | \
                                       (UINT32_C(1) << 5) | \
                                       (UINT32_C(1) << 2) | \
                                       (UINT32_C(1) << 1))
#define VEC_DAC_MISC_DAC_RST_N        UINT32_C(1)
#define VEC_CFG_VEC_EN                (UINT32_C(1) << 3)
#define VEC_CFG_ENABLE                (UINT32_C(1) << 1)
#define VEC_DAC_CONFIG_BCM2711        UINT32_C(0x61800000)
#define VEC_SCHPH_DEFAULT             UINT32_C(0x28)
#define VEC_CLMP_START_DEFAULT        UINT32_C(0xac)
#define VEC_CLMP_END_DEFAULT          UINT32_C(0xec)
#define VEC_CUSTOM_FREQ_NTSC_443      UINT32_C(0x2a098acb)
#define VEC_CUSTOM_FREQ_SECAM         UINT32_C(0x29c71c72)

struct vec_mode_s
{
  uint16_t htotal;
  uint32_t config0;
  uint32_t config1;
  uint32_t custom_freq;
};

struct vec_snapshot_s
{
  uint32_t wse_control;
  uint32_t schph;
  uint32_t clmp0_start;
  uint32_t clmp0_end;
  uint32_t freq3_2;
  uint32_t freq1_0;
  uint32_t config0;
  uint32_t config1;
  uint32_t config2;
  uint32_t config3;
  uint32_t mask0;
  uint32_t dac_config;
  uint32_t dac_misc;
  uint32_t cfg;
};

static const struct vec_mode_s g_modes[8] =
{
  { 858u, VEC_CONFIG0_NTSC_STD | VEC_CONFIG0_PDEN,
    VEC_CONFIG1_C_CVBS_CVBS, 0u },
  { 858u, VEC_CONFIG0_NTSC_STD,
    VEC_CONFIG1_C_CVBS_CVBS | VEC_CONFIG1_CUSTOM_FREQ,
    VEC_CUSTOM_FREQ_NTSC_443 },
  { 858u, VEC_CONFIG0_NTSC_STD, VEC_CONFIG1_C_CVBS_CVBS, 0u },
  { 864u, VEC_CONFIG0_PAL_BDGHI_STD, VEC_CONFIG1_C_CVBS_CVBS, 0u },
  { 858u, VEC_CONFIG0_PAL_M_STD,
    VEC_CONFIG1_C_CVBS_CVBS | VEC_CONFIG1_CUSTOM_FREQ,
    VEC_CUSTOM_FREQ_NTSC_443 },
  { 858u, VEC_CONFIG0_PAL_M_STD, VEC_CONFIG1_C_CVBS_CVBS, 0u },
  { 864u, VEC_CONFIG0_PAL_N_STD, VEC_CONFIG1_C_CVBS_CVBS, 0u },
  { 864u, VEC_CONFIG0_SECAM_STD, VEC_CONFIG1_C_CVBS_CVBS,
    VEC_CUSTOM_FREQ_SECAM }
};

static bool vec_linked(const struct bcm2711_vec_s *vec)
{
  return vec != NULL && vec->identity == vec && vec->ready &&
         vec->ops.read32 != NULL && vec->ops.write32 != NULL &&
         vec->ops.barrier != NULL &&
         (unsigned int)vec->mode < sizeof(g_modes) / sizeof(g_modes[0]);
}

static int vec_read(struct bcm2711_vec_s *vec, uint32_t offset,
                    uint32_t *value)
{
  int ret;

  ret = vec->ops.read32(vec->ops.context, vec->base, offset, value);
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

static int vec_write(struct bcm2711_vec_s *vec, uint32_t offset,
                     uint32_t value)
{
  int ret = vec->ops.write32(vec->ops.context, vec->base, offset, value);

  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      vec->ops.barrier(vec->ops.context);
    }
  return ret;
}

static int vec_write_verify(struct bcm2711_vec_s *vec, uint32_t offset,
                            uint32_t value)
{
  uint32_t actual;
  int ret = vec_write(vec, offset, value);

  if (ret == 0)
    {
      ret = vec_read(vec, offset, &actual);
    }
  return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;
}

static int vec_fault(struct bcm2711_vec_s *vec, int error)
{
  vec->fault = true;
  vec->last_error = error;
  return error;
}

int bcm2711_vec_initialize(struct bcm2711_vec_s *vec,
                           const struct bcm2711_vec_ops_s *ops,
                           uintptr_t base)
{
  struct bcm2711_vec_s local;

  if (vec == NULL || ops == NULL || ops->read32 == NULL ||
      ops->write32 == NULL || ops->barrier == NULL || base == 0u ||
      (base & 3u) != 0u)
    {
      return -EINVAL;
    }
  if (vec->identity != NULL)
    {
      return -EBUSY;
    }
  memset(&local, 0, sizeof(local));
  local.ops = *ops;
  local.base = base;
  local.identity = vec;
  local.ready = true;
  *vec = local;
  return 0;
}

int bcm2711_vec_validate_timing(
  enum bcm2711_vec_mode_e mode,
  const struct bcm2711_vec_timing_s *timing)
{
  if ((unsigned int)mode >= sizeof(g_modes) / sizeof(g_modes[0]) ||
      timing == NULL || timing->hdisplay == 0u || timing->vdisplay == 0u ||
      timing->hdisplay > timing->hsync_start ||
      timing->hsync_start >= timing->hsync_end ||
      timing->hsync_end > timing->htotal ||
      timing->vdisplay > timing->vsync_start ||
      timing->vsync_start >= timing->vsync_end ||
      timing->vsync_end > timing->vtotal ||
      timing->htotal != g_modes[(unsigned int)mode].htotal ||
      (timing->hdisplay % 4u) != 0u ||
      timing->hsync_end == timing->hsync_start ||
      timing->vsync_start == timing->vdisplay ||
      timing->vsync_end - timing->vsync_start != 3u)
    {
      return -EINVAL;
    }
  if (timing->htotal == 858u)
    {
      if (timing->vtotal > 262u || timing->vdisplay > 253u ||
          timing->vtotal - timing->vsync_end < 4u)
        {
          return -EINVAL;
        }
    }
  else if (timing->vtotal > 312u || timing->vdisplay > 305u ||
           timing->vtotal - timing->vsync_end < 2u)
    {
      return -EINVAL;
    }
  return 0;
}

static int vec_read_snapshot(struct bcm2711_vec_s *vec,
                             struct vec_snapshot_s *snapshot)
{
  static const uint32_t offsets[] =
  {
    VEC_WSE_CONTROL, VEC_SCHPH, VEC_CLMP0_START, VEC_CLMP0_END,
    VEC_FREQ3_2, VEC_FREQ1_0, VEC_CONFIG0, VEC_CONFIG1,
    VEC_CONFIG2, VEC_CONFIG3, VEC_MASK0,
    VEC_DAC_CONFIG, VEC_DAC_MISC, VEC_CFG
  };
  uint32_t *values[] =
  {
    &snapshot->wse_control, &snapshot->schph,
    &snapshot->clmp0_start, &snapshot->clmp0_end,
    &snapshot->freq3_2, &snapshot->freq1_0,
    &snapshot->config0, &snapshot->config1,
    &snapshot->config2, &snapshot->config3,
    &snapshot->mask0,
    &snapshot->dac_config, &snapshot->dac_misc, &snapshot->cfg
  };
  unsigned int index;
  int ret;

  for (index = 0; index < sizeof(offsets) / sizeof(offsets[0]); index++)
    {
      ret = vec_read(vec, offsets[index], values[index]);
      if (ret < 0)
        {
          return ret;
        }
      if (offsets[index] == VEC_CFG &&
          (*values[index] & (VEC_CFG_VEC_EN | VEC_CFG_ENABLE)) != 0u)
        {
          return -EBUSY;
        }
    }
  return 0;
}

static void vec_store_snapshot(struct bcm2711_vec_s *vec,
                               const struct vec_snapshot_s *snapshot)
{
  vec->saved_wse_control = snapshot->wse_control;
  vec->saved_schph = snapshot->schph;
  vec->saved_clmp0_start = snapshot->clmp0_start;
  vec->saved_clmp0_end = snapshot->clmp0_end;
  vec->saved_freq3_2 = snapshot->freq3_2;
  vec->saved_freq1_0 = snapshot->freq1_0;
  vec->saved_config0 = snapshot->config0;
  vec->saved_config1 = snapshot->config1;
  vec->saved_config2 = snapshot->config2;
  vec->saved_config3 = snapshot->config3;
  vec->saved_mask0 = snapshot->mask0;
  vec->saved_dac_config = snapshot->dac_config;
  vec->saved_dac_misc = snapshot->dac_misc;
  vec->saved_cfg = snapshot->cfg;
}

static int vec_restore(struct bcm2711_vec_s *vec)
{
  const uint32_t offsets[] =
  {
    VEC_WSE_CONTROL, VEC_SCHPH, VEC_CLMP0_START, VEC_CLMP0_END,
    VEC_FREQ3_2, VEC_FREQ1_0, VEC_CONFIG0, VEC_CONFIG1,
    VEC_CONFIG2, VEC_CONFIG3, VEC_MASK0,
    VEC_DAC_CONFIG, VEC_DAC_MISC, VEC_CFG
  };
  const uint32_t values[] =
  {
    vec->saved_wse_control, vec->saved_schph,
    vec->saved_clmp0_start, vec->saved_clmp0_end,
    vec->saved_freq3_2, vec->saved_freq1_0,
    vec->saved_config0, vec->saved_config1,
    vec->saved_config2, vec->saved_config3,
    vec->saved_mask0,
    vec->saved_dac_config, vec->saved_dac_misc, vec->saved_cfg
  };
  unsigned int index;
  int ret;

  for (index = 0; index < sizeof(offsets) / sizeof(offsets[0]); index++)
    {
      ret = vec_write_verify(vec, offsets[index], values[index]);
      if (ret < 0)
        {
          return ret;
        }
    }
  return 0;
}

int bcm2711_vec_start(struct bcm2711_vec_s *vec,
                      enum bcm2711_vec_mode_e mode,
                      const struct bcm2711_vec_timing_s *timing)
{
  const struct vec_mode_s *profile;
  struct vec_snapshot_s snapshot;
  uint32_t config2;
  int ret;

  if (!vec_linked(vec) || up_interrupt_context())
    {
      return !vec_linked(vec) ? -ENODEV : -EPERM;
    }
  if (vec->fault)
    {
      return -EUCLEAN;
    }
  if (vec->active)
    {
      return -EBUSY;
    }
  ret = bcm2711_vec_validate_timing(mode, timing);
  if (ret < 0)
    {
      return ret;
    }
  ret = vec_read_snapshot(vec, &snapshot);
  if (ret < 0)
    {
      return ret;
    }

  profile = &g_modes[(unsigned int)mode];
  vec_store_snapshot(vec, &snapshot);
  vec->mode = mode;
  vec->timing = *timing;
  vec->configured = true;
  vec->active = true;
  config2 = VEC_CONFIG2_UV_DIG_DIS | VEC_CONFIG2_RGB_DIG_DIS |
            (timing->interlaced ? 0u : VEC_CONFIG2_PROG_SCAN);
  ret = vec_write(vec, VEC_WSE_RESET, 1u);
  if (ret == 0)
    {
      ret = vec_write(vec, VEC_SOFT_RESET, 1u);
    }
  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_WSE_CONTROL, 0u);
    }
  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_SCHPH, VEC_SCHPH_DEFAULT);
    }
  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_CLMP0_START,
                             VEC_CLMP_START_DEFAULT);
    }
  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_CLMP0_END, VEC_CLMP_END_DEFAULT);
    }
  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_CONFIG2, config2);
    }
  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_CONFIG3, 0u);
    }
  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_DAC_CONFIG,
                             VEC_DAC_CONFIG_BCM2711);
    }
  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_MASK0, 0u);
    }
  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_CONFIG0, profile->config0);
    }
  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_CONFIG1, profile->config1);
    }
  if (ret == 0 && profile->custom_freq != 0u)
    {
      ret = vec_write_verify(vec, VEC_FREQ3_2,
                             (profile->custom_freq >> 16) & 0xffffu);
    }
  if (ret == 0 && profile->custom_freq != 0u)
    {
      ret = vec_write_verify(vec, VEC_FREQ1_0,
                             profile->custom_freq & 0xffffu);
    }
  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_DAC_MISC,
                             VEC_DAC_MISC_VID_ACT |
                             VEC_DAC_MISC_DAC_RST_N);
    }
  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_CFG, VEC_CFG_VEC_EN);
    }
  if (ret < 0)
    {
      return vec_fault(vec, ret);
    }
  vec->last_error = 0;
  return 0;
}

static int vec_disable_output(struct bcm2711_vec_s *vec)
{
  int ret = vec_write_verify(vec, VEC_CFG, 0u);

  if (ret == 0)
    {
      ret = vec_write_verify(vec, VEC_DAC_MISC, VEC_DAC_MISC_POWERDOWN);
    }
  return ret;
}

int bcm2711_vec_stop(struct bcm2711_vec_s *vec)
{
  int ret;

  if (!vec_linked(vec) || !vec->active)
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (vec->fault)
    {
      return -EUCLEAN;
    }
  ret = vec_disable_output(vec);
  if (ret == 0)
    {
      ret = vec_restore(vec);
    }
  if (ret < 0)
    {
      return vec_fault(vec, ret);
    }
  vec->active = false;
  vec->last_error = 0;
  return 0;
}

int bcm2711_vec_recover_close(struct bcm2711_vec_s *vec)
{
  int ret;

  if (!vec_linked(vec))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!vec->fault)
    {
      return vec->active ? bcm2711_vec_stop(vec) : 0;
    }
  ret = vec_disable_output(vec);
  if (ret == 0)
    {
      ret = vec_restore(vec);
    }
  if (ret < 0)
    {
      return vec_fault(vec, ret);
    }
  vec->active = false;
  vec->fault = false;
  vec->last_error = 0;
  return 0;
}

int bcm2711_vec_uninitialize(struct bcm2711_vec_s *vec)
{
  if (!vec_linked(vec))
    {
      return -ENODEV;
    }
  if (vec->active)
    {
      return -EBUSY;
    }
  if (vec->fault)
    {
      return -EUCLEAN;
    }
  memset(vec, 0, sizeof(*vec));
  return 0;
}

int bcm2711_vec_get_status(const struct bcm2711_vec_s *vec,
                           struct bcm2711_vec_status_s *status)
{
  if (!vec_linked(vec) || status == NULL)
    {
      return -EINVAL;
    }
  memset(status, 0, sizeof(*status));
  status->mode = vec->mode;
  status->htotal = vec->timing.htotal;
  status->vtotal = vec->timing.vtotal;
  status->interlaced = vec->timing.interlaced;
  status->last_error = vec->last_error;
  status->ready = vec->ready;
  status->configured = vec->configured;
  status->active = vec->active;
  status->fault = vec->fault;
  return 0;
}
