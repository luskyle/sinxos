/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hvs.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_clock.h"
#include "raspi4b_hvs.h"

#define HVS_NATIVE_BASE UINT32_C(0xfe400000)
#define HVS_NATIVE_SIZE UINT32_C(0x8000)
#define HVS_IRQ 129u

static bool hvs_session_valid(const struct raspi4b_hvs_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->base == HVS_NATIVE_BASE &&
         session->size == HVS_NATIVE_SIZE &&
         session->irq == HVS_IRQ &&
         session->core_clock == RASPI4B_HVS_CORE_CLOCK;
}

static bool hvs_native_offset(uint32_t offset)
{
  if ((offset & 3u) != 0u || offset >= HVS_NATIVE_SIZE)
    {
      return false;
    }
  if (offset >= UINT32_C(0x4000))
    {
      return true;
    }
  switch (offset)
    {
      case 0x00u:
      case 0x0cu:
      case 0x14u:
      case 0x18u:
      case 0x20u:
      case 0x24u:
      case 0x28u:
      case 0x30u:
      case 0x34u:
      case 0x38u:
      case 0x40u:
      case 0x44u:
      case 0x48u:
      case 0x4cu:
      case 0x50u:
      case 0x54u:
      case 0x58u:
      case 0x5cu:
      case 0x60u:
      case 0x64u:
      case 0x68u:
      case 0x6cu:
        return true;

      default:
        return false;
    }
}

static int hvs_native_read32(void *context, uintptr_t base, uint32_t offset,
                             uint32_t *value)
{
  struct raspi4b_hvs_s *session = context;
  uint32_t result;

  if (!hvs_session_valid(session) || value == NULL || base != session->base ||
      !hvs_native_offset(offset))
    {
      return -EINVAL;
    }
  result = getreg32(session->base + offset);
  if (result == UINT32_MAX)
    {
      return -EIO;
    }
  *value = result;
  return 0;
}

static int hvs_native_write32(void *context, uintptr_t base, uint32_t offset,
                              uint32_t value)
{
  struct raspi4b_hvs_s *session = context;

  if (!hvs_session_valid(session) || base != session->base ||
      !hvs_native_offset(offset))
    {
      return -EINVAL;
    }
  putreg32(value, session->base + offset);
  return 0;
}

static void hvs_native_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static const struct bcm2711_hvs_ops_s g_hvs_native_ops =
{
  .read32 = hvs_native_read32,
  .write32 = hvs_native_write32,
  .barrier = hvs_native_barrier,
  .context = NULL
};

static int hvs_fault(struct raspi4b_hvs_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
}

