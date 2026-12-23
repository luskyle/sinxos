/****************************************************************************
 * bsp/arm64/raspi4b/src/raspi4b_hdmi.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "drivers/clock/firmware_clock.h"
#include "drivers/gpu/bcm2711_hdmi.h"
#include "drivers/gpu/bcm2711_hdmi_timing.h"
#include "drivers/gpu/bcm2711_hdmi_phy.h"
#include "drivers/gpu/bcm2711_hdmi_audio.h"
#include "drivers/gpu/bcm2711_hdmi_audio_dma.h"
#include "drivers/gpu/bcm2711_hdmi_cec.h"

#include "raspi4b_hdmi_resources.h"

struct raspi4b_hdmi_s
{
  struct raspi4b_hdmi_s *identity;
  struct bcm2711_hdmi_s controller;
  struct bcm2711_hdmi_timing_session_s timing;
  struct bcm2711_hdmi_phy_session_s phy;
  struct bcm2711_hdmi_scheduler_s scheduler;
  struct bcm2711_hdmi_audio_session_s audio;
  struct bcm2711_hdmi_cec_session_s cec;
  struct firmware_clock_state_session_s clock_session;
  struct firmware_clock_s firmware_clock;
  uintptr_t base[BCM2711_HDMI_WINDOW_COUNT];
  size_t size[BCM2711_HDMI_WINDOW_COUNT];
  uintptr_t ddc_bsc_base;
  size_t ddc_bsc_size;
  uintptr_t ddc_auto_base;
  size_t ddc_auto_size;
  unsigned int port;
  int last_error;
  bool ready;
  bool clock_initialized;
  bool clock_acquired;
  uint32_t cec_clock_hz;
  bool fault;
};

struct raspi4b_hdmi_clocks_s;
struct bcm2711_hdmi_ddc_s;
struct raspberrypi_edid_s;

int raspi4b_hdmi_bind(struct raspi4b_hdmi_s *session,
                      const struct raspi4b_hdmi_resources_s *resources,
                      unsigned int port,
                      const struct firmware_clock_s *firmware_clock);
int raspi4b_hdmi_initialize(struct raspi4b_hdmi_s *session,
                            unsigned int port);

/* Take explicit ownership of firmware clock 13, enable it and require a
 * nonzero configured rate before reading the two observation registers.
 * Restore and release the original clock state after the read. */
int raspi4b_hdmi_observe(struct raspi4b_hdmi_s *session,
                         struct bcm2711_hdmi_status_s *status);
/* Execute the safe DVP stop/reset sequence under exclusive clock13 ownership. */
int raspi4b_hdmi_reset(struct raspi4b_hdmi_s *session);
/* Derive HSM/BVB targets and verify firmware clock13/14 advertised maximums
 * without writing clock state. */
int raspi4b_hdmi_plan_clocks(struct raspi4b_hdmi_s *session,
                             uint32_t pixel_hz,
                             struct bcm2711_hdmi_clock_plan_s *plan);
int raspi4b_hdmi_recover_close(struct raspi4b_hdmi_s *session);
int raspi4b_hdmi_close(struct raspi4b_hdmi_s *session);

/* Apply or restore the VC5 timing register set under exclusive clock13
 * ownership. No scheduler activation, PHY or PixelValve/HVS operation is
 * performed by this session. */
int raspi4b_hdmi_apply_timing(struct raspi4b_hdmi_s *session,
                              const struct bcm2711_hdmi_timing_s *timing);
int raspi4b_hdmi_restore_timing(struct raspi4b_hdmi_s *session);

/* Apply or restore VC5 PHY configuration under exclusive clock13 ownership.
 * No scheduler activation, controller enable or clock-rate programming is
 * performed by this session. */
int raspi4b_hdmi_apply_phy(struct raspi4b_hdmi_s *session,
                           uint32_t tmds_hz);
int raspi4b_hdmi_restore_phy(struct raspi4b_hdmi_s *session);

/* Enter or leave HDMI mode after timing and PHY have been prepared, while
 * retaining exclusive clock13 ownership only for the register sequence. */
int raspi4b_hdmi_start_scheduler(struct raspi4b_hdmi_s *session,
                                 bool hsync_positive,
                                 bool vsync_positive);
int raspi4b_hdmi_stop_scheduler(struct raspi4b_hdmi_s *session);

/* Pipeline-facing register operations require the caller to hold the HDMI
 * clock ownership lease. They do not reopen clock13/14. */
int raspi4b_hdmi_apply_timing_owned(
  struct raspi4b_hdmi_s *session,
  const struct bcm2711_hdmi_timing_s *timing,
  const struct raspi4b_hdmi_clocks_s *clocks);
int raspi4b_hdmi_apply_phy_owned(
  struct raspi4b_hdmi_s *session, uint32_t tmds_hz,
  const struct raspi4b_hdmi_clocks_s *clocks);
int raspi4b_hdmi_stop_timing_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks);
int raspi4b_hdmi_stop_phy_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks);
int raspi4b_hdmi_start_scheduler_owned(
  struct raspi4b_hdmi_s *session, bool hsync_positive,
  bool vsync_positive, const struct raspi4b_hdmi_clocks_s *clocks);
int raspi4b_hdmi_stop_scheduler_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks);
int raspi4b_hdmi_recover_timing_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks);
int raspi4b_hdmi_recover_phy_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks);
int raspi4b_hdmi_recover_scheduler_owned(
  struct raspi4b_hdmi_s *session,
  const struct raspi4b_hdmi_clocks_s *clocks);

/* Read one DDC EDID block using the validated HDMI-specific BSC windows.
 * This operation does not acquire HDMI clocks or change display state. */
int raspi4b_hdmi_read_edid_block(struct raspi4b_hdmi_s *session,
                                 unsigned int block,
                                 uint8_t output[128]);
int raspi4b_hdmi_read_edid(struct raspi4b_hdmi_s *session,
                           struct raspberrypi_edid_s *edid);
int raspi4b_hdmi_apply_audio(struct raspi4b_hdmi_s *session,
                             uint32_t pixel_hz, uint32_t sample_rate,
                             uint32_t channels);
int raspi4b_hdmi_stop_audio(struct raspi4b_hdmi_s *session);
int raspi4b_hdmi_apply_audio_infoframe(
  struct raspi4b_hdmi_s *session,
  const struct bcm2711_hdmi_audio_infoframe_s *frame,
  unsigned int poll_limit);
int raspi4b_hdmi_submit_audio_dma(
  struct raspi4b_hdmi_s *session,
  const struct bcm2835_dma_channel_s *channel,
  struct bcm2835_dma_cb_s *control_block, uint32_t control_block_dma,
  const void *source, uint32_t source_dma, size_t length,
  unsigned int timeout_us);
int raspi4b_hdmi_cec_enable(struct raspi4b_hdmi_s *session);
int raspi4b_hdmi_cec_set_logical_address(struct raspi4b_hdmi_s *session,
                                         uint8_t address);
int raspi4b_hdmi_cec_transmit(struct raspi4b_hdmi_s *session,
                              const uint8_t *message, size_t length,
                              unsigned int poll_limit);
int raspi4b_hdmi_cec_receive(struct raspi4b_hdmi_s *session,
                             uint8_t *message, size_t *length);
int raspi4b_hdmi_cec_stop(struct raspi4b_hdmi_s *session);
