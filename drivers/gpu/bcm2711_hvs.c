/****************************************************************************
 * drivers/gpu/bcm2711_hvs.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hvs.h"

/* Register offsets and fields follow Linux v6.6 vc4_regs.h, vc4_hvs.c and
 * vc4_plane.c (fixed file hashes are recorded in drivers/gpu/README.md). */
#define HVS5_DISPCTRL                       0x00000000u
#define HVS5_DISPCTRL_ENABLE                (UINT32_C(1) << 31)
#define HVS5_DISPCTRL_INTERRUPT_MASK        UINT32_C(0x0003ffff)
#define HVS5_DISPCTRL_PANIC_MASK            UINT32_C(0x3f000000)
#define HVS5_DISPCTRL_PANIC_MODE2           UINT32_C(0x2a000000)

#define HVS5_DISPECTRL                      0x0000000cu
#define HVS5_DISPECTRL_DSP2_MUX             (UINT32_C(1) << 31)

#define HVS5_DISPDITHER                     0x00000014u
#define HVS5_DISPEOLN                       0x00000018u
#define HVS5_OUTPUT_MUX_MASK                UINT32_C(0xc0000000)
#define HVS5_OUTPUT_MUX_SHIFT               30u
#define HVS5_DSP3_MUX_MASK                  UINT32_C(0x000c0000)
#define HVS5_DSP3_MUX_SHIFT                 18u

#define HVS5_DISPLIST0                      0x00000020u
#define HVS5_DISPLACT0                      0x00000030u
#define HVS5_DISPCTRL0                      0x00000040u
#define HVS5_DISPBKGND0                     0x00000044u
#define HVS5_DISPSTAT0                      0x00000048u
#define HVS5_DISPBASE0                      0x0000004cu
#define HVS5_CHANNEL_STRIDE                 0x10u

#define HVS5_DISPCTRLX_ENABLE               (UINT32_C(1) << 31)
#define HVS5_DISPCTRLX_RESET                (UINT32_C(1) << 30)
#define HVS5_DISPCTRLX_WIDTH_SHIFT          16u
#define HVS5_DISPCTRLX_HEIGHT_SHIFT         0u
#define HVS5_DISPCTRLX_WIDTH_MAX            UINT32_C(8191)
#define HVS5_DISPCTRLX_HEIGHT_MAX           UINT32_C(8191)

#define HVS5_DISPBKGND_BCK2BCK              (UINT32_C(1) << 31)
#define HVS5_DISPBKGND_INTERLACE            (UINT32_C(1) << 30)
#define HVS5_DISPBKGND_GAMMA                (UINT32_C(1) << 29)
#define HVS5_DISPBKGND_FILL                 (UINT32_C(1) << 24)

#define HVS5_DISPSTATX_MODE_MASK            UINT32_C(0xc0000000)
#define HVS5_DISPSTATX_MODE_DISABLED        0u
#define HVS5_DISPSTATX_FULL                 (UINT32_C(1) << 29)
#define HVS5_DISPSTATX_EMPTY                (UINT32_C(1) << 28)

#define HVS5_DLIST_START                    0x00004000u
#define HVS5_DLIST_BYTES                    (BCM2711_HVS_DLIST_DWORDS * 4u)

#define HVS5_CTL0_END                       (UINT32_C(1) << 31)
#define HVS5_CTL0_VALID                     (UINT32_C(1) << 30)
#define HVS5_CTL0_SIZE_SHIFT                24u
#define HVS5_CTL0_SIZE_MASK                 UINT32_C(0x3f)
#define HVS5_CTL0_TILING_LINEAR             0u
#define HVS5_CTL0_ORDER_ARGB                UINT32_C(2)
#define HVS5_CTL0_ORDER_SHIFT               13u
#define HVS5_CTL0_ALPHA_EXPAND              (UINT32_C(1) << 12)
#define HVS5_CTL0_RGB_EXPAND                (UINT32_C(1) << 11)
#define HVS5_CTL0_UNITY                     (UINT32_C(1) << 15)
#define HVS5_CTL0_PIXEL_FORMAT_RGBA8888     UINT32_C(7)

