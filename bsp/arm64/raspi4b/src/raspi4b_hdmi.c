/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/arch/arch.h"
#include "sinxos/arch/arm64/arm64_arch.h"
#include "sinxos/arch/irq.h"
#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "drivers/gpu/bcm2711_hdmi_timing.h"
#include "drivers/gpu/bcm2711_hdmi_ddc.h"
#include "drivers/gpu/bcm2711_hdmi_audio.h"
#include "drivers/gpu/bcm2711_hdmi_cec.h"
#include "drivers/video/raspberrypi_edid.h"

#include "raspi4b_clock.h"
#include "raspi4b_hdmi.h"
#include "raspi4b_hdmi_clocks.h"

#define HDMI_CORE_REV 0x000u
#define HDMI_HOTPLUG  0x1a8u
#define HDMI_DVP_CTL  0x000u
#define HDMI_CLOCK_STOP 0x0bcu
#define HDMI_DDC_AUTO_RELEASE (UINT32_C(1) << 1)
#define HDMI_DDC_BSC_WINDOW BCM2711_HDMI_WINDOW_COUNT
#define HDMI_DDC_AUTO_WINDOW (BCM2711_HDMI_WINDOW_COUNT + 1u)

static bool hdmi_session_valid(const struct raspi4b_hdmi_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->port < RASPI4B_HDMI_COUNT &&
         session->controller.identity == &session->controller &&
         session->controller.ready;
}

#if defined(CONFIG_BCM2711_HDMI_AUDIO)
static int hdmi_audio_read(void *context, uint32_t offset, uint32_t *value);
static int hdmi_audio_write(void *context, uint32_t offset, uint32_t value);
static int hdmi_audio_packet_read(void *context, uint32_t offset,
                                  uint32_t *value);
static int hdmi_audio_packet_write(void *context, uint32_t offset,
                                   uint32_t value);
static void hdmi_audio_barrier(void *context);
#endif
#if defined(CONFIG_BCM2711_HDMI_CEC) && defined(CONFIG_RASPI4B_HDMI_CEC)
static int hdmi_cec_read_cec(void *context, uint32_t offset,
                             uint32_t *value);
static int hdmi_cec_write_cec(void *context, uint32_t offset,
                              uint32_t value);
static void hdmi_cec_barrier(void *context);
#endif
static int hdmi_native_read32(void *context, unsigned int window,
                              uintptr_t base, uint32_t offset,
                              uint32_t *value);
static int hdmi_native_write32(void *context, unsigned int window,
                               uintptr_t base, uint32_t offset,
                               uint32_t value);
static void hdmi_native_barrier(void *context);
static int hdmi_fault(struct raspi4b_hdmi_s *session, int error);
static int hdmi_clock_open(struct raspi4b_hdmi_s *session);
static int hdmi_clock_close(struct raspi4b_hdmi_s *session);

static bool hdmi_cec_window_allowed(unsigned int window, uint32_t offset,
                                    bool write)
{
#if defined(CONFIG_BCM2711_HDMI_CEC) && defined(CONFIG_RASPI4B_HDMI_CEC)
  if (window == BCM2711_HDMI_WINDOW_CEC)
    {
      (void)write;
      return offset == 0x010u || offset == 0x014u || offset == 0x018u ||
             offset == 0x01cu || offset == 0x020u || offset == 0x028u ||
             offset == 0x02cu || offset == 0x030u || offset == 0x034u ||
             offset == 0x038u || offset == 0x03cu || offset == 0x040u ||
             offset == 0x044u;
    }
#else
  (void)window;
  (void)offset;
  (void)write;
#endif
  return false;
}

#if defined(CONFIG_BCM2711_HDMI_AUDIO)
static struct bcm2711_hdmi_audio_ops_s
hdmi_audio_session_ops(struct raspi4b_hdmi_s *session)
{
  struct bcm2711_hdmi_audio_ops_s ops =
  {
    hdmi_audio_read, hdmi_audio_write, hdmi_audio_barrier, session,
    hdmi_audio_packet_read, hdmi_audio_packet_write
  };

  return ops;
}
#endif

#if defined(CONFIG_BCM2711_HDMI_CEC) && defined(CONFIG_RASPI4B_HDMI_CEC)
static int hdmi_cec_read(struct raspi4b_hdmi_s *session,
                         unsigned int window, uint32_t offset,
                         uint32_t *value)
{
  return hdmi_native_read32(session, window, session->base[window], offset,
                            value);
}

static int hdmi_cec_write(struct raspi4b_hdmi_s *session,
                          unsigned int window, uint32_t offset,
                          uint32_t value)
{
  return hdmi_native_write32(session, window, session->base[window], offset,
                             value);
}

static int hdmi_cec_read_cec(void *context, uint32_t offset,
                             uint32_t *value)
{
  return hdmi_cec_read(context, BCM2711_HDMI_WINDOW_CEC, offset, value);
}

static int hdmi_cec_write_cec(void *context, uint32_t offset,
                              uint32_t value)
{
  return hdmi_cec_write(context, BCM2711_HDMI_WINDOW_CEC, offset, value);
}



static void hdmi_cec_barrier(void *context)
{
  hdmi_native_barrier(context);
}

static int hdmi_cec_guard(const struct raspi4b_hdmi_s *session)
{
  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  return session->fault || session->controller.fault || session->cec.fault ?
         -EUCLEAN : 0;
}

static int hdmi_cec_open(struct raspi4b_hdmi_s *session)
{
  int ret;

  if (session->clock_initialized || session->clock_acquired)
    {
      return 0;
    }
  ret = hdmi_clock_open(session);
  return ret;
}

static int hdmi_cec_finish(struct raspi4b_hdmi_s *session, int result)
{
  if (session->cec.fault)
    {
      return hdmi_fault(session,
                        result < 0 ? result : session->cec.last_error);
    }
  if (!session->cec.enabled && !session->cec.snapshot_valid)
    {
      int cleanup = hdmi_clock_close(session);
      if (cleanup < 0)
        {
          return hdmi_fault(session, cleanup);
        }
    }
  session->last_error = result < 0 ? result : 0;
  return result;
}
#endif

static bool hdmi_phy_offset_allowed(uint32_t offset)
{
  switch (offset)
    {
      case 0x000u:
      case 0x004u:
      case 0x008u:
      case 0x00cu:
      case 0x010u:
      case 0x014u:
      case 0x01cu:
      case 0x020u:
      case 0x028u:
      case 0x034u:
      case 0x044u:
      case 0x04cu:
      case 0x050u:
      case 0x054u:
      case 0x05cu:
        return true;

      default:
        return false;
    }
}