int raspi4b_hvs_bind(struct raspi4b_hvs_s *session,
                     const struct raspi4b_hvs_resources_s *resources,
                     const struct firmware_clock_s *firmware_clock,
                     enum bcm2711_hvs_output_e output,
                     uint32_t channel, uint32_t dlist_dword)
{
  struct bcm2711_hvs_ops_s ops = g_hvs_native_ops;
  struct bcm2711_hvs_config_s config;
  int ret;

  if (session == NULL || resources == NULL || firmware_clock == NULL)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }
  if (!resources->present || !resources->active ||
      resources->base != HVS_NATIVE_BASE ||
      resources->size != HVS_NATIVE_SIZE || resources->irq != HVS_IRQ ||
      resources->core_clock != RASPI4B_HVS_CORE_CLOCK)
    {
      return -ENODEV;
    }

  memset(session, 0, sizeof(*session));
  session->firmware_clock = *firmware_clock;
  session->base = resources->base;
  session->size = resources->size;
  session->irq = resources->irq;
  session->core_clock = resources->core_clock;
  config.channel = channel;
  config.dlist_dword = dlist_dword;
  config.output = output;
  ops.context = session;
  ret = bcm2711_hvs_initialize(&session->controller, &ops,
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

int raspi4b_hvs_initialize(struct raspi4b_hvs_s *session,
                           enum bcm2711_hvs_output_e output,
                           uint32_t channel, uint32_t dlist_dword)
{
  struct raspi4b_hvs_resources_s resources;
  struct firmware_clock_s firmware_clock;
  int ret;

  if (session == NULL)
    {
      return -EINVAL;
    }
  ret = raspi4b_hvs_resources_parse(fdt_get(), fdt_get_size(),
                                    &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (!resources.present || !resources.active)
    {
      return -ENODEV;
    }
  ret = raspi4b_clock_firmware_provider(&firmware_clock);
  if (ret < 0)
    {
      return ret;
    }
  return raspi4b_hvs_bind(session, &resources, &firmware_clock,
                          output, channel, dlist_dword);
}

int raspi4b_hvs_start(struct raspi4b_hvs_s *session,
                      const struct bcm2711_hvs_framebuffer_s *framebuffer)
{
  int ret;

  if (!hvs_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault)
    {
      return -EUCLEAN;
    }
  if (session->controller.active || session->clock_initialized ||
      session->clock_acquired)
    {
      return -EBUSY;
    }
  ret = bcm2711_hvs_validate_framebuffer(&session->controller.config,
                                         framebuffer);
  if (ret < 0)
    {
      return ret;
    }

  ret = firmware_clock_state_session_initialize(
    &session->clock_session, &session->firmware_clock,
    session->core_clock);
  if (ret < 0)
    {
      return hvs_fault(session, ret);
    }
  session->clock_initialized = true;
  ret = firmware_clock_state_session_acquire(&session->clock_session);
  if (ret < 0)
    {
      return hvs_fault(session, ret);
    }
  session->clock_acquired = true;
  ret = firmware_clock_state_session_set(&session->clock_session, true);
  if (ret < 0)
    {
      return hvs_fault(session, ret);
    }
  ret = bcm2711_hvs_start(&session->controller, framebuffer);
  if (ret < 0)
    {
      return hvs_fault(session, ret);
    }
  session->last_error = 0;
  return 0;
}

static int hvs_flip_session_ready(struct raspi4b_hvs_s *session)
{
  if (!hvs_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault)
    {
      return -EUCLEAN;
    }
  if (!session->controller.active || !session->clock_acquired)
    {
      return -EBUSY;
    }
  return 0;
}

int raspi4b_hvs_prepare_flip(
  struct raspi4b_hvs_s *session,
  const struct bcm2711_hvs_framebuffer_s *framebuffer,
  uint32_t dlist_dword)
{
  int ret = hvs_flip_session_ready(session);

  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2711_hvs_prepare_flip(&session->controller, framebuffer,
                                 dlist_dword);
  if (ret < 0)
    {
      if (session->controller.fault)
        {
          return hvs_fault(session, session->controller.last_error);
        }
      return ret;
    }
  session->last_error = 0;
  return 0;
}

int raspi4b_hvs_commit_flip(struct raspi4b_hvs_s *session)
{
  int ret = hvs_flip_session_ready(session);

  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2711_hvs_commit_flip(&session->controller);
  if (ret < 0)
    {
      if (session->controller.fault)
        {
          return hvs_fault(session, session->controller.last_error);
        }
      return ret;
    }
  session->last_error = 0;
  return 0;
}

int raspi4b_hvs_complete_flip(struct raspi4b_hvs_s *session)
{
  int ret = hvs_flip_session_ready(session);

  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2711_hvs_complete_flip(&session->controller);
  if (ret < 0 && ret != -EAGAIN)
    {
      return session->controller.fault ?
             hvs_fault(session, session->controller.last_error) : ret;
    }
  if (ret == 0)
    {
      session->last_error = 0;
    }
  return ret;
}

int raspi4b_hvs_abort_flip(struct raspi4b_hvs_s *session)
{
  int ret = hvs_flip_session_ready(session);

  if (ret < 0)
    {
      return ret;
    }
  ret = bcm2711_hvs_abort_flip(&session->controller);
  if (ret == 0)
    {
      session->last_error = 0;
    }
  return ret;
}

int raspi4b_hvs_stop(struct raspi4b_hvs_s *session)
{
  int ret;

  if (!hvs_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault)
    {
      return -EUCLEAN;
    }
  if (!session->controller.active)
    {
      return -ENODEV;
    }

  ret = bcm2711_hvs_stop(&session->controller);
  if (ret == 0)
    {
      ret = firmware_clock_state_session_restore(&session->clock_session);
    }
  if (ret < 0)
    {
      return hvs_fault(session, ret);
    }
  session->clock_acquired = false;
  session->clock_initialized = false;
  memset(&session->clock_session, 0, sizeof(session->clock_session));
  session->last_error = 0;
  return 0;
}

int raspi4b_hvs_recover_close(struct raspi4b_hvs_s *session)
{
  int ret;

  if (!hvs_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!session->fault && !session->controller.fault)
    {
      return session->controller.active ? raspi4b_hvs_stop(session) : 0;
    }

  if (session->controller.active || session->controller.fault)
    {
      ret = bcm2711_hvs_recover_close(&session->controller);
      if (ret < 0)
        {
          return hvs_fault(session, ret);
        }
    }
  if (session->clock_acquired)
    {
      ret = firmware_clock_state_session_recover_close(
        &session->clock_session);
      if (ret < 0)
        {
          return hvs_fault(session, ret);
        }
    }
  session->clock_acquired = false;
  session->clock_initialized = false;
  memset(&session->clock_session, 0, sizeof(session->clock_session));
  session->fault = false;
  session->controller.fault = false;
  session->last_error = 0;
  return 0;
}

int raspi4b_hvs_close(struct raspi4b_hvs_s *session)
{
  int ret;

  if (!hvs_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault)
    {
      return -EUCLEAN;
    }
  if (session->controller.active)
    {
      ret = raspi4b_hvs_stop(session);
      if (ret < 0)
        {
          return ret;
        }
    }
  if (session->clock_initialized || session->clock_acquired)
    {
      return -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}
