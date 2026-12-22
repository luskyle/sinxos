/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_pixelvalve.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_pixelvalve.h"

struct pixelvalve_board_profile_s
{
  uintptr_t base;
  unsigned int irq;
  uint8_t hvs_output;
  uint8_t hvs_channels;
  uint16_t fifo_depth;
  uint8_t pixels_per_clock;
  enum bcm2711_pixelvalve_variant_e variant;
};

static const struct pixelvalve_board_profile_s g_pv_profiles[5] =
{
  { UINT32_C(0xfe206000), 141u, 0u, 0x01u, 64u, 1u,
    BCM2711_PIXELVALVE_DSI0 },
  { UINT32_C(0xfe207000), 142u, 3u, 0x07u, 64u, 1u,
    BCM2711_PIXELVALVE_DSI1 },
  { UINT32_C(0xfe20a000), 133u, 4u, 0x07u, 256u, 2u,
    BCM2711_PIXELVALVE_HDMI0 },
  { UINT32_C(0xfec12000), 138u, 1u, 0x02u, 64u, 1u,
    BCM2711_PIXELVALVE_VEC },
  { UINT32_C(0xfe216000), 142u, 5u, 0x07u, 64u, 2u,
    BCM2711_PIXELVALVE_HDMI1 }
};

static bool pv_session_valid(const struct raspi4b_pixelvalve_s *session)
{
  const struct pixelvalve_board_profile_s *profile;

  if (session == NULL || session->identity != session || !session->ready ||
      session->port >= 5u)
    {
      return false;
    }
  profile = &g_pv_profiles[session->port];
  return session->base == profile->base && session->size == 0x100u &&
         session->irq == profile->irq &&
         session->hvs_output == profile->hvs_output &&
         session->hvs_channels == profile->hvs_channels &&
         session->fifo_depth == profile->fifo_depth &&
         session->pixels_per_clock == profile->pixels_per_clock &&
         session->controller.config.variant == profile->variant;
}

static bool pv_native_offset(uint32_t offset)
{
  switch (offset)
    {
      case 0x00u:
      case 0x04u:
      case 0x08u:
      case 0x0cu:
      case 0x10u:
      case 0x14u:
      case 0x18u:
      case 0x1cu:
      case 0x20u:
      case 0x24u:
      case 0x28u:
      case 0x30u:
      case 0x34u:
        return true;

      default:
        return false;
    }
}

static int pv_native_read32(void *context, uintptr_t base, uint32_t offset,
                            uint32_t *value)
{
  struct raspi4b_pixelvalve_s *session = context;
  uint32_t result;

  if (!pv_session_valid(session) || value == NULL || base != session->base ||
      !pv_native_offset(offset))
    {
      return -EINVAL;
    }
  result = getreg32(base + offset);
  if (result == UINT32_MAX)
    {
      return -EIO;
    }
  *value = result;
  return 0;
}

static int pv_native_write32(void *context, uintptr_t base, uint32_t offset,
                             uint32_t value)
{
  struct raspi4b_pixelvalve_s *session = context;

  if (!pv_session_valid(session) || base != session->base ||
      !pv_native_offset(offset))
    {
      return -EINVAL;
    }
  putreg32(value, base + offset);
  return 0;
}

static void pv_native_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static int pv_native_delay(void *context, unsigned int microseconds)
{
  (void)context;
  if (microseconds == 0u)
    {
      return -EINVAL;
    }
  up_udelay(microseconds);
  return 0;
}

static const struct bcm2711_pixelvalve_ops_s g_pv_native_ops =
{
  .read32 = pv_native_read32,
  .write32 = pv_native_write32,
  .barrier = pv_native_barrier,
  .delay_us = pv_native_delay,
  .context = NULL
};

int raspi4b_pixelvalve_bind(
  struct raspi4b_pixelvalve_s *session,
  const struct raspi4b_pixelvalve_resources_s *resources,
  unsigned int port, bool double_clock)
{
  const struct raspi4b_pixelvalve_resource_s *resource;
  const struct pixelvalve_board_profile_s *profile;
  struct bcm2711_pixelvalve_ops_s ops = g_pv_native_ops;
  struct bcm2711_pixelvalve_config_s config;
  int ret;

  if (session == NULL || resources == NULL || port >= 5u)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }
  resource = &resources->port[port];
  profile = &g_pv_profiles[port];
  if (!resource->present || !resource->active ||
      resource->base != profile->base || resource->size != 0x100u ||
      resource->irq != profile->irq ||
      resource->hvs_output != profile->hvs_output ||
      resource->hvs_channels != profile->hvs_channels ||
      resource->fifo_depth != profile->fifo_depth ||
      resource->pixels_per_clock != profile->pixels_per_clock)
    {
      return -ENODEV;
    }

  memset(session, 0, sizeof(*session));
  session->base = resource->base;
  session->size = resource->size;
  session->irq = resource->irq;
  session->port = (uint8_t)port;
  session->hvs_output = resource->hvs_output;
  session->hvs_channels = resource->hvs_channels;
  session->fifo_depth = resource->fifo_depth;
  session->pixels_per_clock = resource->pixels_per_clock;
  config.variant = profile->variant;
  config.double_clock = double_clock;
  ops.context = session;
  ret = bcm2711_pixelvalve_initialize(&session->controller, &ops,
                                      session->base, &config);
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
      return ret;
    }
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi4b_pixelvalve_initialize(
  struct raspi4b_pixelvalve_s *session, unsigned int port,
  bool double_clock)
{
  struct raspi4b_pixelvalve_resources_s resources;
  int ret;

  if (session == NULL || port >= 5u)
    {
      return -EINVAL;
    }
  ret = raspi4b_pixelvalve_resources_parse(fdt_get(), fdt_get_size(),
                                           &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (!resources.port[port].present || !resources.port[port].active)
    {
      return -ENODEV;
    }
  return raspi4b_pixelvalve_bind(session, &resources, port, double_clock);
}

int raspi4b_pixelvalve_start(
  struct raspi4b_pixelvalve_s *session,
  const struct bcm2711_pixelvalve_timing_s *timing)
{
  if (!pv_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  return bcm2711_pixelvalve_start(&session->controller, timing);
}

int raspi4b_pixelvalve_stop(struct raspi4b_pixelvalve_s *session)
{
  if (!pv_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  return bcm2711_pixelvalve_stop(&session->controller);
}

int raspi4b_pixelvalve_recover_close(
  struct raspi4b_pixelvalve_s *session)
{
  if (!pv_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  return bcm2711_pixelvalve_recover_close(&session->controller);
}

int raspi4b_pixelvalve_close(struct raspi4b_pixelvalve_s *session)
{
  int ret;

  if (!pv_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->controller.active)
    {
      ret = bcm2711_pixelvalve_stop(&session->controller);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (session->controller.fault)
    {
      return -EUCLEAN;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