static bool hdmi_rm_offset_allowed(uint32_t offset)
{
  return offset == 0x000u || offset == 0x018u || offset == 0x01cu;
}

static bool hdmi_ddc_bsc_offset_allowed(uint32_t offset)
{
  switch (offset)
    {
      case 0x000u:
      case 0x004u:
      case 0x008u:
      case 0x00cu:
      case 0x010u:
      case 0x014u:
      case 0x018u:
      case 0x01cu:
      case 0x020u:
      case 0x024u:
      case 0x028u:
      case 0x02cu:
      case 0x030u:
      case 0x034u:
      case 0x038u:
      case 0x03cu:
      case 0x040u:
      case 0x044u:
      case 0x048u:
      case 0x04cu:
      case 0x050u:
        return true;

      default:
        return false;
    }
}

static bool hdmi_ddc_auto_offset_allowed(uint32_t offset)
{
  return offset == 0x26cu;
}

static unsigned int hdmi_ddc_window(uint32_t offset)
{
  return offset == 0x26cu ? HDMI_DDC_AUTO_WINDOW : HDMI_DDC_BSC_WINDOW;
}

static bool hdmi_audio_offset_allowed(uint32_t offset)
{
  switch (offset)
    {
      case BCM2711_HDMI_AUDIO_MAI_CTL_HDMI0:
      case BCM2711_HDMI_AUDIO_MAI_THR_HDMI0:
      case BCM2711_HDMI_AUDIO_MAI_FMT_HDMI0:
      case BCM2711_HDMI_AUDIO_MAI_SMP_HDMI0:
      case BCM2711_HDMI_AUDIO_MAI_CTL_HDMI1:
      case BCM2711_HDMI_AUDIO_MAI_THR_HDMI1:
      case BCM2711_HDMI_AUDIO_MAI_FMT_HDMI1:
      case BCM2711_HDMI_AUDIO_MAI_SMP_HDMI1:
      case BCM2711_HDMI_AUDIO_CHANNEL_MAP:
      case BCM2711_HDMI_AUDIO_MAI_CONFIG:
      case BCM2711_HDMI_AUDIO_PACKET_CONFIG:
      case BCM2711_HDMI_AUDIO_CRP_CFG:
      case BCM2711_HDMI_AUDIO_CTS0:
      case BCM2711_HDMI_AUDIO_CTS1:
      case BCM2711_HDMI_AUDIO_RAM_PACKET_CONFIG:
      case BCM2711_HDMI_AUDIO_RAM_PACKET_STATUS:
        return true;

      default:
        return false;
    }
}