#define HVS5_CTL2_ALPHA_MODE_MASK           UINT32_C(0xc0000000)
#define HVS5_CTL2_ALPHA_MODE_FIXED          (UINT32_C(1) << 30)
#define HVS5_CTL2_ALPHA_PREMULT             (UINT32_C(1) << 29)
#define HVS5_CTL2_ALPHA_SHIFT               4u
#define HVS5_CTL2_ALPHA_MASK                UINT32_C(0x0000fff0)

#define HVS5_POS2_WIDTH_SHIFT               0u
#define HVS5_POS2_HEIGHT_SHIFT              16u
#define HVS5_POS2_WIDTH_MAX                 UINT32_C(8191)
#define HVS5_POS2_HEIGHT_MAX                UINT32_C(8191)

#define HVS5_SRC_PITCH_MAX                  UINT32_C(0xffff)
#define HVS5_CONTEXT_WORD                   UINT32_C(0xc0c0c0c0)
#define HVS5_BACKGROUND_BLACK               0u
#define HVS5_FRAMEBUFFER_MAX_WIDTH          UINT32_C(4096)

#define HVS5_COB_BASE0                      UINT32_C(0xad806010)
#define HVS5_COB_BASE1                      UINT32_C(0x60003010)
#define HVS5_COB_BASE2                      UINT32_C(0x30000000)

struct hvs5_snapshot_s
{
  uint32_t global_control;
  uint32_t global_mux;
  uint32_t global_eoln;
  uint32_t global_dither;
  uint32_t channel_control;
  uint32_t channel_background;
  uint32_t channel_dlist;
  uint32_t cob_base[BCM2711_HVS_CHANNEL_COUNT];
};

static bool hvs_linked(const struct bcm2711_hvs_s *hvs)
{
  return hvs != NULL && hvs->identity == hvs && hvs->ready &&
         hvs->ops.read32 != NULL && hvs->ops.write32 != NULL &&
         hvs->ops.barrier != NULL && hvs->config.channel <
         BCM2711_HVS_CHANNEL_COUNT;
}

static bool hvs_dlist_slot_valid(uint32_t dlist_dword)
{
  return dlist_dword >= BCM2711_HVS_BOOTLOADER_DLIST_END &&
         dlist_dword <=
           BCM2711_HVS_DLIST_DWORDS - BCM2711_HVS_PLANE_DLIST_DWORDS;
}

static bool hvs_config_valid(const struct bcm2711_hvs_config_s *config)
{
  if (config == NULL || config->channel >= BCM2711_HVS_CHANNEL_COUNT)
    {
      return false;
    }
  switch (config->output)
    {
      case BCM2711_HVS_OUTPUT_0:
        return config->channel == 0u;
      case BCM2711_HVS_OUTPUT_1:
        return config->channel == 1u;
      case BCM2711_HVS_OUTPUT_3:
      case BCM2711_HVS_OUTPUT_4:
      case BCM2711_HVS_OUTPUT_5:
        return true;
      default:
        return false;
    }
}

static uint32_t hvs_channel_registers(uint32_t first, uint32_t channel)
{
  return first + channel * HVS5_CHANNEL_STRIDE;
}

