/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_unicam.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/libs/fdt.h"
#include "sinxos/string.h"

#include "raspi4b_clock.h"
#include "raspi4b_pm.h"
#include "raspi4b_unicam.h"

#define UNICAM_VPU_MIN_HZ 250000000u
#define UNICAM_CSI_CLOCK_MAX_HZ 100000000u

static int unicam_native_prepare(void *context)
{
  struct raspi4b_unicam_s *session = context;
  struct raspi_firmware_power_session_s *power = &session->power_session;
  struct firmware_clock_state_session_s *vpu = &session->vpu_session;
  uint32_t mask;
  uint32_t rate;
  bool leased_before;
  int ret;

  if (session == NULL || !session->ready || session->power == NULL ||
      session->cprman == NULL)
    {
      return -EINVAL;
    }

  mask = UINT32_C(1) << session->power_domain;
  ret = raspi_firmware_power_session_initialize(
    power, session->power, mask, session->power_domain);
  if (ret < 0)
    {
      return ret;
    }
  session->power_initialized = true;

  ret = firmware_clock_state_session_initialize(
    vpu, &session->firmware_clock, FIRMWARE_CLOCK_CORE);
  if (ret < 0)
    {
      return ret;
    }
  session->vpu_initialized = true;
  ret = firmware_clock_state_session_acquire(vpu);
  if (ret < 0)
    {
      return ret;
    }
  session->vpu_acquired = true;

  ret = raspi_firmware_power_session_set(power, true);
  if (ret < 0)
    {
      return ret;
    }
  ret = firmware_clock_state_session_set(vpu, true);
  if (ret < 0)
    {
      return ret;
    }
  ret = firmware_clock_get_measured_rate(&session->firmware_clock,
                                         FIRMWARE_CLOCK_CORE, &rate);
  if (ret < 0)
    {
      return ret;
    }
  if (rate < UNICAM_VPU_MIN_HZ)
    {
      return -ERANGE;
    }
  session->vpu_clock_hz = rate;

  leased_before = session->cprman->leased;
  ret = bcm2711_cprman_acquire_fixed_clock(
    session->cprman,
    session->csi_clock_id, UNICAM_CSI_CLOCK_MAX_HZ, &rate);
  if (ret < 0)
    {
      /* A failed transaction may retain its original configuration lease
       * when automatic recovery could not be confirmed. Claim only a lease
       * that did not exist before this call. */
      if (!leased_before && session->cprman->leased)
        {
          session->csi_clock_acquired = true;
        }
      return ret;
    }
  session->csi_clock_acquired = true;
  session->csi_clock_hz = rate;
  return 0;
}

static int unicam_native_release(void *context, bool recover)
{
  struct raspi4b_unicam_s *session = context;
  int ret;

  if (session == NULL || !session->ready)
    {
      return -EINVAL;
    }

  if (session->csi_clock_acquired)
    {
      ret = bcm2711_cprman_release_clock(session->cprman);
      if (ret < 0)
        {
          return ret;
        }
      session->csi_clock_acquired = false;
      session->csi_clock_hz = 0;
    }

  if (session->vpu_acquired)
    {
      ret = recover ? firmware_clock_state_session_recover_close(
                        &session->vpu_session) :
                      firmware_clock_state_session_restore(
                        &session->vpu_session);
      if (ret < 0)
        {
          return ret;
        }
      session->vpu_acquired = false;
      session->vpu_initialized = false;
      session->vpu_clock_hz = 0;
      memset(&session->vpu_session, 0, sizeof(session->vpu_session));
    }
  else if (session->vpu_initialized)
    {
      memset(&session->vpu_session, 0, sizeof(session->vpu_session));
      session->vpu_initialized = false;
    }

  if (session->power_initialized)
    {
      ret = recover ? raspi_firmware_power_session_recover_close(
                        &session->power_session) :
                      raspi_firmware_power_session_close(
                        &session->power_session);
      if (ret < 0)
        {
          return ret;
        }
      session->power_initialized = false;
    }
  return 0;
}

static int unicam_native_before_dma(void *context, uintptr_t cpu,
                                    uint32_t dma, size_t size)
{
  struct raspi4b_unicam_s *session = context;

  return session == NULL ? -EINVAL :
         raspi4b_unicam_native_before_dma(&session->native, cpu, dma, size);
}

static int unicam_native_after_dma(void *context, uintptr_t cpu,
                                   uint32_t dma, size_t size)
{
  struct raspi4b_unicam_s *session = context;

  return session == NULL ? -EINVAL :
         raspi4b_unicam_native_after_dma(&session->native, cpu, dma, size);
}