static int hdmi_native_read32(void *context, unsigned int window,
                              uintptr_t base, uint32_t offset, uint32_t *value)
{
  struct raspi4b_hdmi_s *session = context;
  uint32_t result;

  bool allowed = window == BCM2711_HDMI_WINDOW_HDMI &&
                 (offset == HDMI_CORE_REV || offset == HDMI_HOTPLUG);

  allowed = allowed ||
    (window == BCM2711_HDMI_WINDOW_HD && offset == HDMI_DVP_CTL) ||
    (window == BCM2711_HDMI_WINDOW_DVP && offset == HDMI_CLOCK_STOP) ||
    (window == BCM2711_HDMI_WINDOW_PHY && hdmi_phy_offset_allowed(offset)) ||
    (window == BCM2711_HDMI_WINDOW_RM && hdmi_rm_offset_allowed(offset)) ||
    (window == hdmi_ddc_window(offset) &&
     (window == HDMI_DDC_AUTO_WINDOW ?
      hdmi_ddc_auto_offset_allowed(offset) :
      hdmi_ddc_bsc_offset_allowed(offset))) ||
    (window == BCM2711_HDMI_WINDOW_HD &&
     (offset == BCM2711_HDMI_TIMING_SCHEDULER ||
      offset == BCM2711_HDMI_TIMING_HORZA ||
      offset == BCM2711_HDMI_TIMING_HORZB ||
      offset == BCM2711_HDMI_TIMING_VERTA0 ||
      offset == BCM2711_HDMI_TIMING_VERTB0 ||
      offset == BCM2711_HDMI_TIMING_VERTA1 ||
      offset == BCM2711_HDMI_TIMING_VERTB1 ||
      offset == BCM2711_HDMI_TIMING_MISC ||
      offset == BCM2711_HDMI_TIMING_VID_CTL_HDMI0 ||
      offset == BCM2711_HDMI_TIMING_VID_CTL_HDMI1 ||
      hdmi_audio_offset_allowed(offset))) ||
    (window == BCM2711_HDMI_WINDOW_PACKET &&
     offset < 0x400u) ||
    hdmi_cec_window_allowed(window, offset, false);
  if (!hdmi_session_valid(session) || !allowed ||
      (window == HDMI_DDC_BSC_WINDOW ?
       (base != session->ddc_bsc_base ||
        session->ddc_bsc_size < 0x54u) :
       window == HDMI_DDC_AUTO_WINDOW ?
       (base != session->ddc_auto_base ||
        session->ddc_auto_size < 0x270u) :
       base != session->base[window]) ||
      value == NULL)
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

static int hdmi_native_write32(void *context, unsigned int window,
                               uintptr_t base, uint32_t offset,
                               uint32_t value)
{
  struct raspi4b_hdmi_s *session = context;
  bool allowed = (window == BCM2711_HDMI_WINDOW_PHY &&
                  hdmi_phy_offset_allowed(offset)) ||
                 (window == BCM2711_HDMI_WINDOW_RM &&
                  hdmi_rm_offset_allowed(offset)) ||
                 (window == hdmi_ddc_window(offset) &&
                  (window == HDMI_DDC_AUTO_WINDOW ?
                   hdmi_ddc_auto_offset_allowed(offset) :
                   hdmi_ddc_bsc_offset_allowed(offset))) ||
                 (window == BCM2711_HDMI_WINDOW_HD &&
                  (offset == HDMI_DVP_CTL ||
                   offset == BCM2711_HDMI_TIMING_SCHEDULER ||
                   offset == BCM2711_HDMI_TIMING_HORZA ||
                   offset == BCM2711_HDMI_TIMING_HORZB ||
                   offset == BCM2711_HDMI_TIMING_VERTA0 ||
                   offset == BCM2711_HDMI_TIMING_VERTB0 ||
                   offset == BCM2711_HDMI_TIMING_VERTA1 ||
                   offset == BCM2711_HDMI_TIMING_VERTB1 ||
                   offset == BCM2711_HDMI_TIMING_MISC ||
                   offset == BCM2711_HDMI_TIMING_VID_CTL_HDMI0 ||
                   offset == BCM2711_HDMI_TIMING_VID_CTL_HDMI1 ||
                   hdmi_audio_offset_allowed(offset))) ||
                 (window == BCM2711_HDMI_WINDOW_PACKET &&
                  offset < 0x400u) ||
                 (window == BCM2711_HDMI_WINDOW_DVP &&
                  offset == HDMI_CLOCK_STOP) ||
                 hdmi_cec_window_allowed(window, offset, true);

  if (!hdmi_session_valid(session) || !allowed ||
      (window == HDMI_DDC_BSC_WINDOW ?
       (base != session->ddc_bsc_base ||
        session->ddc_bsc_size < 0x54u) :
       window == HDMI_DDC_AUTO_WINDOW ?
       (base != session->ddc_auto_base ||
        session->ddc_auto_size < 0x270u) :
       base != session->base[window]))
    {
      return -EINVAL;
    }
  putreg32(value, base + offset);
  return 0;
}

static void hdmi_native_barrier(void *context)
{
  (void)context;
  ARM64_DSB();
}

static const struct bcm2711_hdmi_ops_s g_hdmi_native_ops =
{
  .read32 = hdmi_native_read32,
  .write32 = hdmi_native_write32,
  .barrier = hdmi_native_barrier,
  .context = NULL
};

static int hdmi_timing_read(void *context, uint32_t offset, uint32_t *value)
{
  struct raspi4b_hdmi_s *session = context;
  uintptr_t base = session->base[BCM2711_HDMI_WINDOW_HD];

  return hdmi_native_read32(session, BCM2711_HDMI_WINDOW_HD, base, offset,
                            value);
}

static int hdmi_timing_write(void *context, uint32_t offset, uint32_t value)
{
  struct raspi4b_hdmi_s *session = context;
  uintptr_t base = session->base[BCM2711_HDMI_WINDOW_HD];

  return hdmi_native_write32(session, BCM2711_HDMI_WINDOW_HD, base, offset,
                             value);
}

static void hdmi_timing_barrier(void *context)
{
  hdmi_native_barrier(context);
}

static int hdmi_phy_read(void *context, unsigned int window,
                         uint32_t offset, uint32_t *value)
{
  struct raspi4b_hdmi_s *session = context;
  unsigned int legacy = window == BCM2711_HDMI_PHY_WINDOW_PHY ?
                        BCM2711_HDMI_WINDOW_PHY :
                        BCM2711_HDMI_WINDOW_RM;

  return hdmi_native_read32(session, legacy, session->base[legacy], offset,
                            value);
}

static int hdmi_phy_write(void *context, unsigned int window,
                          uint32_t offset, uint32_t value)
{
  struct raspi4b_hdmi_s *session = context;
  unsigned int legacy = window == BCM2711_HDMI_PHY_WINDOW_PHY ?
                        BCM2711_HDMI_WINDOW_PHY :
                        BCM2711_HDMI_WINDOW_RM;

  return hdmi_native_write32(session, legacy, session->base[legacy], offset,
                             value);
}

static void hdmi_phy_barrier(void *context)
{
  hdmi_native_barrier(context);
}

static int hdmi_fault(struct raspi4b_hdmi_s *session, int error)
{
  session->fault = true;
  session->last_error = error;
  return error;
}

int raspi4b_hdmi_bind(struct raspi4b_hdmi_s *session,
                      const struct raspi4b_hdmi_resources_s *resources,
                      unsigned int port,
                      const struct firmware_clock_s *firmware_clock)
{
  const struct raspi4b_hdmi_resource_s *resource;
  struct bcm2711_hdmi_ops_s ops = g_hdmi_native_ops;
  uintptr_t bases[BCM2711_HDMI_WINDOW_COUNT];
  size_t sizes[BCM2711_HDMI_WINDOW_COUNT];
  unsigned int window;
  int ret;

  if (session == NULL || resources == NULL || firmware_clock == NULL ||
      port >= RASPI4B_HDMI_COUNT)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }
  resource = &resources->port[port];
  if (!resource->present || !resource->active)
    {
      return -ENODEV;
    }
  for (window = 0; window < BCM2711_HDMI_WINDOW_COUNT; window++)
    {
      if (resource->window[window].base == 0u ||
          resource->window[window].size == 0u)
        {
          return -ENODEV;
        }
      bases[window] = resource->window[window].base;
      sizes[window] = resource->window[window].size;
    }

  memset(session, 0, sizeof(*session));
  session->firmware_clock = *firmware_clock;
  session->port = port;
  memcpy(session->base, bases, sizeof(bases));
  memcpy(session->size, sizes, sizeof(sizes));
  session->ddc_bsc_base = resource->ddc_bsc.base;
  session->ddc_bsc_size = resource->ddc_bsc.size;
  session->ddc_auto_base = resource->ddc_auto.base;
  session->ddc_auto_size = resource->ddc_auto.size;
  ops.context = session;
  ret = bcm2711_hdmi_initialize(&session->controller, &ops, port,
                                session->base, session->size);
  if (ret == 0)
    {
      {
    struct bcm2711_hdmi_timing_ops_s timing_ops =
    {
      hdmi_timing_read, hdmi_timing_write, hdmi_timing_barrier, session
    };

    ret = bcm2711_hdmi_timing_session_initialize(&session->timing,
                                                 &timing_ops, port);
    if (ret == 0)
      {
        ret = bcm2711_hdmi_scheduler_initialize(&session->scheduler,
                                                &timing_ops, port);
      }
  }
  if (ret == 0)
    {
      struct bcm2711_hdmi_phy_ops_s phy_ops =
      {
        hdmi_phy_read, hdmi_phy_write, hdmi_phy_barrier, session
      };

      ret = bcm2711_hdmi_phy_session_initialize(&session->phy, &phy_ops,
                                                port);
    }
    }
#if defined(CONFIG_BCM2711_HDMI_AUDIO)
  if (ret == 0)
    {
      struct bcm2711_hdmi_audio_ops_s audio_ops =
        hdmi_audio_session_ops(session);
      ret = bcm2711_hdmi_audio_session_initialize(&session->audio,
                                                  &audio_ops, port);
    }
#endif
#if defined(CONFIG_BCM2711_HDMI_CEC) && defined(CONFIG_RASPI4B_HDMI_CEC)
  if (ret == 0)
    {
      struct bcm2711_hdmi_cec_ops_s cec_ops =
      {
        hdmi_cec_read_cec, hdmi_cec_write_cec, hdmi_cec_barrier,
        session
      };

      ret = bcm2711_hdmi_cec_session_initialize(&session->cec, &cec_ops,
                                                port);
    }
#endif
#if defined(CONFIG_BCM2711_HDMI_AUDIO)
  if (ret < 0)
    {
      if (session->audio.identity == &session->audio)
        {
          (void)bcm2711_hdmi_audio_session_uninitialize(&session->audio);
        }
    }
#endif
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
      return ret;
    }
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi4b_hdmi_initialize(struct raspi4b_hdmi_s *session,
                            unsigned int port)
{
  struct raspi4b_hdmi_resources_s resources;
  struct firmware_clock_s firmware_clock;
  int ret;

  if (session == NULL || port >= RASPI4B_HDMI_COUNT)
    {
      return -EINVAL;
    }
  ret = raspi4b_hdmi_resources_parse(fdt_get(), fdt_get_size(),
                                     &resources);
  if (ret < 0)
    {
      return ret;
    }
  if (!resources.port[port].present || !resources.port[port].active)
    {
      return -ENODEV;
    }
  ret = raspi4b_clock_firmware_provider(&firmware_clock);
  if (ret < 0)
    {
      return ret;
    }
  return raspi4b_hdmi_bind(session, &resources, port, &firmware_clock);
}

