/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_audio.h
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#pragma once

#include "sinxos/stdbool.h"
#include "sinxos/stddef.h"
#include "sinxos/stdint.h"

#include "bcm2711_hdmi_audio_infoframe.h"

#define BCM2711_HDMI_AUDIO_MAX_CHANNELS 8u
#define BCM2711_HDMI_AUDIO_MAX_RATE 192000u
#define BCM2711_HDMI_AUDIO_MAI_N_MAX UINT32_C(0x00ffffff)
#define BCM2711_HDMI_AUDIO_MAI_M_MAX 255u

struct bcm2711_hdmi_audio_plan_s
{
  uint32_t pixel_hz;
  uint32_t audio_clock_hz;
  uint32_t cts_n;
  uint32_t cts;
  uint32_t mai_n;
  uint32_t mai_m;
  uint32_t mai_ctl;
  uint32_t mai_fmt;
  uint32_t mai_thr;
  uint32_t mai_config;
  uint32_t mai_channel_map;
  uint32_t audio_packet_config;
  uint32_t crp_cfg;
  uint32_t cts0;
  uint32_t cts1;
  uint32_t channel_mask;
  uint32_t sample_rate;
  uint32_t channels;
};

/* Derive the Linux v6.6 vc5 HDMI MAI/CTS values for one PCM stream. The
 * caller supplies the validated pixel clock and its actual HDMI audio clock;
 * HDMI0/1 register addresses are selected by the session layer. No MMIO or
 * clock ownership is performed here. */
int bcm2711_hdmi_audio_plan(unsigned int port, uint32_t pixel_hz,
                            uint32_t audio_clock_hz, uint32_t sample_rate,
                            uint32_t channels,
                            struct bcm2711_hdmi_audio_plan_s *plan);

/* Fixed VC5 HDMI0/HDMI1 HD-window register offsets used by the audio path. */
#define BCM2711_HDMI_AUDIO_MAI_CTL_HDMI0     0x010u
#define BCM2711_HDMI_AUDIO_MAI_THR_HDMI0     0x014u
#define BCM2711_HDMI_AUDIO_MAI_FMT_HDMI0     0x018u
#define BCM2711_HDMI_AUDIO_MAI_SMP_HDMI0     0x020u
#define BCM2711_HDMI_AUDIO_MAI_CTL_HDMI1     0x030u
#define BCM2711_HDMI_AUDIO_MAI_THR_HDMI1     0x034u
#define BCM2711_HDMI_AUDIO_MAI_FMT_HDMI1     0x038u
#define BCM2711_HDMI_AUDIO_MAI_SMP_HDMI1     0x040u
#define BCM2711_HDMI_AUDIO_CHANNEL_MAP       0x09cu
#define BCM2711_HDMI_AUDIO_MAI_CONFIG        0x0a0u
#define BCM2711_HDMI_AUDIO_PACKET_CONFIG     0x0b8u
#define BCM2711_HDMI_AUDIO_CRP_CFG           0x0c8u
#define BCM2711_HDMI_AUDIO_CTS0              0x0ccu
#define BCM2711_HDMI_AUDIO_CTS1              0x0d0u


struct bcm2711_hdmi_audio_ops_s
{
  int (*read)(void *context, uint32_t offset, uint32_t *value);
  int (*write)(void *context, uint32_t offset, uint32_t value);
  void (*barrier)(void *context);
  void *context;
  int (*packet_read)(void *context, uint32_t offset, uint32_t *value);
  int (*packet_write)(void *context, uint32_t offset, uint32_t value);
};

struct bcm2711_hdmi_audio_session_s
{
  struct bcm2711_hdmi_audio_session_s *identity;
  struct bcm2711_hdmi_audio_ops_s ops;
  uint32_t saved_mai_ctl;
  uint32_t saved_mai_fmt;
  uint32_t saved_mai_thr;
  uint32_t saved_mai_smp;
  uint32_t saved_mai_config;
  uint32_t saved_mai_map;
  uint32_t saved_packet_config;
  uint32_t saved_crp_cfg;
  uint32_t saved_cts0;
  uint32_t saved_cts1;
  unsigned int port;
  int last_error;
  bool ready;
  bool applied;
  bool fault;
  bool snapshot_valid;
};

int bcm2711_hdmi_audio_session_initialize(
  struct bcm2711_hdmi_audio_session_s *session,
  const struct bcm2711_hdmi_audio_ops_s *ops, unsigned int port);
int bcm2711_hdmi_audio_session_apply(
  struct bcm2711_hdmi_audio_session_s *session,
  uint32_t pixel_hz, uint32_t audio_clock_hz, uint32_t sample_rate,
  uint32_t channels);
int bcm2711_hdmi_audio_session_stop(
  struct bcm2711_hdmi_audio_session_s *session);
int bcm2711_hdmi_audio_session_recover_close(
  struct bcm2711_hdmi_audio_session_s *session);
int bcm2711_hdmi_audio_session_uninitialize(
  struct bcm2711_hdmi_audio_session_s *session);


#define BCM2711_HDMI_AUDIO_RAM_PACKET_CONFIG  0x0bcu
#define BCM2711_HDMI_AUDIO_RAM_PACKET_STATUS  0x0c4u
#define BCM2711_HDMI_AUDIO_RAM_PACKET_START   0x000u
#define BCM2711_HDMI_AUDIO_RAM_PACKET_END     0x100u
#define BCM2711_HDMI_AUDIO_PACKET_STRIDE      0x24u
#define BCM2711_HDMI_AUDIO_INFOFRAME_PACKET   0x04u

/* Write an Audio InfoFrame (type 0x84, packet id 4) into the shared VC5
 * packet RAM, stopping that packet before replacement and enabling it only
 * after every body/checksum word is present. The caller supplies a bounded
 * poll count and owns the HDMI packet window. */
int bcm2711_hdmi_audio_infoframe_write_ram(
  struct bcm2711_hdmi_audio_session_s *session,
  const struct bcm2711_hdmi_audio_infoframe_s *frame,
  unsigned int poll_limit);
