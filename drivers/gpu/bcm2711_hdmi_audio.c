/****************************************************************************
 * drivers/gpu/bcm2711_hdmi_audio.c
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#include "sinxos/errno.h"
#include "sinxos/string.h"

#include "bcm2711_hdmi_audio.h"

#define AUDIO_MAI_CTL_ENABLE       (UINT32_C(1) << 3)
#define AUDIO_MAI_CTL_CHALIGN      (UINT32_C(1) << 13)
#define AUDIO_MAI_CTL_WHOLSMP      (UINT32_C(1) << 12)
#define AUDIO_MAI_CTL_CHNUM_SHIFT  4u
#define AUDIO_MAI_FORMAT_PCM       2u
#define AUDIO_MAI_SAMPLE_SHIFT     8u
#define AUDIO_MAI_AUDIO_SHIFT      16u
#define AUDIO_MAI_CONFIG_BIT_REV   (UINT32_C(1) << 26)
#define AUDIO_MAI_CONFIG_FMT_REV   (UINT32_C(1) << 27)
#define AUDIO_PACKET_ZERO_FLAT     (UINT32_C(1) << 29)
#define AUDIO_PACKET_ZERO_INACTIVE (UINT32_C(1) << 24)
#define AUDIO_PACKET_BFRAME_SHIFT  10u
#define AUDIO_CRP_EXTERNAL_CTS     (UINT32_C(1) << 24)
#define AUDIO_CRP_N_MASK           UINT32_C(0x000fffff)
#define AUDIO_MAI_THR_PANIC_HIGH   (UINT32_C(0x08) << 24)
#define AUDIO_MAI_THR_PANIC_LOW    (UINT32_C(0x08) << 16)
#define AUDIO_MAI_THR_DREQ_HIGH    (UINT32_C(0x06) << 8)
#define AUDIO_MAI_THR_DREQ_LOW     UINT32_C(0x08)
#define AUDIO_REGISTER_COUNT       10u

struct audio_plan_rate_s
{
  uint32_t hz;
  uint32_t code;
};

static const struct audio_plan_rate_s g_rates[] =
{
  { 8000u, 1u }, { 11025u, 2u }, { 12000u, 3u }, { 16000u, 4u },
  { 22050u, 5u }, { 24000u, 6u }, { 32000u, 7u }, { 44100u, 8u },
  { 48000u, 9u }, { 64000u, 10u }, { 88200u, 11u }, { 96000u, 12u },
  { 128000u, 13u }, { 176400u, 14u }, { 192000u, 15u }
};

static bool rate_code(uint32_t rate, uint32_t *code)
{
  unsigned int i;

  for (i = 0u; i < sizeof(g_rates) / sizeof(g_rates[0]); i++)
    {
      if (rate == g_rates[i].hz)
        {
          *code = g_rates[i].code;
          return true;
        }
    }
  return false;
}

static int best_ratio(uint32_t numerator, uint32_t denominator,
                      uint32_t max_n, uint32_t max_m,
                      uint32_t *numerator_out, uint32_t *denominator_out)
{
  uint64_t best_error = UINT64_MAX;
  uint32_t best_n = 0u;
  uint32_t best_m = 1u;
  uint32_t m;

  if (numerator == 0u || denominator == 0u || max_n == 0u || max_m == 0u)
    {
      return -EINVAL;
    }
  for (m = 1u; m <= max_m; m++)
    {
      uint64_t scaled = (uint64_t)numerator * m;
      uint64_t n = (scaled + denominator / 2u) / denominator;
      uint64_t error;

      if (n == 0u)
        {
          n = 1u;
        }
      if (n > max_n)
        {
          n = max_n;
        }
      error = n * denominator > scaled ?
              n * denominator - scaled : scaled - n * denominator;
      if (error < best_error ||
          (error == best_error && m < best_m))
        {
          best_error = error;
          best_n = (uint32_t)n;
          best_m = m;
        }
    }
  if (best_n == 0u)
    {
      return -ERANGE;
    }
  *numerator_out = best_n;
  *denominator_out = best_m;
  return 0;
}

int bcm2711_hdmi_audio_plan(unsigned int port, uint32_t pixel_hz,
                            uint32_t audio_clock_hz, uint32_t sample_rate,
                            uint32_t channels,
                            struct bcm2711_hdmi_audio_plan_s *plan)
{
  struct bcm2711_hdmi_audio_plan_s result;
  uint32_t rate_code_value;
  uint32_t channel_mask;
  uint32_t channel_map = 0u;
  uint64_t product;
  unsigned int i;
  int ret;

  if (port > 1u || pixel_hz == 0u || audio_clock_hz == 0u ||
      sample_rate == 0u || sample_rate > BCM2711_HDMI_AUDIO_MAX_RATE ||
      channels == 0u || channels > BCM2711_HDMI_AUDIO_MAX_CHANNELS ||
      plan == NULL || !rate_code(sample_rate, &rate_code_value))
    {
      return -EINVAL;
    }
  memset(&result, 0, sizeof(result));
  channel_mask = (UINT32_C(1) << channels) - UINT32_C(1);
  for (i = 0u; i < channels; i++)
    {
      channel_map |= i << (4u * i);
    }
  ret = best_ratio(audio_clock_hz, sample_rate,
                   BCM2711_HDMI_AUDIO_MAI_N_MAX,
                   BCM2711_HDMI_AUDIO_MAI_M_MAX,
                   &result.mai_n, &result.mai_m);
  if (ret < 0)
    {
      return ret;
    }
  result.cts_n = (128u * sample_rate) / 1000u;
  if (result.cts_n == 0u || result.cts_n > AUDIO_CRP_N_MASK)
    {
      return -ERANGE;
    }
  product = (uint64_t)pixel_hz * result.cts_n;
  result.cts = (uint32_t)(product / (128u * (uint64_t)sample_rate));
  if (result.cts == 0u)
    {
      return -ERANGE;
    }
  result.pixel_hz = pixel_hz;
  result.audio_clock_hz = audio_clock_hz;
  result.sample_rate = sample_rate;
  result.channels = channels;
  result.channel_mask = channel_mask;
  result.mai_ctl = (channels << AUDIO_MAI_CTL_CHNUM_SHIFT) |
                   AUDIO_MAI_CTL_WHOLSMP | AUDIO_MAI_CTL_CHALIGN |
                   AUDIO_MAI_CTL_ENABLE;
  result.mai_fmt = (rate_code_value << AUDIO_MAI_SAMPLE_SHIFT) |
                   (AUDIO_MAI_FORMAT_PCM << AUDIO_MAI_AUDIO_SHIFT);
  result.mai_thr = AUDIO_MAI_THR_PANIC_HIGH | AUDIO_MAI_THR_PANIC_LOW |
                   AUDIO_MAI_THR_DREQ_HIGH | AUDIO_MAI_THR_DREQ_LOW;
  result.mai_config = AUDIO_MAI_CONFIG_BIT_REV |
                      AUDIO_MAI_CONFIG_FMT_REV | channel_mask;
  result.mai_channel_map = channel_map;
  result.audio_packet_config = AUDIO_PACKET_ZERO_FLAT |
                               AUDIO_PACKET_ZERO_INACTIVE |
                               (UINT32_C(0x08) << AUDIO_PACKET_BFRAME_SHIFT) |
                               channel_mask;
  result.crp_cfg = AUDIO_CRP_EXTERNAL_CTS | result.cts_n;
  result.cts0 = result.cts;
  result.cts1 = result.cts;
  *plan = result;
  return 0;
}

static bool audio_session_valid(
  const struct bcm2711_hdmi_audio_session_s *session)
{
  return session != NULL && session->identity == session && session->ready &&
         session->ops.read != NULL && session->ops.write != NULL &&
         session->ops.barrier != NULL && session->port <= 1u;
}

static int audio_read(struct bcm2711_hdmi_audio_session_s *session,
                      uint32_t offset, uint32_t *value)
{
  int ret = session->ops.read(session->ops.context, offset, value);

  session->ops.barrier(session->ops.context);
  return ret > 0 || (ret == 0 && *value == UINT32_MAX) ? -EIO : ret;
}

static int audio_write_verify(struct bcm2711_hdmi_audio_session_s *session,
                              uint32_t offset, uint32_t value)
{
  uint32_t actual = 0u;
  int ret = session->ops.write(session->ops.context, offset, value);

  session->ops.barrier(session->ops.context);
  if (ret > 0)
    {
      return -EIO;
    }
  if (ret == 0)
    {
      ret = audio_read(session, offset, &actual);
    }
  return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;
}

static int audio_packet_read(struct bcm2711_hdmi_audio_session_s *session,
                             uint32_t offset, uint32_t *value)
{
  int ret;

  if (session->ops.packet_read == NULL)
    {
      return -ENOTSUP;
    }
  ret = session->ops.packet_read(session->ops.context, offset, value);
  session->ops.barrier(session->ops.context);
  return ret > 0 || (ret == 0 && *value == UINT32_MAX) ? -EIO : ret;
}

static int audio_packet_write_verify(
  struct bcm2711_hdmi_audio_session_s *session, uint32_t offset,
  uint32_t value)
{
  uint32_t actual = 0u;
  int ret;

  if (session->ops.packet_write == NULL)
    {
      return -ENOTSUP;
    }
  ret = session->ops.packet_write(session->ops.context, offset, value);
  session->ops.barrier(session->ops.context);
  if (ret > 0)
    {
      return -EIO;
    }
  if (ret == 0)
    {
      ret = audio_packet_read(session, offset, &actual);
    }
  return ret < 0 ? ret : actual == value ? 0 : -EUCLEAN;
}

static void audio_offsets(const struct bcm2711_hdmi_audio_session_s *session,
                          uint32_t offsets[AUDIO_REGISTER_COUNT])
{
  offsets[0] = session->port == 0u ? BCM2711_HDMI_AUDIO_MAI_CTL_HDMI0 :
                                      BCM2711_HDMI_AUDIO_MAI_CTL_HDMI1;
  offsets[1] = offsets[0] + 4u;
  offsets[2] = offsets[0] + 8u;
  offsets[3] = session->port == 0u ? BCM2711_HDMI_AUDIO_MAI_SMP_HDMI0 :
                                      BCM2711_HDMI_AUDIO_MAI_SMP_HDMI1;
  offsets[4] = BCM2711_HDMI_AUDIO_CHANNEL_MAP;
  offsets[5] = BCM2711_HDMI_AUDIO_MAI_CONFIG;
  offsets[6] = BCM2711_HDMI_AUDIO_PACKET_CONFIG;
  offsets[7] = BCM2711_HDMI_AUDIO_CRP_CFG;
  offsets[8] = BCM2711_HDMI_AUDIO_CTS0;
  offsets[9] = BCM2711_HDMI_AUDIO_CTS1;
}

static int audio_restore_snapshot(
  struct bcm2711_hdmi_audio_session_s *session)
{
  uint32_t offsets[AUDIO_REGISTER_COUNT];
  uint32_t values[AUDIO_REGISTER_COUNT];
  unsigned int i;
  int ret;

  audio_offsets(session, offsets);
  values[0] = session->saved_mai_ctl;
  values[1] = session->saved_mai_thr;
  values[2] = session->saved_mai_fmt;
  values[3] = session->saved_mai_smp;
  values[4] = session->saved_mai_map;
  values[5] = session->saved_mai_config;
  values[6] = session->saved_packet_config;
  values[7] = session->saved_crp_cfg;
  values[8] = session->saved_cts0;
  values[9] = session->saved_cts1;
  for (i = 0u; i < AUDIO_REGISTER_COUNT; i++)
    {
      ret = audio_write_verify(session, offsets[i], values[i]);
      if (ret < 0)
        {
          return ret;
        }
    }
  return 0;
}

int bcm2711_hdmi_audio_session_initialize(
  struct bcm2711_hdmi_audio_session_s *session,
  const struct bcm2711_hdmi_audio_ops_s *ops, unsigned int port)
{
  if (session == NULL || ops == NULL || ops->read == NULL ||
      ops->write == NULL || ops->barrier == NULL || port > 1u ||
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

int bcm2711_hdmi_audio_session_apply(
  struct bcm2711_hdmi_audio_session_s *session,
  uint32_t pixel_hz, uint32_t audio_clock_hz, uint32_t sample_rate,
  uint32_t channels)
{
  struct bcm2711_hdmi_audio_plan_s plan;
  uint32_t offsets[AUDIO_REGISTER_COUNT];
  uint32_t values[AUDIO_REGISTER_COUNT];
  unsigned int i;
  int ret;

  if (!audio_session_valid(session))
    {
      return -ENODEV;
    }
  if (session->fault || session->applied || session->snapshot_valid)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  ret = bcm2711_hdmi_audio_plan(session->port, pixel_hz, audio_clock_hz,
                                sample_rate, channels, &plan);
  if (ret < 0)
    {
      return ret;
    }
  audio_offsets(session, offsets);
  for (i = 0u; i < AUDIO_REGISTER_COUNT; i++)
    {
      ret = audio_read(session, offsets[i], &values[i]);
      if (ret < 0)
        {
          session->fault = true;
          session->last_error = ret;
          return ret;
        }
    }
  session->saved_mai_ctl = values[0];
  session->saved_mai_thr = values[1];
  session->saved_mai_fmt = values[2];
  session->saved_mai_smp = values[3];
  session->saved_mai_map = values[4];
  session->saved_mai_config = values[5];
  session->saved_packet_config = values[6];
  session->saved_crp_cfg = values[7];
  session->saved_cts0 = values[8];
  session->saved_cts1 = values[9];
  session->snapshot_valid = true;
  values[0] = plan.mai_ctl;
  values[1] = plan.mai_thr;
  values[2] = plan.mai_fmt;
  values[3] = (plan.mai_n << 8u) | (plan.mai_m - 1u);
  values[4] = plan.mai_channel_map;
  values[5] = plan.mai_config;
  values[6] = plan.audio_packet_config;
  values[7] = plan.crp_cfg;
  values[8] = plan.cts0;
  values[9] = plan.cts1;
  for (i = 0u; i < AUDIO_REGISTER_COUNT; i++)
    {
      ret = audio_write_verify(session, offsets[i], values[i]);
      if (ret < 0)
        {
          session->fault = true;
          session->last_error = ret;
          return ret;
        }
    }
  session->applied = true;
  return 0;
}

int bcm2711_hdmi_audio_session_stop(
  struct bcm2711_hdmi_audio_session_s *session)
{
  int ret;

  if (!audio_session_valid(session))
    {
      return -ENODEV;
    }
  if (session->fault)
    {
      return -EUCLEAN;
    }
  if (!session->applied)
    {
      return 0;
    }
  ret = audio_restore_snapshot(session);
  if (ret < 0)
    {
      session->fault = true;
      session->last_error = ret;
      return ret;
    }
  session->applied = false;
  session->snapshot_valid = false;
  return 0;
}

int bcm2711_hdmi_audio_session_recover_close(
  struct bcm2711_hdmi_audio_session_s *session)
{
  int ret;

  if (!audio_session_valid(session))
    {
      return -ENODEV;
    }
  if (!session->fault)
    {
      return session->applied ? -EBUSY : 0;
    }
  ret = session->snapshot_valid ? audio_restore_snapshot(session) : 0;
  if (ret < 0)
    {
      session->last_error = ret;
      return ret;
    }
  session->applied = false;
  session->snapshot_valid = false;
  session->fault = false;
  session->last_error = 0;
  return 0;
}

int bcm2711_hdmi_audio_session_uninitialize(
  struct bcm2711_hdmi_audio_session_s *session)
{
  if (!audio_session_valid(session))
    {
      return -ENODEV;
    }
  if (session->fault || session->applied || session->snapshot_valid)
    {
      return session->fault ? -EUCLEAN : -EBUSY;
    }
  memset(session, 0, sizeof(*session));
  return 0;
}

int bcm2711_hdmi_audio_infoframe_write_ram(
  struct bcm2711_hdmi_audio_session_s *session,
  const struct bcm2711_hdmi_audio_infoframe_s *frame,
  unsigned int poll_limit)
{
  uint32_t config;
  uint32_t status;
  uint32_t packet_reg;
  uint32_t packet_end;
  unsigned int polls;
  unsigned int i;
  int ret;

  if (!audio_session_valid(session) || frame == NULL || poll_limit == 0u ||
      session->ops.packet_read == NULL || session->ops.packet_write == NULL)
    {
      return -EINVAL;
    }
  if (bcm2711_hdmi_audio_infoframe_validate(frame) < 0)
    {
      return -EBADMSG;
    }
  ret = audio_read(session, BCM2711_HDMI_AUDIO_RAM_PACKET_CONFIG, &config);
  if (ret < 0)
    {
      return ret;
    }
  ret = audio_write_verify(session, BCM2711_HDMI_AUDIO_RAM_PACKET_CONFIG,
                           config & ~(UINT32_C(1) <<
                                      BCM2711_HDMI_AUDIO_INFOFRAME_PACKET));
  if (ret < 0)
    {
      return ret;
    }
  for (polls = 0u; polls < poll_limit; polls++)
    {
      ret = audio_read(session, BCM2711_HDMI_AUDIO_RAM_PACKET_STATUS, &status);
      if (ret < 0)
        {
          return ret;
        }
      if ((status & (UINT32_C(1) <<
                     BCM2711_HDMI_AUDIO_INFOFRAME_PACKET)) == 0u)
        {
          break;
        }
      session->ops.barrier(session->ops.context);
    }
  if (polls == poll_limit)
    {
      return -ETIMEDOUT;
    }
  packet_reg = BCM2711_HDMI_AUDIO_RAM_PACKET_START +
               BCM2711_HDMI_AUDIO_PACKET_STRIDE *
               BCM2711_HDMI_AUDIO_INFOFRAME_PACKET;
  packet_end = packet_reg + BCM2711_HDMI_AUDIO_PACKET_STRIDE;
  for (i = 0u; i < BCM2711_HDMI_AUDIO_INFOFRAME_SIZE; i += 4u)
    {
      uint32_t word = (uint32_t)frame->bytes[i];
      if (i + 1u < BCM2711_HDMI_AUDIO_INFOFRAME_SIZE)
        {
          word |= (uint32_t)frame->bytes[i + 1u] << 8u;
        }
      if (i + 2u < BCM2711_HDMI_AUDIO_INFOFRAME_SIZE)
        {
          word |= (uint32_t)frame->bytes[i + 2u] << 16u;
        }
      if (i + 3u < BCM2711_HDMI_AUDIO_INFOFRAME_SIZE)
        {
          word |= (uint32_t)frame->bytes[i + 3u] << 24u;
        }
      ret = audio_packet_write_verify(session, packet_reg, word);
      if (ret < 0)
        {
          return ret;
        }
      packet_reg += 4u;
    }
  while (packet_reg < packet_end)
    {
      ret = audio_packet_write_verify(session, packet_reg, 0u);
      if (ret < 0)
        {
          return ret;
        }
      packet_reg += 4u;
    }
  ret = audio_write_verify(session, BCM2711_HDMI_AUDIO_RAM_PACKET_CONFIG,
                           config | (UINT32_C(1) <<
                                      BCM2711_HDMI_AUDIO_INFOFRAME_PACKET));
  if (ret < 0)
    {
      return ret;
    }
  for (polls = 0u; polls < poll_limit; polls++)
    {
      ret = audio_read(session, BCM2711_HDMI_AUDIO_RAM_PACKET_STATUS, &status);
      if (ret < 0)
        {
          return ret;
        }
      if ((status & (UINT32_C(1) <<
                     BCM2711_HDMI_AUDIO_INFOFRAME_PACKET)) != 0u)
        {
          return 0;
        }
      session->ops.barrier(session->ops.context);
    }
  return -ETIMEDOUT;
}