static int hdmi_clock_open(struct raspi4b_hdmi_s *session)
{
  uint32_t rate = 0u;
  int ret;

  ret = firmware_clock_state_session_initialize(
    &session->clock_session, &session->firmware_clock,
    RASPI4B_HDMI_CLOCK_ID);
  if (ret < 0)
    {
      return ret;
    }
  session->clock_initialized = true;
  ret = firmware_clock_state_session_acquire(&session->clock_session);
  if (ret < 0)
    {
      return ret;
    }
  session->clock_acquired = true;
  ret = firmware_clock_state_session_set(&session->clock_session, true);
  if (ret < 0)
    {
      return ret;
    }
  ret = firmware_clock_get_rate(&session->firmware_clock,
                                RASPI4B_HDMI_CLOCK_ID, &rate);
  if (ret < 0)
    {
      return ret;
    }
  if (rate == 0u)
    {
      return -EINVAL;
    }
  session->cec_clock_hz = rate;
  return 0;
}

static int hdmi_clock_close(struct raspi4b_hdmi_s *session)
{
  int ret;

  if (session->clock_acquired)
    {
      if (session->clock_session.fault)
        {
          ret = firmware_clock_state_session_recover_close(
            &session->clock_session);
        }
      else
        {
          ret = firmware_clock_state_session_restore(
            &session->clock_session);
        }
      if (ret < 0)
        {
          return ret;
        }
      session->clock_acquired = false;
    }
  memset(&session->clock_session, 0, sizeof(session->clock_session));
  session->clock_initialized = false;
  session->cec_clock_hz = 0u;
  return 0;
}

int raspi4b_hdmi_observe(struct raspi4b_hdmi_s *session,
                         struct bcm2711_hdmi_status_s *status)
{
  struct bcm2711_hdmi_status_s local;
  int observe_error;
  int cleanup;

  if (!hdmi_session_valid(session) || status == NULL)
    {
      return !hdmi_session_valid(session) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault ||
      session->clock_initialized ||
      session->clock_acquired)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }

  observe_error = hdmi_clock_open(session);
  if (observe_error == 0)
    {
      observe_error = bcm2711_hdmi_observe(&session->controller, &local);
    }
  cleanup = hdmi_clock_close(session);
  if (cleanup < 0)
    {
      return hdmi_fault(session, cleanup);
    }
  if (observe_error < 0)
    {
      session->last_error = observe_error;
      return observe_error;
    }
  session->last_error = 0;
  *status = local;
  return 0;
}

int raspi4b_hdmi_reset(struct raspi4b_hdmi_s *session)
{
  int reset_error;
  int cleanup;

  if (!hdmi_session_valid(session))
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
  if (session->clock_initialized || session->clock_acquired)
    {
      return -EBUSY;
    }
  if (session->timing.applied || session->phy.applied ||
      session->scheduler.enabled || session->scheduler.fault)
    {
      return session->scheduler.fault ? -EUCLEAN : -EBUSY;
    }

  reset_error = hdmi_clock_open(session);
  if (reset_error < 0)
    {
      cleanup = hdmi_clock_close(session);
      return cleanup < 0 ? hdmi_fault(session, cleanup) : reset_error;
    }
  reset_error = bcm2711_hdmi_reset(&session->controller);
  if (reset_error < 0)
    {
      return hdmi_fault(session, reset_error);
    }
  cleanup = hdmi_clock_close(session);
  if (cleanup < 0)
    {
      return hdmi_fault(session, cleanup);
    }
  session->last_error = 0;
  return 0;
}

int raspi4b_hdmi_plan_clocks(struct raspi4b_hdmi_s *session,
                             uint32_t pixel_hz,
                             struct bcm2711_hdmi_clock_plan_s *plan)
{
  struct bcm2711_hdmi_clock_plan_s local;
  struct firmware_clock_limits_s limits;
  int ret;

  if (!hdmi_session_valid(session) || plan == NULL)
    {
      return !hdmi_session_valid(session) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault)
    {
      return -EUCLEAN;
    }
  ret = bcm2711_hdmi_clock_plan(session->port, pixel_hz, &local);
  if (ret < 0)
    {
      return ret;
    }
  ret = firmware_clock_get_limits(&session->firmware_clock,
                                  RASPI4B_HDMI_CLOCK_ID, &limits);
  if (ret < 0)
    {
      return ret;
    }
  if (limits.maximum_hz < local.hsm_hz)
    {
      return -ERANGE;
    }
  ret = firmware_clock_get_limits(&session->firmware_clock,
                                  RASPI4B_HDMI_BVB_CLOCK_ID, &limits);
  if (ret < 0)
    {
      return ret;
    }
  if (limits.maximum_hz < local.bvb_hz)
    {
      return -ERANGE;
    }
  *plan = local;
  return 0;
}