static const struct bcm2835_unicam_device_ops_s g_unicam_platform_ops =
{
  .prepare = unicam_native_prepare,
  .release = unicam_native_release,
  .before_dma = unicam_native_before_dma,
  .after_dma = unicam_native_after_dma
};

int raspi4b_unicam_bind(
  struct raspi4b_unicam_s *session,
  const struct raspi4b_csi_dsi_resources_s *resources, unsigned int csi_index,
  struct raspi_firmware_power_s *power,
  const struct firmware_clock_s *firmware_clock,
  struct bcm2711_cprman_s *cprman)
{
  const struct raspi4b_csi_resources_s *csi;
  int ret;

  if (session == NULL || resources == NULL || csi_index >= 2u ||
      power == NULL || firmware_clock == NULL || cprman == NULL)
    {
      return -EINVAL;
    }
  if (session->identity != NULL)
    {
      return -EBUSY;
    }
  csi = &resources->csi[csi_index];
  memset(session, 0, sizeof(*session));
  session->power = power;
  session->firmware_clock = *firmware_clock;
  session->cprman = cprman;
  session->csi_index = csi_index;
  session->irq = csi->irq;
  session->power_domain = csi->power_domain;
  session->csi_clock_id = csi_index == 0u ? BCM2711_CPRMAN_CLOCK_CAM0 :
                                           BCM2711_CPRMAN_CLOCK_CAM1;
  ret = raspi4b_unicam_native_initialize(&session->native, resources,
                                         csi_index);
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
      return ret;
    }
  ret = bcm2835_unicam_device_initialize(
    &session->device, raspi4b_unicam_native_core_ops(), &session->native,
    csi->base, csi->size, csi->control_base, csi->control_size,
    csi_index == 1u ? 2u : 4u, &g_unicam_platform_ops, session);
  if (ret < 0)
    {
      memset(session, 0, sizeof(*session));
      return ret;
    }
  session->identity = session;
  session->ready = true;
  return 0;
}

int raspi4b_unicam_initialize(struct raspi4b_unicam_s *session,
                              unsigned int csi_index)
{
  struct raspi4b_csi_dsi_resources_s resources;
  struct firmware_clock_s firmware_clock;
  struct bcm2711_cprman_s *cprman;
  struct raspi_firmware_power_s *power;
  int ret;

  ret = raspi4b_csi_dsi_resources_parse(fdt_get(), fdt_get_size(),
                                        &resources);
  if (ret < 0)
    {
      return ret;
    }
  power = raspi4b_pm_firmware_power();
  if (power == NULL)
    {
      return -ENODEV;
    }
  ret = raspi4b_clock_firmware_provider(&firmware_clock);
  if (ret < 0)
    {
      return ret;
    }
  ret = raspi4b_clock_cprman(&cprman);
  if (ret < 0)
    {
      return ret;
    }
  return raspi4b_unicam_bind(session, &resources, csi_index, power,
                             &firmware_clock, cprman);
}

int raspi4b_unicam_start(struct raspi4b_unicam_s *session,
                         const struct bcm2835_unicam_capture_config_s *config)
{
  if (session == NULL || session->identity != session || !session->ready)
    {
      return -ENODEV;
    }
  return bcm2835_unicam_device_start_capture(&session->device, config);
}

int raspi4b_unicam_wait(struct raspi4b_unicam_s *session,
                        unsigned int poll_limit,
                        struct bcm2835_unicam_frame_s *frame)
{
  if (session == NULL || session->identity != session || !session->ready)
    {
      return -ENODEV;
    }
  return bcm2835_unicam_device_wait_frame(&session->device, poll_limit,
                                          frame);
}

int raspi4b_unicam_complete(struct raspi4b_unicam_s *session,
                            struct bcm2835_unicam_frame_s *frame)
{
  if (session == NULL || session->identity != session || !session->ready)
    {
      return -ENODEV;
    }
  return bcm2835_unicam_device_complete_frame(&session->device, frame);
}

int raspi4b_unicam_stop(struct raspi4b_unicam_s *session)
{
  if (session == NULL || session->identity != session || !session->ready)
    {
      return -ENODEV;
    }
  return bcm2835_unicam_device_stop_capture(&session->device);
}

int raspi4b_unicam_close(struct raspi4b_unicam_s *session)
{
  int ret;

  if (session == NULL || session->identity != session || !session->ready)
    {
      return -ENODEV;
    }
  ret = bcm2835_unicam_device_close(&session->device);
  if (ret == 0)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}

int raspi4b_unicam_recover_close(struct raspi4b_unicam_s *session)
{
  int ret;

  if (session == NULL || session->identity != session || !session->ready)
    {
      return -ENODEV;
    }
  ret = bcm2835_unicam_device_recover_close(&session->device);
  if (ret == 0)
    {
      memset(session, 0, sizeof(*session));
    }
  return ret;
}