static int hvs_read(struct bcm2711_hvs_s *hvs, uint32_t offset,
                    uint32_t *value)
{
  int ret;

  if (value == NULL)
    {
      return -EINVAL;
    }
  ret = hvs->ops.read32(hvs->ops.context, hvs->base, offset, value);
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

static int hvs_write(struct bcm2711_hvs_s *hvs, uint32_t offset,
                     uint32_t value)
{
  int ret = hvs->ops.write32(hvs->ops.context, hvs->base, offset, value);

  if (ret > 0)
    {
      ret = -EIO;
    }
  if (ret == 0)
    {
      hvs->ops.barrier(hvs->ops.context);
    }
  return ret;
}

static int hvs_write_verify(struct bcm2711_hvs_s *hvs, uint32_t offset,
                            uint32_t value)
{
  uint32_t actual;
  int ret = hvs_write(hvs, offset, value);

  if (ret == 0)
    {
      ret = hvs_read(hvs, offset, &actual);
    }
  return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;
}

static int hvs_fault(struct bcm2711_hvs_s *hvs, int error)
{
  hvs->fault = true;
  hvs->last_error = error;
  return error;
}

static int hvs_read_snapshot(struct bcm2711_hvs_s *hvs,
                             struct hvs5_snapshot_s *snapshot)
{
  uint32_t channel;
  uint32_t control;
  uint32_t status;
  int ret;

  for (channel = 0; channel < BCM2711_HVS_CHANNEL_COUNT; channel++)
    {
      ret = hvs_read(
        hvs, hvs_channel_registers(HVS5_DISPCTRL0, channel), &control);
      if (ret < 0)
        {
          return ret;
        }
      if ((control & (HVS5_DISPCTRLX_ENABLE | HVS5_DISPCTRLX_RESET)) != 0u)
        {
          return -EBUSY;
        }
      ret = hvs_read(
        hvs, hvs_channel_registers(HVS5_DISPSTAT0, channel), &status);
      if (ret < 0)
        {
          return ret;
        }
      if ((status & HVS5_DISPSTATX_MODE_MASK) !=
          HVS5_DISPSTATX_MODE_DISABLED)
        {
          return -EBUSY;
        }
    }

  ret = hvs_read(hvs, HVS5_DISPCTRL, &snapshot->global_control);
  if (ret == 0)
    {
      ret = hvs_read(hvs, HVS5_DISPECTRL, &snapshot->global_mux);
    }
  if (ret == 0)
    {
      ret = hvs_read(hvs, HVS5_DISPEOLN, &snapshot->global_eoln);
    }
  if (ret == 0)
    {
      ret = hvs_read(hvs, HVS5_DISPDITHER, &snapshot->global_dither);
    }
  if (ret == 0)
    {
      ret = hvs_read(
        hvs, hvs_channel_registers(HVS5_DISPCTRL0, hvs->config.channel),
        &snapshot->channel_control);
    }
  if (ret == 0)
    {
      ret = hvs_read(
        hvs, hvs_channel_registers(HVS5_DISPBKGND0, hvs->config.channel),
        &snapshot->channel_background);
    }
  if (ret == 0)
    {
      ret = hvs_read(
        hvs, hvs_channel_registers(HVS5_DISPLIST0, hvs->config.channel),
        &snapshot->channel_dlist);
    }
  for (channel = 0; ret == 0 && channel < BCM2711_HVS_CHANNEL_COUNT;
       channel++)
    {
      ret = hvs_read(
        hvs, hvs_channel_registers(HVS5_DISPBASE0, channel),
        &snapshot->cob_base[channel]);
    }
  return ret;
}

static void hvs_install_snapshot(struct bcm2711_hvs_s *hvs,
                                 const struct hvs5_snapshot_s *snapshot)
{
  hvs->saved_global_control = snapshot->global_control;
  hvs->saved_global_mux = snapshot->global_mux;
  hvs->saved_global_eoln = snapshot->global_eoln;
  hvs->saved_global_dither = snapshot->global_dither;
  hvs->saved_channel_control = snapshot->channel_control;
  hvs->saved_channel_background = snapshot->channel_background;
  hvs->saved_channel_dlist = snapshot->channel_dlist;
  memcpy(hvs->saved_cob_base, snapshot->cob_base,
         sizeof(hvs->saved_cob_base));
}

int bcm2711_hvs_validate_framebuffer(
  const struct bcm2711_hvs_config_s *config,
  const struct bcm2711_hvs_framebuffer_s *framebuffer)
{
  uint64_t span;

  if (framebuffer == NULL ||
      (framebuffer->format != BCM2711_HVS_FORMAT_XRGB8888 &&
       framebuffer->format != BCM2711_HVS_FORMAT_ARGB8888))
    {
      return -EINVAL;
    }
  if (framebuffer->width == 0u ||
      framebuffer->width > HVS5_FRAMEBUFFER_MAX_WIDTH ||
      framebuffer->height == 0u ||
      framebuffer->height > HVS5_DISPCTRLX_HEIGHT_MAX ||
      framebuffer->width > HVS5_POS2_WIDTH_MAX ||
      framebuffer->height > HVS5_POS2_HEIGHT_MAX ||
      framebuffer->width > UINT32_MAX / 4u ||
      framebuffer->stride < framebuffer->width * 4u ||
      framebuffer->stride > HVS5_SRC_PITCH_MAX ||
      (framebuffer->stride & 3u) != 0u ||
      (framebuffer->dma_address & 3u) != 0u)
    {
      return -EINVAL;
    }
  span = (uint64_t)framebuffer->stride * (framebuffer->height - 1u) +
         (uint64_t)framebuffer->width * 4u;
  if (span > UINT32_MAX ||
      (uint64_t)framebuffer->dma_address + span >
        (uint64_t)UINT32_MAX + 1u)
    {
      return -ERANGE;
    }
  if (config->channel >= BCM2711_HVS_CHANNEL_COUNT)
    {
      return -EINVAL;
    }
  return 0;
}

static void hvs_build_plane(uint32_t words[BCM2711_HVS_PLANE_DLIST_DWORDS],
                            const struct bcm2711_hvs_framebuffer_s *framebuffer)
{
  uint32_t control;
  uint32_t alpha_control;

  control = HVS5_CTL0_VALID |
            ((BCM2711_HVS_PLANE_WORDS & HVS5_CTL0_SIZE_MASK) <<
             HVS5_CTL0_SIZE_SHIFT) |
            (HVS5_CTL0_ORDER_ARGB << HVS5_CTL0_ORDER_SHIFT) |
            HVS5_CTL0_ALPHA_EXPAND | HVS5_CTL0_RGB_EXPAND |
            HVS5_CTL0_UNITY | HVS5_CTL0_PIXEL_FORMAT_RGBA8888 |
            HVS5_CTL0_TILING_LINEAR;
  alpha_control = (UINT32_C(0xfff) << HVS5_CTL2_ALPHA_SHIFT);
  if (framebuffer->format == BCM2711_HVS_FORMAT_ARGB8888)
    {
      alpha_control |= HVS5_CTL2_ALPHA_PREMULT;
    }
  else
    {
      alpha_control |= HVS5_CTL2_ALPHA_MODE_FIXED;
    }

  words[0] = control;
  words[1] = 0u;
  words[2] = alpha_control;
  words[3] = framebuffer->width | (framebuffer->height << 16);
  words[4] = HVS5_CONTEXT_WORD;
  words[5] = framebuffer->dma_address;
  words[6] = HVS5_CONTEXT_WORD;
  words[7] = framebuffer->stride;
  words[8] = HVS5_CTL0_END;
}

static int hvs_program_global(struct bcm2711_hvs_s *hvs, uint32_t control)
{
  static const uint32_t cob[BCM2711_HVS_CHANNEL_COUNT] =
  {
    HVS5_COB_BASE0, HVS5_COB_BASE1, HVS5_COB_BASE2
  };
  uint32_t channel;
  uint32_t eoln;
  uint32_t dither;
  int ret;

  ret = hvs_write_verify(hvs, HVS5_DISPECTRL,
                         hvs->saved_global_mux &
                         ~HVS5_DISPECTRL_DSP2_MUX);
  eoln = hvs->config.output == BCM2711_HVS_OUTPUT_4 ?
         hvs->config.channel : 3u;
  dither = hvs->config.output == BCM2711_HVS_OUTPUT_5 ?
           hvs->config.channel : 3u;
  if (ret == 0)
    {
      ret = hvs_write_verify(
        hvs, HVS5_DISPEOLN,
        (hvs->saved_global_eoln & ~HVS5_OUTPUT_MUX_MASK) |
        (eoln << HVS5_OUTPUT_MUX_SHIFT));
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(
        hvs, HVS5_DISPDITHER,
        (hvs->saved_global_dither & ~HVS5_OUTPUT_MUX_MASK) |
        (dither << HVS5_OUTPUT_MUX_SHIFT));
    }
  for (channel = 0; ret == 0 && channel < BCM2711_HVS_CHANNEL_COUNT;
       channel++)
    {
      ret = hvs_write_verify(
        hvs, hvs_channel_registers(HVS5_DISPBASE0, channel), cob[channel]);
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(hvs, HVS5_DISPCTRL, control);
    }
  return ret;
}

static int hvs_program_channel(
  struct bcm2711_hvs_s *hvs,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  const uint32_t words[BCM2711_HVS_PLANE_DLIST_DWORDS])
{
  uint32_t control_offset =
    hvs_channel_registers(HVS5_DISPCTRL0, hvs->config.channel);
  uint32_t background_offset =
    hvs_channel_registers(HVS5_DISPBKGND0, hvs->config.channel);
  uint32_t dlist_offset =
    hvs_channel_registers(HVS5_DISPLIST0, hvs->config.channel);
  uint32_t control = (framebuffer->width << HVS5_DISPCTRLX_WIDTH_SHIFT) |
                     (framebuffer->height << HVS5_DISPCTRLX_HEIGHT_SHIFT);
  uint32_t background = HVS5_BACKGROUND_BLACK;
  uint32_t index;
  int ret;

  ret = hvs_write_verify(hvs, control_offset, 0u);
  if (ret == 0)
    {
      ret = hvs_write(hvs, control_offset, HVS5_DISPCTRLX_RESET);
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(hvs, control_offset, 0u);
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(hvs, control_offset, control);
    }
  if (framebuffer->format == BCM2711_HVS_FORMAT_ARGB8888)
    {
      background |= HVS5_DISPBKGND_FILL;
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(hvs, background_offset, background);
    }
  for (index = 0; ret == 0 &&
       index < BCM2711_HVS_PLANE_DLIST_DWORDS; index++)
    {
      ret = hvs_write_verify(
        hvs, HVS5_DLIST_START + (hvs->config.dlist_dword + index) * 4u,
        words[index]);
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(hvs, dlist_offset, hvs->config.dlist_dword);
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(hvs, control_offset,
                             control | HVS5_DISPCTRLX_ENABLE);
    }
  return ret;
}

static int hvs_disable_channel(struct bcm2711_hvs_s *hvs)
{
  uint32_t control_offset =
    hvs_channel_registers(HVS5_DISPCTRL0, hvs->config.channel);
  uint32_t status_offset =
    hvs_channel_registers(HVS5_DISPSTAT0, hvs->config.channel);
  uint32_t control;
  uint32_t status;
  int ret;

  ret = hvs_read(hvs, control_offset, &control);
  if (ret == 0)
    {
      ret = hvs_write(hvs, control_offset, control | HVS5_DISPCTRLX_RESET);
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(hvs, control_offset,
                             control & ~(HVS5_DISPCTRLX_ENABLE |
                                         HVS5_DISPCTRLX_RESET));
    }
  if (ret == 0)
    {
      ret = hvs_read(hvs, status_offset, &status);
    }
  if (ret == 0 &&
      ((status & HVS5_DISPSTATX_MODE_MASK) !=
       HVS5_DISPSTATX_MODE_DISABLED ||
       (status & (HVS5_DISPSTATX_FULL | HVS5_DISPSTATX_EMPTY)) !=
       HVS5_DISPSTATX_EMPTY))
    {
      ret = -EUCLEAN;
    }
  return ret;
}

static int hvs_restore(struct bcm2711_hvs_s *hvs)
{
  uint32_t channel;
  int ret;

  ret = hvs_write_verify(
    hvs, hvs_channel_registers(HVS5_DISPBKGND0, hvs->config.channel),
    hvs->saved_channel_background);
  if (ret == 0)
    {
      ret = hvs_write_verify(
        hvs, hvs_channel_registers(HVS5_DISPLIST0, hvs->config.channel),
        hvs->saved_channel_dlist);
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(hvs, HVS5_DISPECTRL, hvs->saved_global_mux);
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(hvs, HVS5_DISPEOLN,
                             hvs->saved_global_eoln);
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(hvs, HVS5_DISPDITHER,
                             hvs->saved_global_dither);
    }
  for (channel = 0; ret == 0 && channel < BCM2711_HVS_CHANNEL_COUNT;
       channel++)
    {
      ret = hvs_write_verify(
        hvs, hvs_channel_registers(HVS5_DISPBASE0, channel),
        hvs->saved_cob_base[channel]);
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(
        hvs, hvs_channel_registers(HVS5_DISPCTRL0, hvs->config.channel),
        hvs->saved_channel_control);
    }
  if (ret == 0)
    {
      ret = hvs_write_verify(hvs, HVS5_DISPCTRL,
                             hvs->saved_global_control);
    }
  return ret;
}

int bcm2711_hvs_initialize(
  struct bcm2711_hvs_s *hvs, const struct bcm2711_hvs_ops_s *ops,
  uintptr_t base, const struct bcm2711_hvs_config_s *config)
{
  struct bcm2711_hvs_s local;

  if (hvs == NULL || ops == NULL || ops->read32 == NULL ||
      ops->write32 == NULL || ops->barrier == NULL || config == NULL ||
      base == 0u || (base & 3u) != 0u ||
      base > UINTPTR_MAX - (HVS5_DLIST_START + HVS5_DLIST_BYTES - 1u) ||
      !hvs_config_valid(config) ||
      !hvs_dlist_slot_valid(config->dlist_dword))
    {
      return -EINVAL;
    }
  if (hvs->identity != NULL)
    {
      return -EBUSY;
    }

  memset(&local, 0, sizeof(local));
  local.ops = *ops;
  local.config = *config;
  local.base = base;
  local.identity = hvs;
  local.ready = true;
  *hvs = local;
  return 0;
}

int bcm2711_hvs_start(struct bcm2711_hvs_s *hvs,
                      const struct bcm2711_hvs_framebuffer_s *framebuffer)
{
  uint32_t words[BCM2711_HVS_PLANE_DLIST_DWORDS];
  struct hvs5_snapshot_s snapshot;
  uint32_t global_control;
  int ret;

  if (!hvs_linked(hvs))
    {
      return -ENODEV;
    }
  if (hvs->fault)
    {
      return -EUCLEAN;
    }
  if (hvs->active)
    {
      return -EBUSY;
    }
  ret = bcm2711_hvs_validate_framebuffer(&hvs->config, framebuffer);
  if (ret < 0)
    {
      return ret;
    }
  ret = hvs_read_snapshot(hvs, &snapshot);
  if (ret < 0)
    {
      return ret;
    }

  hvs_install_snapshot(hvs, &snapshot);
  hvs->framebuffer = *framebuffer;
  hvs->active_dlist_dword = hvs->config.dlist_dword;
  hvs->flip_pending = false;
  hvs->flip_committed = false;
  hvs->active = true;
  hvs_build_plane(words, framebuffer);
  global_control = (snapshot.global_control &
                    ~(HVS5_DISPCTRL_INTERRUPT_MASK |
                      HVS5_DISPCTRL_PANIC_MASK |
                      HVS5_DSP3_MUX_MASK)) |
                   HVS5_DISPCTRL_PANIC_MODE2 | HVS5_DISPCTRL_ENABLE;
  global_control |= (hvs->config.output == BCM2711_HVS_OUTPUT_3 ?
                     hvs->config.channel : 3u) << HVS5_DSP3_MUX_SHIFT;

  ret = hvs_program_global(hvs, global_control);
  if (ret == 0)
    {
      ret = hvs_program_channel(hvs, framebuffer, words);
    }
  if (ret < 0)
    {
      return hvs_fault(hvs, ret);
    }
  hvs->last_error = 0;
  return 0;
}

int bcm2711_hvs_prepare_flip(
  struct bcm2711_hvs_s *hvs,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  uint32_t dlist_dword)
{
  uint32_t words[BCM2711_HVS_PLANE_DLIST_DWORDS];
  uint32_t current;
  uint32_t index;
  int ret;

  if (!hvs_linked(hvs))
    {
      return -ENODEV;
    }
  if (hvs->fault)
    {
      return -EUCLEAN;
    }
  if (!hvs->active || hvs->flip_pending)
    {
      return -EBUSY;
    }
  if (!hvs_dlist_slot_valid(dlist_dword) ||
      (dlist_dword < hvs->active_dlist_dword +
                       BCM2711_HVS_PLANE_DLIST_DWORDS &&
       hvs->active_dlist_dword <
         dlist_dword + BCM2711_HVS_PLANE_DLIST_DWORDS))
    {
      return -EINVAL;
    }
  ret = bcm2711_hvs_validate_framebuffer(&hvs->config, framebuffer);
  if (ret < 0)
    {
      return ret;
    }
  if (framebuffer->width != hvs->framebuffer.width ||
      framebuffer->height != hvs->framebuffer.height ||
      framebuffer->stride != hvs->framebuffer.stride ||
      framebuffer->format != hvs->framebuffer.format)
    {
      return -EINVAL;
    }

  ret = hvs_read(
    hvs, hvs_channel_registers(HVS5_DISPLIST0, hvs->config.channel),
    &current);
  if (ret < 0)
    {
      return hvs_fault(hvs, ret);
    }
  if (current != hvs->active_dlist_dword)
    {
      return hvs_fault(hvs, -EUCLEAN);
    }

  hvs_build_plane(words, framebuffer);
  for (index = 0; ret == 0 &&
       index < BCM2711_HVS_PLANE_DLIST_DWORDS; index++)
    {
      ret = hvs_write_verify(
        hvs, HVS5_DLIST_START + (dlist_dword + index) * 4u,
        words[index]);
    }
  if (ret < 0)
    {
      return ret;
    }
  hvs->flip_framebuffer = *framebuffer;
  hvs->flip_from_dlist_dword = hvs->active_dlist_dword;
  hvs->flip_to_dlist_dword = dlist_dword;
  hvs->flip_pending = true;
  hvs->last_error = 0;
  return 0;
}

int bcm2711_hvs_commit_flip(struct bcm2711_hvs_s *hvs)
{
  uint32_t offset;
  uint32_t expected;
  int ret;

  if (!hvs_linked(hvs))
    {
      return -ENODEV;
    }
  if (hvs->fault)
    {
      return -EUCLEAN;
    }
  if (!hvs->active || !hvs->flip_pending || hvs->flip_committed)
    {
      return hvs->active && hvs->flip_pending ? -EBUSY : -EINVAL;
    }

  offset = hvs_channel_registers(HVS5_DISPLIST0, hvs->config.channel);
  ret = hvs_read(hvs, offset, &expected);
  if (ret < 0)
    {
      return hvs_fault(hvs, ret);
    }
  if (expected != hvs->flip_from_dlist_dword)
    {
      return hvs_fault(hvs, -EUCLEAN);
    }

  /* Once the write starts its bus effect is uncertain on error. Keep the
   * flip committed so abort cannot authorise reclaiming the old buffer. */
  hvs->flip_committed = true;
  ret = hvs_write_verify(hvs, offset, hvs->flip_to_dlist_dword);
  if (ret < 0)
    {
      return hvs_fault(hvs, ret);
    }
  hvs->last_error = 0;
  return 0;
}

int bcm2711_hvs_complete_flip(struct bcm2711_hvs_s *hvs)
{
  uint32_t active;
  int ret;

  if (!hvs_linked(hvs))
    {
      return -ENODEV;
    }
  if (hvs->fault)
    {
      return -EUCLEAN;
    }
  if (!hvs->active || !hvs->flip_pending || !hvs->flip_committed)
    {
      return -EINVAL;
    }
  ret = hvs_read(
    hvs, hvs_channel_registers(HVS5_DISPLACT0, hvs->config.channel),
    &active);
  if (ret < 0)
    {
      return hvs_fault(hvs, ret);
    }
  if (active != hvs->flip_to_dlist_dword)
    {
      return -EAGAIN;
    }
  hvs->framebuffer = hvs->flip_framebuffer;
  hvs->active_dlist_dword = hvs->flip_to_dlist_dword;
  hvs->flip_sequence++;
  hvs->flip_pending = false;
  hvs->flip_committed = false;
  hvs->last_error = 0;
  return 0;
}

int bcm2711_hvs_abort_flip(struct bcm2711_hvs_s *hvs)
{
  if (!hvs_linked(hvs))
    {
      return -ENODEV;
    }
  if (hvs->fault)
    {
      return -EUCLEAN;
    }
  if (!hvs->flip_pending)
    {
      return -EINVAL;
    }
  if (hvs->flip_committed)
    {
      return -EBUSY;
    }
  hvs->flip_pending = false;
  hvs->last_error = 0;
  return 0;
}

int bcm2711_hvs_stop(struct bcm2711_hvs_s *hvs)
{
  int ret;

  if (!hvs_linked(hvs) || !hvs->active)
    {
      return -ENODEV;
    }
  if (hvs->fault)
    {
      return -EUCLEAN;
    }

  ret = hvs_disable_channel(hvs);
  if (ret == 0)
    {
      ret = hvs_restore(hvs);
    }
  if (ret < 0)
    {
      return hvs_fault(hvs, ret);
    }
  hvs->active = false;
  hvs->flip_pending = false;
  hvs->flip_committed = false;
  hvs->last_error = 0;
  return 0;
}

int bcm2711_hvs_recover_close(struct bcm2711_hvs_s *hvs)
{
  int ret;

  if (!hvs_linked(hvs))
    {
      return -ENODEV;
    }
  if (!hvs->fault)
    {
      return hvs->active ? bcm2711_hvs_stop(hvs) : 0;
    }

  ret = hvs_disable_channel(hvs);
  if (ret == 0)
    {
      ret = hvs_restore(hvs);
    }
  if (ret < 0)
    {
      return hvs_fault(hvs, ret);
    }
  hvs->active = false;
  hvs->flip_pending = false;
  hvs->flip_committed = false;
  hvs->fault = false;
  hvs->last_error = 0;
  return 0;
}

int bcm2711_hvs_uninitialize(struct bcm2711_hvs_s *hvs)
{
  if (!hvs_linked(hvs))
    {
      return -ENODEV;
    }
  if (hvs->active)
    {
      return -EBUSY;
    }
  if (hvs->fault)
    {
      return -EUCLEAN;
    }
  memset(hvs, 0, sizeof(*hvs));
  return 0;
}

int bcm2711_hvs_get_status(const struct bcm2711_hvs_s *hvs,
                           struct bcm2711_hvs_status_s *status)
{
  if (!hvs_linked(hvs) || status == NULL)
    {
      return -EINVAL;
    }
  memset(status, 0, sizeof(*status));
  status->channel = hvs->config.channel;
  status->dlist_dword = hvs->config.dlist_dword;
  status->active_dlist_dword = hvs->active_dlist_dword;
  status->dma_address = hvs->framebuffer.dma_address;
  status->width = hvs->framebuffer.width;
  status->height = hvs->framebuffer.height;
  status->stride = hvs->framebuffer.stride;
  status->format = hvs->framebuffer.format;
  status->flip_sequence = hvs->flip_sequence;
  status->last_error = hvs->last_error;
  status->ready = hvs->ready;
  status->active = hvs->active;
  status->fault = hvs->fault;
  status->flip_pending = hvs->flip_pending;
  status->flip_committed = hvs->flip_committed;
  return 0;
}