int raspi4b_hdmi_recover_close(struct raspi4b_hdmi_s *session)
{
  int ret;

  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!session->fault && !session->controller.fault &&
      !session->timing.fault && !session->phy.fault &&
      !session->scheduler.fault && !session->audio.fault &&
      !session->cec.fault)
    {
      if (session->clock_initialized || session->clock_acquired ||
          session->timing.applied || session->phy.applied ||
          session->scheduler.enabled || session->audio.applied ||
          session->cec.enabled || session->cec.snapshot_valid)
        {
          return -EBUSY;
        }
      return 0;
    }
  ret = 0;
#if defined(CONFIG_BCM2711_HDMI_CEC) && defined(CONFIG_RASPI4B_HDMI_CEC)
  if (session->cec.fault)
    {
      ret = bcm2711_hdmi_cec_session_recover_close(&session->cec);
    }
#endif
#if defined(CONFIG_BCM2711_HDMI_AUDIO)
  if (session->audio.fault)
    {
      if (ret == 0)
        {
          ret = bcm2711_hdmi_audio_session_recover_close(&session->audio);
        }
    }
#endif
  if (ret == 0 && session->controller.fault)
    {
      ret = bcm2711_hdmi_recover_close(&session->controller);
    }
  if (ret == 0 && session->timing.fault)
    {
      ret = bcm2711_hdmi_timing_session_recover_close(&session->timing);
    }
  if (ret == 0 && session->phy.fault)
    {
      ret = bcm2711_hdmi_phy_session_recover_close(&session->phy);
    }
  if (ret == 0 && session->scheduler.fault)
    {
      ret = bcm2711_hdmi_scheduler_recover_close(&session->scheduler);
    }
  if (ret == 0)
    {
      ret = hdmi_clock_close(session);
    }
  if (ret < 0)
    {
      return hdmi_fault(session, ret);
    }
  session->fault = false;
  session->last_error = 0;
  return 0;
}

int raspi4b_hdmi_close(struct raspi4b_hdmi_s *session)
{
  int ret;

  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault || session->audio.fault ||
      session->cec.fault)
    {
      return -EUCLEAN;
    }
  if (session->clock_initialized || session->clock_acquired)
    {
      return -EBUSY;
    }
  if (session->timing.applied || session->phy.applied ||
      session->scheduler.enabled || session->audio.applied ||
      session->cec.enabled || session->cec.snapshot_valid)
    {
      return -EBUSY;
    }
#if defined(CONFIG_BCM2711_HDMI_CEC) && defined(CONFIG_RASPI4B_HDMI_CEC)
  ret = bcm2711_hdmi_cec_session_uninitialize(&session->cec);
  if (ret < 0)
    {
      return ret;
    }
#endif
#if defined(CONFIG_BCM2711_HDMI_AUDIO)
  ret = bcm2711_hdmi_audio_session_uninitialize(&session->audio);
  if (ret < 0)
    {
      return ret;
    }
#endif
  ret = bcm2711_hdmi_uninitialize(&session->controller);
  if (ret < 0)
    {
      return ret;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int raspi4b_hdmi_apply_timing(struct raspi4b_hdmi_s *session,
                              const struct bcm2711_hdmi_timing_s *timing)
{
  int apply_error;
  int cleanup;

  if (!hdmi_session_valid(session) || timing == NULL)
    {
      return !hdmi_session_valid(session) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault ||
      session->timing.fault || session->phy.fault ||
      session->scheduler.fault ||
      session->clock_initialized || session->clock_acquired)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  apply_error = hdmi_clock_open(session);
  if (apply_error == 0)
    {
      apply_error = bcm2711_hdmi_timing_session_apply(&session->timing,
                                                      timing);
    }
  cleanup = hdmi_clock_close(session);
  if (cleanup < 0)
    {
      return hdmi_fault(session, cleanup);
    }
  if (apply_error < 0)
    {
      return hdmi_fault(session, apply_error);
    }
  session->last_error = 0;
  return 0;
}

int raspi4b_hdmi_restore_timing(struct raspi4b_hdmi_s *session)
{
  int restore_error;
  int cleanup;

  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault ||
      session->timing.fault || session->phy.fault ||
      session->scheduler.fault || session->scheduler.enabled ||
      session->clock_initialized || session->clock_acquired)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  restore_error = hdmi_clock_open(session);
  if (restore_error == 0)
    {
      restore_error = bcm2711_hdmi_timing_session_stop(&session->timing);
    }
  cleanup = hdmi_clock_close(session);
  if (cleanup < 0)
    {
      return hdmi_fault(session, cleanup);
    }
  if (restore_error < 0)
    {
      return hdmi_fault(session, restore_error);
    }
  session->last_error = 0;
  return 0;
}

int raspi4b_hdmi_apply_phy(struct raspi4b_hdmi_s *session,
                           uint32_t tmds_hz)
{
  int apply_error;
  int cleanup;

  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault ||
      session->timing.fault || session->phy.fault ||
      session->scheduler.fault || session->scheduler.enabled ||
      session->clock_initialized || session->clock_acquired)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  apply_error = hdmi_clock_open(session);
  if (apply_error == 0)
    {
      apply_error = bcm2711_hdmi_phy_session_apply(&session->phy, tmds_hz);
    }
  cleanup = hdmi_clock_close(session);
  if (cleanup < 0)
    {
      return hdmi_fault(session, cleanup);
    }
  if (apply_error < 0)
    {
      return hdmi_fault(session, apply_error);
    }
  session->last_error = 0;
  return 0;
}

int raspi4b_hdmi_restore_phy(struct raspi4b_hdmi_s *session)
{
  int restore_error;
  int cleanup;

  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault ||
      session->timing.fault || session->phy.fault ||
      session->scheduler.fault || session->scheduler.enabled ||
      session->clock_initialized || session->clock_acquired)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  restore_error = hdmi_clock_open(session);
  if (restore_error == 0)
    {
      restore_error = bcm2711_hdmi_phy_session_stop(&session->phy);
    }
  cleanup = hdmi_clock_close(session);
  if (cleanup < 0)
    {
      return hdmi_fault(session, cleanup);
    }
  if (restore_error < 0)
    {
      return hdmi_fault(session, restore_error);
    }
  session->last_error = 0;
  return 0;
}

int raspi4b_hdmi_start_scheduler(struct raspi4b_hdmi_s *session,
                                 bool hsync_positive,
                                 bool vsync_positive)
{
  int apply_error;
  int cleanup;

  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault ||
      session->timing.fault || session->phy.fault ||
      session->clock_initialized || session->clock_acquired)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  if (!session->timing.applied || !session->phy.applied ||
      session->scheduler.enabled || session->scheduler.fault)
    {
      return session->timing.applied && session->phy.applied ?
             -EBUSY : -EINVAL;
    }
  apply_error = hdmi_clock_open(session);
  if (apply_error == 0)
    {
      apply_error = bcm2711_hdmi_scheduler_start(&session->scheduler,
                                                 hsync_positive,
                                                 vsync_positive);
    }
  cleanup = hdmi_clock_close(session);
  if (cleanup < 0)
    {
      return hdmi_fault(session, cleanup);
    }
  if (apply_error < 0)
    {
      return hdmi_fault(session, apply_error);
    }
  session->last_error = 0;
  return 0;
}

int raspi4b_hdmi_stop_scheduler(struct raspi4b_hdmi_s *session)
{
  int stop_error;
  int cleanup;

  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault ||
      session->timing.fault || session->phy.fault ||
      session->clock_initialized || session->clock_acquired)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  if (!session->scheduler.enabled)
    {
      return -EINVAL;
    }
  stop_error = hdmi_clock_open(session);
  if (stop_error == 0)
    {
      stop_error = bcm2711_hdmi_scheduler_stop(&session->scheduler);
    }
  cleanup = hdmi_clock_close(session);
  if (cleanup < 0)
    {
      return hdmi_fault(session, cleanup);
    }
  if (stop_error < 0)
    {
      return hdmi_fault(session, stop_error);
    }
  session->last_error = 0;
  return 0;
}

static bool hdmi_owned_clock_held(
  const struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  return clocks != NULL && clocks->identity == clocks &&
         clocks->ready && clocks->port == session->port &&
         clocks->rate_acquired[0] && clocks->rate_acquired[1];
}

int raspi4b_hdmi_apply_timing_owned(
  struct raspi4b_hdmi_s *session,
  const struct bcm2711_hdmi_timing_s *timing,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  if (!hdmi_session_valid(session) || timing == NULL)
    {
      return !hdmi_session_valid(session) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!hdmi_owned_clock_held(session, clocks) ||
      session->fault || session->controller.fault ||
      session->timing.fault || session->phy.fault ||
      session->scheduler.fault)
    {
      return -EBUSY;
    }
  return bcm2711_hdmi_timing_session_apply(&session->timing, timing);
}

int raspi4b_hdmi_apply_phy_owned(struct raspi4b_hdmi_s *session,
                                 uint32_t tmds_hz,
                                 const struct raspi4b_hdmi_clocks_s *clocks)
{
  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!hdmi_owned_clock_held(session, clocks) ||
      session->fault || session->controller.fault ||
      session->timing.fault || session->phy.fault ||
      session->scheduler.fault)
    {
      return -EBUSY;
    }
  return bcm2711_hdmi_phy_session_apply(&session->phy, tmds_hz);
}

int raspi4b_hdmi_start_scheduler_owned(
  struct raspi4b_hdmi_s *session, bool hsync_positive,
  bool vsync_positive, const struct raspi4b_hdmi_clocks_s *clocks)
{
  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!hdmi_owned_clock_held(session, clocks) ||
      session->fault || session->controller.fault ||
      session->timing.fault || session->phy.fault ||
      session->scheduler.fault || !session->timing.applied ||
      !session->phy.applied || session->scheduler.enabled)
    {
      return -EBUSY;
    }
  return bcm2711_hdmi_scheduler_start(&session->scheduler,
                                      hsync_positive, vsync_positive);
}

int raspi4b_hdmi_stop_timing_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!hdmi_owned_clock_held(session, clocks) ||
      session->fault || session->controller.fault ||
      session->timing.fault || session->phy.fault ||
      session->scheduler.fault || session->scheduler.enabled ||
      !session->timing.applied)
    {
      return -EBUSY;
    }
  return bcm2711_hdmi_timing_session_stop(&session->timing);
}

int raspi4b_hdmi_stop_phy_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!hdmi_owned_clock_held(session, clocks) ||
      session->fault || session->controller.fault ||
      session->timing.fault || session->phy.fault ||
      session->scheduler.fault || session->scheduler.enabled ||
      !session->phy.applied)
    {
      return -EBUSY;
    }
  return bcm2711_hdmi_phy_session_stop(&session->phy);
}

int raspi4b_hdmi_stop_scheduler_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!hdmi_owned_clock_held(session, clocks) ||
      session->fault || session->controller.fault ||
      session->timing.fault || session->phy.fault ||
      session->scheduler.fault || !session->scheduler.enabled)
    {
      return -EBUSY;
    }
  return bcm2711_hdmi_scheduler_stop(&session->scheduler);
}

int raspi4b_hdmi_recover_timing_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!hdmi_owned_clock_held(session, clocks) ||
      session->controller.fault)
    {
      return -EBUSY;
    }
  return bcm2711_hdmi_timing_session_recover_close(&session->timing);
}

int raspi4b_hdmi_recover_phy_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!hdmi_owned_clock_held(session, clocks) ||
      session->controller.fault)
    {
      return -EBUSY;
    }
  return bcm2711_hdmi_phy_session_recover_close(&session->phy);
}

int raspi4b_hdmi_recover_scheduler_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks)
{
  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (!hdmi_owned_clock_held(session, clocks) ||
      session->controller.fault)
    {
      return -EBUSY;
    }
  return bcm2711_hdmi_scheduler_recover_close(&session->scheduler);
}

struct hdmi_ddc_context_s
{
  struct raspi4b_hdmi_s *session;
};

static int hdmi_ddc_read(void *context, uint32_t offset, uint32_t *value)
{
  struct hdmi_ddc_context_s *ddc = context;
  struct raspi4b_hdmi_s *session = ddc->session;
  uintptr_t base = offset == 0x26cu ? session->ddc_auto_base :
                                      session->ddc_bsc_base;
  unsigned int window = hdmi_ddc_window(offset);

  return hdmi_native_read32(session, window, base, offset, value);
}

static int hdmi_ddc_write(void *context, uint32_t offset,
                          uint32_t value)
{
  struct hdmi_ddc_context_s *ddc = context;
  struct raspi4b_hdmi_s *session = ddc->session;
  uintptr_t base = offset == 0x26cu ? session->ddc_auto_base :
                                      session->ddc_bsc_base;
  unsigned int window = hdmi_ddc_window(offset);

  return hdmi_native_write32(session, window, base, offset, value);
}

static void hdmi_ddc_barrier(void *context)
{
  hdmi_native_barrier(context);
}

static uint64_t hdmi_ddc_now(void *context)
{
  (void)context;
#if defined(__aarch64__)
  uint64_t count;
  uint64_t frequency;
  __asm__ volatile ("mrs %0, cntvct_el0" : "=r" (count));
  __asm__ volatile ("mrs %0, cntfrq_el0" : "=r" (frequency));
  if (frequency == 0u)
    {
      return 0u;
    }
  return (count / frequency) * 1000000u +
         ((count % frequency) * 1000000u) / frequency;
#else
  return 0u;
#endif
}

static void hdmi_ddc_relax(void *context)
{
  (void)context;
  up_udelay(1u);
}

#if defined(CONFIG_BCM2711_HDMI_AUDIO)
static int hdmi_audio_read(void *context, uint32_t offset, uint32_t *value)
{
  struct raspi4b_hdmi_s *session = context;

  return hdmi_native_read32(session, BCM2711_HDMI_WINDOW_HD, session->base[BCM2711_HDMI_WINDOW_HD], offset, value);
}

static int hdmi_audio_write(void *context, uint32_t offset, uint32_t value)
{
  struct raspi4b_hdmi_s *session = context;

  return hdmi_native_write32(session, BCM2711_HDMI_WINDOW_HD, session->base[BCM2711_HDMI_WINDOW_HD], offset, value);
}

static int hdmi_audio_packet_read(void *context, uint32_t offset,
                                  uint32_t *value)
{
  struct raspi4b_hdmi_s *session = context;

  return hdmi_native_read32(session, BCM2711_HDMI_WINDOW_PACKET,
                            session->base[BCM2711_HDMI_WINDOW_PACKET],
                            offset, value);
}

static int hdmi_audio_packet_write(void *context, uint32_t offset,
                                   uint32_t value)
{
  struct raspi4b_hdmi_s *session = context;

  return hdmi_native_write32(session, BCM2711_HDMI_WINDOW_PACKET,
                             session->base[BCM2711_HDMI_WINDOW_PACKET],
                             offset, value);
}

static void hdmi_audio_barrier(void *context)
{
  hdmi_native_barrier(context);
}
#endif

int raspi4b_hdmi_read_edid_block(struct raspi4b_hdmi_s *session,
                                 unsigned int block,
                                 uint8_t output[128])
{
  struct hdmi_ddc_context_s context;
  struct bcm2711_hdmi_ddc_ops_s ops;
  struct bcm2711_hdmi_ddc_s ddc;
  int ret;

  if (!hdmi_session_valid(session) || output == NULL || block > 7u)
    {
      return !hdmi_session_valid(session) ? -ENODEV : -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault)
    {
      return -EUCLEAN;
    }
  context.session = session;
  ops.read = hdmi_ddc_read;
  ops.write = hdmi_ddc_write;
  ops.barrier = hdmi_ddc_barrier;
  ops.now_us = hdmi_ddc_now;
  ops.relax = hdmi_ddc_relax;
  ops.context = &context;
  memset(&ddc, 0, sizeof(ddc));
  ret = bcm2711_hdmi_ddc_initialize(&ddc, &ops, 128u);
  if (ret == 0)
    {
      ret = bcm2711_hdmi_ddc_read_edid_block(&ddc, block, output);
    }
  if (ret < 0 && ddc.fault)
    {
      int cleanup = bcm2711_hdmi_ddc_recover_close(&ddc);
      if (cleanup < 0)
        {
          ret = hdmi_fault(session, cleanup);
        }
    }
  {
    int cleanup = bcm2711_hdmi_ddc_uninitialize(&ddc);
    if (cleanup < 0)
      {
        ret = hdmi_fault(session, cleanup);
      }
  }
  return ret;
}

int raspi4b_hdmi_read_edid(struct raspi4b_hdmi_s *session,
                           struct raspberrypi_edid_s *edid)
{
  struct raspberrypi_edid_s candidate;
  uint8_t extra[RASPBERRYPI_EDID_BLOCK_SIZE];
  unsigned int index;
  int ret;

  if (!hdmi_session_valid(session) || edid == NULL)
    {
      return !hdmi_session_valid(session) ? -ENODEV : -EINVAL;
    }
  memset(&candidate, 0, sizeof(candidate));
  ret = raspi4b_hdmi_read_edid_block(session, 0u, candidate.data);
  if (ret < 0)
    {
      return ret;
    }
  if (candidate.data[0] != 0u || candidate.data[1] != 0xffu ||
      candidate.data[7] != 0u || candidate.data[18] != 1u ||
      candidate.data[126] + 1u > RASPBERRYPI_EDID_MAX_BLOCKS)
    {
      return -EBADMSG;
    }
  candidate.blocks = 1u;
  for (index = 1u; index <= candidate.data[126]; index++)
    {
      uint8_t sum = 0u;
      ret = raspi4b_hdmi_read_edid_block(session, index,
                                         candidate.data +
                                         index *
                                         RASPBERRYPI_EDID_BLOCK_SIZE);
      if (ret < 0)
        {
          return ret;
        }
      for (unsigned int byte = 0u; byte < RASPBERRYPI_EDID_BLOCK_SIZE;
           byte++)
        {
          sum = (uint8_t)(sum +
                          candidate.data[index *
                                         RASPBERRYPI_EDID_BLOCK_SIZE + byte]);
        }
      if (sum != 0u)
        {
          return -EBADMSG;
        }
      candidate.blocks++;
    }
  ret = raspi4b_hdmi_read_edid_block(session, candidate.data[126] + 1u,
                                     extra);
  if (ret == 0)
    {
      return -E2BIG;
    }
  if (ret != -EREMOTEIO && ret != -ENODEV)
    {
      return ret;
    }
  ret = raspberrypi_edid_validate(&candidate, &candidate.info);
  if (ret < 0)
    {
      return ret;
    }
  *edid = candidate;
  return 0;
}


int raspi4b_hdmi_apply_audio(struct raspi4b_hdmi_s *session,
                             uint32_t pixel_hz, uint32_t sample_rate,
                             uint32_t channels)
{
#if !defined(CONFIG_BCM2711_HDMI_AUDIO)
  (void)session; (void)pixel_hz; (void)sample_rate; (void)channels;
  return -ENOTSUP;
#else
  uint32_t clock_hz;
  int ret;

  if (!hdmi_session_valid(session))
    {
      return -ENODEV;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault || session->audio.fault)
    {
      return session->fault || session->audio.fault ? -EUCLEAN : -EBUSY;
    }
  ret = firmware_clock_get_rate(&session->firmware_clock,
                                RASPI4B_HDMI_CLOCK_ID, &clock_hz);
  if (ret == 0)
    {
      ret = bcm2711_hdmi_audio_session_apply(&session->audio, pixel_hz,
                                             clock_hz, sample_rate,
                                             channels);
    }
  return ret;
#endif
}

int raspi4b_hdmi_stop_audio(struct raspi4b_hdmi_s *session)
{
#if !defined(CONFIG_BCM2711_HDMI_AUDIO)
  (void)session;
  return -ENOTSUP;
#else
  int ret;

  if (!hdmi_session_valid(session))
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
  ret = bcm2711_hdmi_audio_session_stop(&session->audio);
  if (ret == 0)
    {
      session->last_error = 0;
    }
  return ret;
#endif
}

int raspi4b_hdmi_apply_audio_infoframe(
  struct raspi4b_hdmi_s *session,
  const struct bcm2711_hdmi_audio_infoframe_s *frame,
  unsigned int poll_limit)
{
#if !defined(CONFIG_BCM2711_HDMI_AUDIO)
  (void)session; (void)frame; (void)poll_limit;
  return -ENOTSUP;
#else
  int ret;

  if (!hdmi_session_valid(session) || frame == NULL)
    {
      return -EINVAL;
    }
  if (up_interrupt_context())
    {
      return -EPERM;
    }
  if (session->fault || session->controller.fault ||
      session->audio.fault)
    {
      return session->fault || session->audio.fault ? -EUCLEAN : -EBUSY;
    }
  ret = bcm2711_hdmi_audio_infoframe_write_ram(&session->audio, frame,
                                               poll_limit);
  return ret;
#endif
}

#if defined(CONFIG_BCM2711_HDMI_CEC) && defined(CONFIG_RASPI4B_HDMI_CEC)
int raspi4b_hdmi_cec_enable(struct raspi4b_hdmi_s *session)
{
  int ret = hdmi_cec_guard(session);

  if (ret == 0 && (session->cec.enabled || session->cec.snapshot_valid))
    {
      return -EBUSY;
    }
  if (ret == 0)
    {
      ret = hdmi_cec_open(session);
    }
  if (ret == 0)
    {
      ret = bcm2711_hdmi_cec_session_enable(&session->cec,
                                            session->cec_clock_hz);
    }
  return hdmi_cec_finish(session, ret);
}

int raspi4b_hdmi_cec_set_logical_address(struct raspi4b_hdmi_s *session,
                                         uint8_t address)
{
  int ret = hdmi_cec_guard(session);

  if (ret == 0)
    {
      ret = hdmi_cec_open(session);
    }
  if (ret == 0)
    {
      ret = bcm2711_hdmi_cec_session_set_logical_address(&session->cec,
                                                         address);
    }
  return hdmi_cec_finish(session, ret);
}

int raspi4b_hdmi_cec_transmit(struct raspi4b_hdmi_s *session,
                              const uint8_t *message, size_t length,
                              unsigned int poll_limit)
{
  int ret = hdmi_cec_guard(session);

  if (ret == 0)
    {
      ret = hdmi_cec_open(session);
    }
  if (ret == 0)
    {
      ret = bcm2711_hdmi_cec_session_transmit(&session->cec, message,
                                              length, poll_limit);
    }
  return hdmi_cec_finish(session, ret);
}

int raspi4b_hdmi_cec_receive(struct raspi4b_hdmi_s *session,
                             uint8_t *message, size_t *length)
{
  int ret = hdmi_cec_guard(session);

  if (ret == 0)
    {
      ret = hdmi_cec_open(session);
    }
  if (ret == 0)
    {
      ret = bcm2711_hdmi_cec_session_receive(&session->cec, message,
                                             length);
    }
  return hdmi_cec_finish(session, ret);
}

int raspi4b_hdmi_cec_stop(struct raspi4b_hdmi_s *session)
{
  int ret = hdmi_cec_guard(session);

  if (ret == 0)
    {
      ret = hdmi_cec_open(session);
    }
  if (ret == 0)
    {
      ret = bcm2711_hdmi_cec_session_stop(&session->cec);
    }
  return hdmi_cec_finish(session, ret);
}

#endif

int raspi4b_hdmi_submit_audio_dma(
  struct raspi4b_hdmi_s *session,
  const struct bcm2835_dma_channel_s *channel,
  struct bcm2835_dma_cb_s *control_block, uint32_t control_block_dma,
  const void *source, uint32_t source_dma, size_t length,
  unsigned int timeout_us)
{
#if !defined(CONFIG_BCM2711_HDMI_AUDIO)
  (void)session; (void)channel; (void)control_block;
  (void)control_block_dma; (void)source; (void)source_dma;
  (void)length; (void)timeout_us;
  return -ENOTSUP;
#else
  struct bcm2711_hdmi_audio_dma_context_s dma;
  int ret;

  if (!hdmi_session_valid(session))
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
  memset(&dma, 0, sizeof(dma));
  ret = bcm2711_hdmi_audio_dma_initialize(&dma, channel, control_block,
                                          control_block_dma, session->port);
  if (ret == 0)
    {
      ret = bcm2711_hdmi_audio_dma_submit(
        &dma, source, source_dma,
        session->base[BCM2711_HDMI_WINDOW_HD] +
        (session->port == 0u ? 0x01cu : 0x03cu),
        length, timeout_us);
    }
  if (ret < 0 && dma.fault)
    {
      int cleanup = bcm2711_hdmi_audio_dma_recover_close(&dma);
      if (cleanup < 0)
        {
          ret = hdmi_fault(session, cleanup);
        }
    }
  if (bcm2711_hdmi_audio_dma_uninitialize(&dma) < 0 && ret >= 0)
    {
      ret = hdmi_fault(session, -EUCLEAN);
    }
  return ret;
#endif
}
